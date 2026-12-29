#include <cstdlib>
#include <cstdio>
// Local AI sidebar, C++ side: runs the bundled llama-server on a random loopback port with an API key, lists .gguf models, gives the AI
// its private file sandbox, fetches public web pages for it, keeps its memory, lists tabs.  The chat logic itself is ui/assets/ai.js.
#include <map>
#include <mutex>
#include <thread>
#include <vector>
#include <memory>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "agent.h"
#include "ai_core.h"
#include "include/cef_parser.h"
#include "include/cef_urlrequest.h"
#include "platform.h"
#include "safety.h"
#include "shell.h"
#include "update_check.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sps {
namespace fs = std::filesystem;
namespace {
std::string PsQuote(std::string s) { std::string o; for (char c : s) { if (c == '\'') o += "''"; else o += c; } return o; }   // inside a PowerShell 'single quoted' string
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }

struct Server {
  long pid = 0; void* handle = nullptr; int port = 0; std::string key, file;
  bool Alive() {
    if (!pid) return false;
#if defined(_WIN32)
    DWORD c = 0; if (!GetExitCodeProcess(static_cast<HANDLE>(handle), &c) || c != STILL_ACTIVE) { Reset(); return false; } return true;
#else
    int st = 0; if (waitpid(static_cast<pid_t>(pid), &st, WNOHANG) != 0) { Reset(); return false; } return true;
#endif
  }
  void Reset() {
#if defined(_WIN32)
    if (handle) CloseHandle(static_cast<HANDLE>(handle));
#endif
    pid = 0; handle = nullptr; port = 0; key.clear(); file.clear();
  }
  void Stop() {
    if (!pid) return;
#if defined(_WIN32)
    TerminateProcess(static_cast<HANDLE>(handle), 0);
#else
    kill(static_cast<pid_t>(pid), SIGTERM); int st; waitpid(static_cast<pid_t>(pid), &st, 0);
#endif
    Reset();
  }
} g_server;

int g_oom_low_ticks = 0;
bool g_oom_stopped = false;
std::string g_oom_msg;

void CheckOomWatchdog() {
  if (!g_server.Alive()) { g_oom_low_ticks = 0; return; }
  const int total = platform::TotalRamMb();
  const int avail = platform::AvailRamMb();
  if (total <= 0 || avail <= 0) return;
  const int floor_mb = std::max(768, total / 16);
  if (avail < floor_mb) {
    ++g_oom_low_ticks;
    if (g_oom_low_ticks >= 2) {
      const std::string stopped_file = g_server.file;
      g_server.Stop();
      g_oom_low_ticks = 0;
      g_oom_stopped = true;
      g_oom_msg = "Memory Guard stopped " + stopped_file + " because free RAM dropped to " +
                  std::to_string(avail) + " MB (safe floor: " + std::to_string(floor_mb) +
                  " MB). Your open browser tabs are safe.";
    }
  } else {
    g_oom_low_ticks = 0;
  }
}

struct InstallProc {
  long pid = 0; void* handle = nullptr; bool started = false; std::string error;
  bool Alive() {
    if (!pid) return false;
#if defined(_WIN32)
    DWORD c = 0;
    if (!GetExitCodeProcess(static_cast<HANDLE>(handle), &c) || c != STILL_ACTIVE) {
      if (c != 0 && error.empty()) error = "installer exited with code " + std::to_string(static_cast<unsigned long>(c));
      Reset();
      return false;
    }
    return true;
#else
    int st = 0;
    if (waitpid(static_cast<pid_t>(pid), &st, WNOHANG) != 0) {
      if ((!WIFEXITED(st) || WEXITSTATUS(st) != 0) && error.empty())
        error = "installer exited with status " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : -1);
      Reset();
      return false;
    }
    return true;
#endif
  }
  void Reset() {
#if defined(_WIN32)
    if (handle) CloseHandle(static_cast<HANDLE>(handle));
#endif
    pid = 0; handle = nullptr;
  }
} g_install;

bool SpawnProc(const std::vector<std::string>& argv, const std::string& log, long* out_pid, void** out_handle, std::string* err) {
#if defined(_WIN32)
  std::string cmd;
  for (auto& a : argv) {
    cmd.push_back('"');
    size_t bs = 0;
    for (char c : a) {
      if (c == '\\') { ++bs; }
      else if (c == '"') { cmd.append(bs * 2 + 1, '\\'); cmd.push_back('"'); bs = 0; }
      else { if (bs) { cmd.append(bs, '\\'); bs = 0; } cmd.push_back(c); }
    }
    if (bs) cmd.append(bs * 2, '\\');
    cmd += "\" ";
  }
  STARTUPINFOA si = {}; si.cb = sizeof(si); PROCESS_INFORMATION pi = {};
  SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
  HANDLE lg = CreateFileA(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (lg != INVALID_HANDLE_VALUE) { si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = lg; si.hStdError = lg; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE); }
  const BOOL started = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, lg != INVALID_HANDLE_VALUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
  if (lg != INVALID_HANDLE_VALUE) CloseHandle(lg);
  if (!started) { *err = "could not start the process"; return false; }
  CloseHandle(pi.hThread); if (out_handle) *out_handle = pi.hProcess; if (out_pid) *out_pid = static_cast<long>(pi.dwProcessId);
#else
  pid_t pid = fork();
  if (pid < 0) { *err = "could not start the model server"; return false; }
  if (pid == 0) {
    int dn = open("/dev/null", O_RDWR); if (dn >= 0) dup2(dn, 0);
    int lg = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600); if (lg >= 0) { dup2(lg, 1); dup2(lg, 2); } else if (dn >= 0) { dup2(dn, 1); dup2(dn, 2); }
    std::vector<char*> av; for (auto& a : argv) av.push_back(const_cast<char*>(a.c_str())); av.push_back(nullptr);
    execv(av[0], av.data()); _exit(127);
  }
  if (out_pid) *out_pid = pid;
  if (out_handle) *out_handle = nullptr;
#endif
  return true;
}
bool Spawn(const std::vector<std::string>& argv, const std::string& log, std::string* err) { return SpawnProc(argv, log, &g_server.pid, &g_server.handle, err); }

// ---- calls to the local AI engine: made here, not by the page ----
// The engine is protected with a key. A page would have to send it as an "Authorization" header, and the browser's cross-origin check then refuses the
// call (llama-server answers the pre-check with "Allow-Headers: *", which does not cover Authorization). So the page asks this process, the key never
// reaches the page, and the answer comes back piece by piece as "aihttp" events.
std::map<int, CefRefPtr<CefURLRequest>> g_http;
class AiHttpClient : public CefURLRequestClient {
 public:
  AiHttpClient(CefRefPtr<Shell> s, int id) : s_(s), id_(id) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    Head(r);
    s_->AiHttpEmit("{\"id\":" + std::to_string(id_) + ",\"t\":\"end\",\"ok\":" + (r->GetRequestStatus() == UR_SUCCESS ? "true" : "false") + ",\"err\":" + std::to_string(static_cast<int>(r->GetRequestError())) + "}");
    g_http.erase(id_);
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest> r, const void* d, size_t n) override {
    Head(r);
    s_->AiHttpEmit("{\"id\":" + std::to_string(id_) + ",\"t\":\"data\",\"b\":\"" + CefBase64Encode(d, n).ToString() + "\"}");
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  void Head(CefRefPtr<CefURLRequest> r) {
    if (sent_) return;
    sent_ = true;
    const int st = r->GetResponse() ? r->GetResponse()->GetStatus() : 0;
    s_->AiHttpEmit("{\"id\":" + std::to_string(id_) + ",\"t\":\"head\",\"status\":" + std::to_string(st) + "}");
  }
  CefRefPtr<Shell> s_; int id_; bool sent_ = false;
  IMPLEMENT_REFCOUNTING(AiHttpClient);
};

// ---- model downloads: smart multi-connection range downloader with automatic single-stream fallback ----
constexpr int kModelChunks = 16;
constexpr long long kModelMinRangeBytes = 20LL * 1024 * 1024;
struct ModelChunk {
  long long start = 0, end = 0, got = 0;
  bool done = false;
  std::string path;
  CefRefPtr<CefURLRequest> req;
};
struct ModelDl {
  std::mutex mu;
  std::string file, url, final_url, part, dest, error;
  long long got = 0, total = 0;
  bool active = false, done = false, falling_back = false, segmented = false;
  CefRefPtr<CefURLRequest> req;
  CefRefPtr<CefURLRequest> probe_req;
  std::vector<std::shared_ptr<ModelChunk>> chunks;
};
std::map<std::string, std::shared_ptr<ModelDl>> g_dls;
std::string g_last_dl_file;

static std::string LowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
static void CleanupModelChunks(const std::shared_ptr<ModelDl>& dl) {
  std::error_code ec;
  for (auto& ch : dl->chunks) {
    if (ch && !ch->path.empty()) fs::remove(ch->path, ec);
  }
}
static void CancelModelDlRequests(const std::shared_ptr<ModelDl>& dl) {
  CefRefPtr<CefURLRequest> pr, sr;
  std::vector<CefRefPtr<CefURLRequest>> cr;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    pr = dl->probe_req; dl->probe_req = nullptr;
    sr = dl->req; dl->req = nullptr;
    for (auto& ch : dl->chunks) {
      if (ch && ch->req) { cr.push_back(ch->req); ch->req = nullptr; }
    }
  }
  if (pr) pr->Cancel();
  if (sr) sr->Cancel();
  for (auto& r : cr) r->Cancel();
}
static void RecalcModelGotLocked(const std::shared_ptr<ModelDl>& dl) {
  long long sum = 0;
  for (const auto& ch : dl->chunks) if (ch) sum += ch->got;
  if (sum > dl->got) dl->got = sum;
}

class DlClient : public CefURLRequestClient {
 public:
  explicit DlClient(std::shared_ptr<ModelDl> dl) : dl_(std::move(dl)), out_(dl_->part, std::ios::binary | std::ios::trunc) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    out_.close();
    std::error_code ec;
    const bool active = [&]() { std::lock_guard<std::mutex> lk(dl_->mu); return dl_->active; }();
    const bool good = r->GetRequestStatus() == UR_SUCCESS && r->GetResponse() && r->GetResponse()->GetStatus() == 200 && !failed_ && active;
    if (good && fs::file_size(dl_->part, ec) > 50ull * 1024 * 1024) {
      fs::rename(dl_->part, dl_->dest, ec);
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (ec) dl_->error = "could not save the model file"; else { if (dl_->total > 0) dl_->got = dl_->total; dl_->done = true; }
    } else {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (dl_->error.empty() && dl_->active) dl_->error = "download failed (check your internet connection and free disk space)";
      fs::remove(dl_->part, ec);
    }
    std::lock_guard<std::mutex> lk(dl_->mu);
    dl_->active = false; dl_->req = nullptr;
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest> r, int64_t cur, int64_t total) override {
    std::lock_guard<std::mutex> lk(dl_->mu);
    if (cur > dl_->got) dl_->got = cur;
    if (total > 0) dl_->total = total;
    else if (dl_->total <= 0 && r && r->GetResponse()) {
      const std::string cl = r->GetResponse()->GetHeaderByName("Content-Length").ToString();
      if (!cl.empty()) { const long long parsed = atoll(cl.c_str()); if (parsed > 0) dl_->total = parsed; }
    }
  }
  void OnDownloadData(CefRefPtr<CefURLRequest> r, const void* d, size_t n) override {
    if (failed_ || !out_) return;
    out_.write(static_cast<const char*>(d), static_cast<std::streamsize>(n));
    if (!out_) { failed_ = true; std::lock_guard<std::mutex> lk(dl_->mu); dl_->error = "disk is full or the folder is not writable"; return; }
    bytes_written_ += static_cast<long long>(n);
    std::lock_guard<std::mutex> lk(dl_->mu);
    if (bytes_written_ > dl_->got) dl_->got = bytes_written_;
    if (dl_->total <= 0 && r && r->GetResponse()) {
      const std::string cl = r->GetResponse()->GetHeaderByName("Content-Length").ToString();
      if (!cl.empty()) { const long long parsed = atoll(cl.c_str()); if (parsed > 0) dl_->total = parsed; }
    }
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  std::shared_ptr<ModelDl> dl_;
  std::ofstream out_; bool failed_ = false; long long bytes_written_ = 0;
  IMPLEMENT_REFCOUNTING(DlClient);
};

static void StartSingleModelDl(const std::shared_ptr<ModelDl>& dl) {
  std::string target_url;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    if (!dl->active) return;
    dl->segmented = false;
    dl->got = 0;
    target_url = dl->url;
  }
  CleanupModelChunks(dl);
  CefRefPtr<CefRequest> req = CefRequest::Create();
  req->SetURL(target_url); req->SetMethod("GET"); req->SetFlags(UR_FLAG_SKIP_CACHE);
  CefRefPtr<CefURLRequest> ur = CefURLRequest::Create(req, new DlClient(dl), nullptr);
  std::lock_guard<std::mutex> lk(dl->mu);
  dl->req = ur;
}

static void FallbackToSingleModelDl(const std::shared_ptr<ModelDl>& dl) {
  std::vector<CefRefPtr<CefURLRequest>> to_cancel;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    if (!dl->active || dl->falling_back) return;
    dl->falling_back = true;
    for (auto& ch : dl->chunks) {
      if (ch && ch->req) { to_cancel.push_back(ch->req); ch->req = nullptr; }
    }
    dl->chunks.clear();
  }
  for (auto& r : to_cancel) r->Cancel();
  StartSingleModelDl(dl);
}

static void MergeModelChunks(const std::shared_ptr<ModelDl>& dl) {
  std::error_code ec;
  std::vector<std::string> paths;
  std::string part, dest;
  long long total = 0;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    part = dl->part; dest = dl->dest; total = dl->total;
    for (const auto& ch : dl->chunks) paths.push_back(ch->path);
  }
  std::ofstream out(part, std::ios::binary | std::ios::trunc);
  if (!out) {
    std::lock_guard<std::mutex> lk(dl->mu);
    dl->error = "disk is full or the folder is not writable";
    dl->active = false;
    return;
  }
  std::vector<char> buf(1024 * 1024);
  bool ok_merge = true;
  for (const auto& p : paths) {
    std::ifstream in(p, std::ios::binary);
    if (!in) { ok_merge = false; break; }
    while (in) {
      in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
      const std::streamsize got = in.gcount();
      if (got > 0) out.write(buf.data(), got);
      if (!out) { ok_merge = false; break; }
    }
    in.close();
    if (!ok_merge) break;
  }
  out.close();
  CleanupModelChunks(dl);
  if (ok_merge && fs::file_size(part, ec) > 50ull * 1024 * 1024) {
    fs::rename(part, dest, ec);
    std::lock_guard<std::mutex> lk(dl->mu);
    if (ec) dl->error = "could not save the model file";
    else { if (total > 0) dl->got = total; dl->done = true; }
  } else {
    fs::remove(part, ec);
    std::lock_guard<std::mutex> lk(dl->mu);
    if (dl->error.empty()) dl->error = "could not assemble the downloaded model chunks";
  }
  std::lock_guard<std::mutex> lk(dl->mu);
  dl->active = false;
  dl->chunks.clear();
}

class ModelChunkClient : public CefURLRequestClient {
 public:
  ModelChunkClient(std::shared_ptr<ModelDl> dl, std::shared_ptr<ModelChunk> ch)
      : dl_(std::move(dl)), ch_(std::move(ch)), out_(ch_->path, std::ios::binary | std::ios::trunc) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    out_.close();
    ch_->req = nullptr;
    const int status = (r && r->GetResponse()) ? r->GetResponse()->GetStatus() : 0;
    const long long expected = ch_->end - ch_->start + 1;
    bool should_fallback = false, all_done = false;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) return;
      if (r->GetRequestStatus() != UR_SUCCESS || status != 206 || failed_ || ch_->got != expected) {
        should_fallback = true;
      } else {
        ch_->done = true;
        all_done = true;
        for (const auto& c : dl_->chunks) if (!c || !c->done) { all_done = false; break; }
      }
    }
    if (should_fallback) { FallbackToSingleModelDl(dl_); return; }
    if (all_done) { auto dl_bg = dl_; std::thread([dl_bg]() { MergeModelChunks(dl_bg); }).detach(); }
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest>, const void* d, size_t n) override {
    if (failed_ || !out_) return;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) return;
    }
    out_.write(static_cast<const char*>(d), static_cast<std::streamsize>(n));
    if (!out_) { failed_ = true; return; }
    std::lock_guard<std::mutex> lk(dl_->mu);
    ch_->got += static_cast<long long>(n);
    RecalcModelGotLocked(dl_);
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  std::shared_ptr<ModelDl> dl_;
  std::shared_ptr<ModelChunk> ch_;
  std::ofstream out_;
  bool failed_ = false;
  IMPLEMENT_REFCOUNTING(ModelChunkClient);
};

class ModelProbeClient : public CefURLRequestClient {
 public:
  explicit ModelProbeClient(std::shared_ptr<ModelDl> dl) : dl_(std::move(dl)) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    std::string final_url;
    long long cl = 0;
    bool accepts_ranges = false;
    bool active = false;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      dl_->probe_req = nullptr;
      active = dl_->active;
    }
    if (!active) return;
    if (r && r->GetRequestStatus() == UR_SUCCESS && r->GetResponse()) {
      auto resp = r->GetResponse();
      const int st = resp->GetStatus();
      if (st == 200 || st == 206) {
        final_url = resp->GetURL().ToString();
        const std::string ar = LowerAscii(resp->GetHeaderByName("Accept-Ranges").ToString());
        accepts_ranges = (ar.find("bytes") != std::string::npos);
        const std::string cls = resp->GetHeaderByName("Content-Length").ToString();
        if (!cls.empty()) cl = atoll(cls.c_str());
      }
    }
    if (final_url.empty()) final_url = dl_->url;
    if (!accepts_ranges || cl < kModelMinRangeBytes) {
      StartSingleModelDl(dl_);
      return;
    }
    std::vector<std::shared_ptr<ModelChunk>> chunks;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active) return;
      dl_->final_url = final_url;
      dl_->total = cl;
      dl_->got = 0;
      dl_->segmented = true;
      const long long piece = cl / kModelChunks;
      for (int i = 0; i < kModelChunks; ++i) {
        auto ch = std::make_shared<ModelChunk>();
        ch->start = i * piece;
        ch->end = (i == kModelChunks - 1) ? (cl - 1) : ((i + 1) * piece - 1);
        ch->path = dl_->part + ".p" + std::to_string(i);
        chunks.push_back(ch);
      }
      dl_->chunks = chunks;
    }
    for (auto& ch : chunks) {
      CefRefPtr<CefRequest> req = CefRequest::Create();
      req->SetURL(final_url);
      req->SetMethod("GET");
      req->SetFlags(UR_FLAG_SKIP_CACHE);
      CefRequest::HeaderMap hm;
      hm.insert({"Range", "bytes=" + std::to_string(ch->start) + "-" + std::to_string(ch->end)});
      req->SetHeaderMap(hm);
      CefRefPtr<CefURLRequest> ur = CefURLRequest::Create(req, new ModelChunkClient(dl_, ch), nullptr);
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) { ur->Cancel(); return; }
      ch->req = ur;
    }
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest>, const void*, size_t) override {}
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  std::shared_ptr<ModelDl> dl_;
  IMPLEMENT_REFCOUNTING(ModelProbeClient);
};
std::string Jb(bool b) { return b ? "true" : "false"; }
}  // namespace

namespace {
struct GpuProbeInfo { std::string name; int vram_mb = 0; bool probed = false; };

static std::string RunCaptureCmd(const std::string& cmd) {
  std::string out;
#ifdef _WIN32
  FILE* pipe = _popen(cmd.c_str(), "r");
#else
  FILE* pipe = popen(cmd.c_str(), "r");
#endif
  if (!pipe) return out;
  char buf[256];
  while (fgets(buf, sizeof(buf), pipe) != nullptr) {
    out.append(buf);
    if (out.size() > 4096) break;
  }
#ifdef _WIN32
  _pclose(pipe);
#else
  pclose(pipe);
#endif
  return out;
}

static std::string TrimAscii(std::string x) {
  while (!x.empty() && (x.back() == '\r' || x.back() == '\n' || x.back() == ' ' || x.back() == '\t')) x.pop_back();
  size_t i = 0;
  while (i < x.size() && (x[i] == ' ' || x[i] == '\t' || x[i] == '\r' || x[i] == '\n')) ++i;
  return x.substr(i);
}

static GpuProbeInfo ProbeGpuOnce(const std::string& data_dir, bool force_reprobe) {
  static GpuProbeInfo cached;
  if (cached.probed && !force_reprobe) return cached;
  const std::string cache_path = data_dir + "/local_ai/hw_profile.json";
  if (!force_reprobe) {
    std::ifstream ifs(cache_path);
    if (ifs.good()) {
      std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
      auto gn_pos = content.find("\"gpuName\":\"");
      auto vr_pos = content.find("\"vramMb\":");
      if (gn_pos != std::string::npos && vr_pos != std::string::npos) {
        size_t s0 = gn_pos + 11;
        size_t s1 = content.find('"', s0);
        if (s1 != std::string::npos) cached.name = content.substr(s0, s1 - s0);
        cached.vram_mb = std::max(0, std::atoi(content.c_str() + vr_pos + 9));
        cached.probed = true;
        return cached;
      }
    }
  }
  GpuProbeInfo res;
  // 1. Try nvidia-smi first (reports exact VRAM including >4 GB cards on Windows & Linux).
  std::string nv = TrimAscii(RunCaptureCmd("nvidia-smi --query-gpu=name,memory.total --format=csv,noheader,nounits 2>"
#ifdef _WIN32
                                           "NUL"
#else
                                           "/dev/null"
#endif
                                           ));
  if (!nv.empty()) {
    size_t nl = nv.find('\n');
    std::string line = (nl == std::string::npos) ? nv : nv.substr(0, nl);
    size_t comma = line.rfind(',');
    if (comma != std::string::npos) {
      res.name = TrimAscii(line.substr(0, comma));
      res.vram_mb = std::max(0, std::atoi(TrimAscii(line.substr(comma + 1)).c_str()));
    }
  }
#ifdef _WIN32
  // 2. Windows fallback: Win32_VideoController for AMD/Intel GPUs when nvidia-smi is unavailable.
  if (res.name.empty()) {
    std::string ps = TrimAscii(RunCaptureCmd("powershell -NoProfile -Command \"Get-CimInstance Win32_VideoController | Sort-Object AdapterRAM -Descending | Select-Object -First 1 | ForEach-Object { $_.Name + '|' + [math]::Round($_.AdapterRAM / 1MB) }\" 2>NUL"));
    size_t bar = ps.rfind('|');
    if (bar != std::string::npos) {
      res.name = TrimAscii(ps.substr(0, bar));
      res.vram_mb = std::max(0, std::atoi(TrimAscii(ps.substr(bar + 1)).c_str()));
    }
  }
#elif defined(__APPLE__)
  // 2. macOS: system_profiler reports Metal/Apple Silicon or discrete AMD/Intel GPUs.
  if (res.name.empty()) {
    std::string sp = TrimAscii(RunCaptureCmd("system_profiler SPDisplaysDataType 2>/dev/null | grep -E 'Chipset Model:|VRAM' | head -n 4"));
    if (!sp.empty()) {
      std::istringstream iss(sp);
      std::string ln;
      while (std::getline(iss, ln)) {
        ln = TrimAscii(ln);
        if (ln.find("Chipset Model:") == 0 && res.name.empty()) {
          res.name = TrimAscii(ln.substr(14));
        } else if (ln.find("VRAM") == 0) {
          size_t col = ln.find(':');
          if (col != std::string::npos) {
            std::string val = TrimAscii(ln.substr(col + 1));
            int num = std::atoi(val.c_str());
            if (val.find("GB") != std::string::npos) num *= 1024;
            res.vram_mb = std::max(res.vram_mb, num);
          }
        }
      }
    }
    // Apple Silicon uses unified memory: share up to 60% of system RAM as safe Metal VRAM budget.
    if (res.vram_mb <= 0 && (res.name.find("Apple") != std::string::npos || res.name.find("M1") != std::string::npos ||
                             res.name.find("M2") != std::string::npos || res.name.find("M3") != std::string::npos ||
                             res.name.find("M4") != std::string::npos)) {
      res.vram_mb = std::max(0, platform::TotalRamMb() * 60 / 100);
    }
  }
#else
  // 2. Linux fallback: read AMD/Intel VRAM from sysfs and GPU name from lspci.
  if (res.name.empty()) {
    std::string lsg = TrimAscii(RunCaptureCmd("lspci 2>/dev/null | grep -iE 'vga|3d|display' | head -n 1"));
    if (!lsg.empty()) {
      size_t col = lsg.find(": ");
      res.name = (col != std::string::npos) ? TrimAscii(lsg.substr(col + 2)) : lsg;
    }
  }
  if (res.vram_mb <= 0) {
    for (int ci = 0; ci < 4; ++ci) {
      std::string vf = "/sys/class/drm/card" + std::to_string(ci) + "/device/mem_info_vram_total";
      std::ifstream vfs(vf);
      if (vfs.good()) {
        unsigned long long bytes = 0;
        vfs >> bytes;
        if (bytes > 0) {
          res.vram_mb = std::max(res.vram_mb, static_cast<int>(bytes / (1024ULL * 1024ULL)));
        }
      }
    }
  }
#endif
  res.probed = true;
  cached = res;
  std::error_code ec;
  fs::create_directories(data_dir + "/local_ai", ec);
  std::ofstream ofs(cache_path);
  if (ofs.good()) {
    std::string safe_name = res.name;
    for (char& ch : safe_name) if (ch == '"' || ch == '\\' || ch == '\n' || ch == '\r') ch = ' ';
    ofs << "{\"gpuName\":\"" << safe_name << "\",\"vramMb\":" << res.vram_mb << "}";
  }
  return cached;
}

static std::string DetectServerBackend(const std::string& bin) {
  if (bin.empty()) return "cpu";
  std::string dir = fs::path(bin).parent_path().string();
  std::error_code ec;
#ifdef __APPLE__
  return "metal";
#else
  for (const char* lib : {"ggml-cuda.dll", "cublas64_12.dll", "cublas64_11.dll", "libggml-cuda.so", "libcudart.so"}) {
    if (fs::exists(dir + "/" + lib, ec)) return "cuda";
  }
  for (const char* lib : {"ggml-vulkan.dll", "libggml-vulkan.so"}) {
    if (fs::exists(dir + "/" + lib, ec)) return "vulkan";
  }
  return "cpu";
#endif
}
}  // namespace

void AiShutdown() { g_server.Stop(); }
bool AiEngineRunning() { return g_server.Alive(); }

bool Shell::HandleAiCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab*) {
  if (cmd.rfind("ai", 0) != 0) return false;
  auto ok = [&](const std::string& j) { cb->Success(j); return true; };
  auto err = [&](const std::string& e) { return ok("{\"error\":" + JsonEscape(e) + "}"); };
  const std::string root = data_dir_ + "/ai_sandbox";
#if defined(_WIN32)
  const char* kExe = ".exe";
#else
  const char* kExe = "";
#endif
  // Prefer user-updated copy in data_dir_ (Windows/Linux/macOS); otherwise use the copy bundled next to the program
  const std::string data_bin = data_dir_ + "/local_ai/bin/llama-server" + kExe;
  const std::string exe_bin = exe_dir_ + "/local_ai/bin/llama-server" + kExe;
  std::string bin = platform::FileExists(data_bin) ? data_bin : exe_bin;
  const std::string default_mdir = data_dir_ + "/local_ai/models";
  std::string active_mdir = default_mdir;
  {
    CefRefPtr<CefDictionaryValue> ai_pref = store_.Dict("ai");
    if (ai_pref && ai_pref->HasKey("models_dir") && ai_pref->GetType("models_dir") == VTYPE_STRING) {
      std::string cand = TrimAscii(ai_pref->GetString("models_dir").ToString());
      if (!cand.empty() && cand.size() <= 512) active_mdir = cand;
    }
  }
  const std::vector<std::string> mdirs = {exe_dir_ + "/local_ai/models", active_mdir};

  if (cmd == "aiModels" || cmd == "aiStatus") {
    std::ostringstream o;
    std::vector<std::pair<std::string, long long>> found;
    auto has_found = [&](const std::string& f) {
      return std::any_of(found.begin(), found.end(), [&](const auto& p) { return p.first == f; });
    };
    auto is_gguf_ext = [](std::string ext) {
      for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return ext == ".gguf";
    };
    for (int di = static_cast<int>(mdirs.size()) - 1; di >= 0; --di) {
      std::error_code ec;
      for (auto& e : fs::directory_iterator(mdirs[di], ec)) {
        const auto fn = e.path().filename().string();
        if (!has_found(fn) && e.is_regular_file(ec) && (is_gguf_ext(e.path().extension().string()) || fn == "ggml-base.bin") && e.file_size(ec) > 50ull * 1024 * 1024)
          found.push_back({fn, static_cast<long long>(e.file_size(ec))});
      }
    }
    auto have = [&](const std::string& f) { return std::any_of(found.begin(), found.end(), [&](auto& p) { return p.first == f; }); };
    o << "{\"binary\":" << Jb(platform::FileExists(bin)) << ",\"binaryPath\":" << JsonEscape(bin) << ",\"dirs\":[" << JsonEscape(mdirs[0]) << "," << JsonEscape(mdirs[1]) << "],\"defaultDir\":" << JsonEscape(default_mdir) << ",\"customDir\":" << Jb(active_mdir != default_mdir) << ",\"catalog\":[";
    bool first = true;
    for (auto& c : ai::Catalog()) {
      o << (first ? "" : ",") << "{\"file\":" << JsonEscape(c.file) << ",\"label\":" << JsonEscape(c.label) << ",\"desc\":" << JsonEscape(c.desc) << ",\"ram\":" << c.ram_mb << ",\"installed\":" << Jb(have(c.file)) << ",\"roles\":[";
      for (size_t i = 0; i < c.roles.size(); ++i) o << (i ? "," : "") << JsonEscape(c.roles[i]);
      o << "]}"; first = false;
    }
    o << "],\"found\":[";
    first = true;
    for (auto& f : found) {
      o << (first ? "" : ",") << "{\"file\":" << JsonEscape(f.first) << ",\"size\":" << f.second << ",\"roles\":[";
      auto r = ai::ModelRoles(f.first);
      for (size_t i = 0; i < r.size(); ++i) o << (i ? "," : "") << JsonEscape(r[i]);
      o << "]}"; first = false;
    }
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    CheckOomWatchdog();
    const bool up = g_server.Alive();
    const int total_ram = platform::TotalRamMb();
    const int avail_ram = platform::AvailRamMb();
    const int oom_floor = std::max(768, total_ram / 16);
    const bool has_bin = platform::FileExists(bin);
    const bool inst_active = g_install.Alive();
    std::string inst_log, inst_err = g_install.error;
    if (g_install.started || inst_active || !inst_err.empty()) {
      std::string raw;
      platform::ReadFileText(data_dir_ + "/local_ai/install_engine.log", 256 * 1024, &raw);
      std::istringstream ls(raw);
      std::string ln;
      while (std::getline(ls, ln)) {
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        if (!ln.empty()) inst_log = ln;
      }
      if (inst_log.size() > 260) inst_log = inst_log.substr(0, 260);
      if (!inst_active && !has_bin && g_install.started) {
        if (inst_err.empty()) inst_err = inst_log.empty() ? "llama-server installation did not complete" : inst_log;
        else if (!inst_log.empty() && inst_err.find(inst_log) == std::string::npos) inst_err += " — " + inst_log;
      }
    }
    std::shared_ptr<ModelDl> primary;
    for (auto& kv : g_dls) if (kv.second && kv.second->active) { primary = kv.second; break; }
    if (!primary && !g_last_dl_file.empty()) { auto it = g_dls.find(g_last_dl_file); if (it != g_dls.end()) primary = it->second; }
    auto writeDl = [&](const ModelDl& d) {
      const int pct = d.total > 0 ? std::max(0, std::min(100, static_cast<int>((d.got * 100LL) / d.total))) : -1;
      o << "{\"active\":" << Jb(d.active) << ",\"file\":" << JsonEscape(d.file) << ",\"got\":" << d.got << ",\"total\":" << d.total
        << ",\"percent\":" << pct << ",\"done\":" << Jb(d.done) << ",\"error\":" << JsonEscape(d.error) << "}";
    };
    o << "],\"download\":";
    if (primary) writeDl(*primary); else { ModelDl empty; writeDl(empty); }
    o << ",\"downloads\":[";
    bool first_dl = true;
    for (auto& kv : g_dls) {
      if (!kv.second) continue;
      o << (first_dl ? "" : ","); writeDl(*kv.second); first_dl = false;
    }
    o << "],\"install\":{\"active\":" << Jb(inst_active)
      << ",\"done\":" << Jb(has_bin) << ",\"error\":" << JsonEscape(has_bin ? "" : inst_err) << ",\"log\":" << JsonEscape(inst_log) << "},\"x\":[";
    o << "],\"ramTotalMb\":" << total_ram << ",\"ramAvailMb\":" << avail_ram << ",\"oomFloorMb\":" << oom_floor << ",\"oomStopped\":" << Jb(g_oom_stopped) << ",\"oomMessage\":" << JsonEscape(g_oom_msg);
    o << ",\"server\":{\"running\":" << Jb(up) << ",\"port\":" << (up ? g_server.port : 0) << ",\"key\":" << JsonEscape(up ? g_server.key : "") << ",\"file\":" << JsonEscape(up ? g_server.file : "")
      << "},\"url\":" << JsonEscape(s->HasKey("ai_url") ? s->GetString("ai_url").ToString() : "http://127.0.0.1:11434/v1")
      << ",\"model\":" << JsonEscape(s->HasKey("ai_model") ? s->GetString("ai_model").ToString() : "") << "}";
    return ok(o.str());
  }
  if (cmd == "aiHttp") {   // {id, url, method, body}: only this computer's own model servers, only the /v1/ API
    const int id = m->HasKey("id") ? m->GetInt("id") : 0;
    const std::string url = Str(m, "url"), body = Str(m, "body");
    std::string rest;
    if (url.rfind("http://127.0.0.1:", 0) == 0) rest = url.substr(17);
    else if (url.rfind("http://localhost:", 0) == 0) rest = url.substr(17);
    const size_t sl = rest.find('/');
    if (id <= 0 || rest.empty() || sl == std::string::npos || sl == 0 || sl > 5 || rest.substr(sl).rfind("/v1/", 0) != 0 || body.size() > (4u << 20)) return err("only this computer's own model server can be called");
    const int port = atoi(rest.substr(0, sl).c_str());
    CefRefPtr<CefRequest> rq = CefRequest::Create();
    rq->SetURL(url);
    rq->SetMethod(Str(m, "method") == "POST" ? "POST" : "GET");
    CefRequest::HeaderMap hm;
    if (Str(m, "method") == "POST") {
      hm.insert({"Content-Type", "application/json"});
      CefRefPtr<CefPostData> pd = CefPostData::Create();
      CefRefPtr<CefPostDataElement> el = CefPostDataElement::Create();
      el->SetToBytes(body.size(), body.data());
      pd->AddElement(el);
      rq->SetPostData(pd);
    }
    if (g_server.Alive() && g_server.port == port) hm.insert({"Authorization", "Bearer " + g_server.key});
    rq->SetHeaderMap(hm);
    rq->SetFlags(UR_FLAG_SKIP_CACHE);
    g_http[id] = CefURLRequest::Create(rq, new AiHttpClient(this, id), nullptr);
    return ok("{}");
  }
  if (cmd == "aiHttpAbort") {
    const int id = m->HasKey("id") ? m->GetInt("id") : 0;
    auto it = g_http.find(id);
    if (it != g_http.end()) { CefRefPtr<CefURLRequest> r = it->second; g_http.erase(it); if (r) r->Cancel(); }
    return ok("{}");
  }
  if (cmd == "aiInstallEngine") {   // fetches or updates llama-server (official llama.cpp release from GitHub) for Windows, Linux, and macOS
    const bool force_update = m->HasKey("force") && m->GetType("force") == VTYPE_BOOL && m->GetBool("force");
    if (!force_update && platform::FileExists(bin)) return ok("{\"ok\":true,\"already\":true,\"binary\":true}");
    if (g_install.Alive()) return ok("{\"ok\":true,\"alreadyRunning\":true}");
    if (force_update) g_server.Reset();
    std::error_code e1;
    const std::string dest = data_dir_ + "/local_ai";
    fs::create_directories(dest + "/bin", e1);
    const std::string log = dest + "/install_engine.log";
    g_install.Reset();
    g_install.started = true;
    g_install.error.clear();
    std::string script;
    std::vector<std::string> argv;
#if defined(_WIN32)
    script =
      "$ErrorActionPreference='Stop'; try { [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12 -bor 3072 } catch { [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12 }\r\n"
      "try {\r\n"
      "$dest='" + PsQuote(dest) + "'; $arm=($env:PROCESSOR_ARCHITECTURE -eq 'ARM64'); $tmp=Join-Path $env:TEMP 'sps_llama'; Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $tmp | Out-Null\r\n"
      "Write-Output 'Checking llama.cpp releases for Windows...'\r\n"
      "$url=''; $name=''\r\n"
      "$pats=if($arm){@('*-bin-win-cpu-arm64.zip','*-bin-win-vulkan-arm64.zip','*-bin-win-opencl-adreno-arm64.zip','*-bin-win-arm64*.zip','*-bin-win-*arm64*.zip','*win*arm64*.zip')}else{@('*-bin-win-cpu-x64.zip','*-bin-win-vulkan-x64.zip','*-bin-win-avx2-x64.zip','*-bin-win-noavx-x64.zip','*-bin-win-openblas-x64.zip','*-bin-win-*x64*.zip','*win*x64*.zip','*win64*.zip','*windows*x64*.zip')}\r\n"
      "function Pick-WinAsset([string[]]$links) { foreach($pat in $pats){ $rx='^' + [regex]::Escape($pat).Replace('\\*','.*') + '$'; foreach($lnk in $links){ $fn=($lnk -split '/')[-1]; if($fn -match $rx -and $fn -notmatch 'cudart|sycl'){ return $lnk } } }; return '' }\r\n"
      "try {\r\n"
      "  $apiRaw=''; if(Get-Command curl.exe -ErrorAction SilentlyContinue){ $apiRaw=(& curl.exe -fsSL -A 'SPS-Browser' --connect-timeout 20 'https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=10' 2>$null) -join \"`n\" }\r\n"
      "  if(-not $apiRaw){ $apiRaw=(Invoke-WebRequest 'https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=10' -UseBasicParsing -Headers @{'User-Agent'='SPS-Browser'} -TimeoutSec 25).Content }\r\n"
      "  $rels=$apiRaw | ConvertFrom-Json\r\n"
      "  foreach($r in @($rels)){ if($url){ break }; $names=@($r.assets | ForEach-Object { $_.name }); $pick=Pick-WinAsset $names; if($pick){ $a=$r.assets | Where-Object { $_.name -eq $pick } | Select-Object -First 1; if($a){ $url=$a.browser_download_url; $name=$a.name } } }\r\n"
      "} catch { Write-Output ('API lookup skipped: ' + $_.Exception.Message) }\r\n"
      "if(-not $url){\r\n"
      "  Write-Output 'Checking GitHub releases page directly...'\r\n"
      "  $tags=@()\r\n"
      "  try {\r\n"
      "    $relHtml=''; if(Get-Command curl.exe -ErrorAction SilentlyContinue){ $relHtml=(& curl.exe -fsSL -A 'SPS-Browser' --connect-timeout 20 'https://github.com/ggml-org/llama.cpp/releases' 2>$null) -join \"`n\" }\r\n"
      "    if(-not $relHtml){ $relHtml=(Invoke-WebRequest 'https://github.com/ggml-org/llama.cpp/releases' -UseBasicParsing -Headers @{'User-Agent'='SPS-Browser'} -TimeoutSec 25).Content }\r\n"
      "    $tags=@([regex]::Matches($relHtml,'/ggml-org/llama\\.cpp/releases/tag/(b[0-9]+)') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique -First 10)\r\n"
      "  } catch {}\r\n"
      "  foreach($tag in $tags){\r\n"
      "    if($url){ break }\r\n"
      "    try {\r\n"
      "      $expUrl='https://github.com/ggml-org/llama.cpp/releases/expanded_assets/' + $tag\r\n"
      "      $html=''; if(Get-Command curl.exe -ErrorAction SilentlyContinue){ $html=(& curl.exe -fsSL -A 'SPS-Browser' --connect-timeout 20 $expUrl 2>$null) -join \"`n\" }\r\n"
      "      if(-not $html){ $html=(Invoke-WebRequest $expUrl -UseBasicParsing -Headers @{'User-Agent'='SPS-Browser'} -TimeoutSec 25).Content }\r\n"
      "      $links=@([regex]::Matches($html,'href=\"([^\"]+\\.zip)\"') | ForEach-Object { $_.Groups[1].Value })\r\n"
      "      $m=Pick-WinAsset $links\r\n"
      "      if($m){ $url=if($m -match '^http'){$m}else{'https://github.com'+$m}; $name=($m -split '/')[-1] }\r\n"
      "    } catch {}\r\n"
      "  }\r\n"
      "}\r\n"
      "if(-not $url){\r\n"
      "  $name=if($arm){'llama-b13584-bin-win-cpu-arm64.zip'}else{'llama-b13584-bin-win-cpu-x64.zip'}\r\n"
      "  $url='https://github.com/ggml-org/llama.cpp/releases/download/b13584/' + $name\r\n"
      "  Write-Output ('Using verified release fallback: ' + $name)\r\n"
      "}\r\n"
      "Write-Output ('Downloading ' + $name + '...')\r\n"
      "$zip=Join-Path $tmp 'e.zip'; $ProgressPreference='SilentlyContinue'\r\n"
      "if(Get-Command curl.exe -ErrorAction SilentlyContinue){ & curl.exe -fSL --retry 3 -A 'SPS-Browser' $url -o $zip }\r\n"
      "if(-not (Test-Path $zip) -or (Get-Item $zip).Length -lt 100000){ Invoke-WebRequest $url -OutFile $zip -UseBasicParsing -Headers @{'User-Agent'='SPS-Browser'} -TimeoutSec 300 }\r\n"
      "Write-Output 'Extracting llama.cpp...'\r\n"
      "$xdir=Join-Path $tmp 'x'; try { Expand-Archive -Force $zip $xdir } catch { Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory($zip, $xdir) }\r\n"
      "$f=Get-ChildItem -Recurse $xdir -Filter llama-server.exe | Select-Object -First 1\r\n"
      "if(-not $f){ $f=Get-ChildItem -Recurse $xdir -Filter server.exe | Select-Object -First 1 }\r\n"
      "if(-not $f){ throw 'llama-server.exe was not found in the downloaded archive.' }\r\n"
      "Write-Output 'Installing llama-server and runtime libraries...'\r\n"
      "try { Stop-Process -Name llama-server -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 400 } catch {}\r\n"
      "$binDir=Join-Path $dest 'bin'; New-Item -ItemType Directory -Force $binDir | Out-Null\r\n"
      "Copy-Item -Force -Recurse (Join-Path $f.Directory.FullName '*') $binDir\r\n"
      "if($f.Name -ne 'llama-server.exe'){ Copy-Item -Force $f.FullName (Join-Path $binDir 'llama-server.exe') }\r\n"
      "$installed=Join-Path $binDir 'llama-server.exe'\r\n"
      "if(-not (Test-Path $installed) -or (Get-Item $installed).Length -lt 100000){ throw 'llama-server.exe verification failed.' }\r\n"
      "Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue\r\n"
      "Write-Output 'llama.cpp installed and verified.'\r\n"
      "} catch { Write-Output ('ERROR: ' + $_.Exception.Message); exit 1 }\r\n";
    const std::string sf = dest + "/install_engine.ps1";
    { std::ofstream(sf, std::ios::binary | std::ios::trunc) << script; }
    argv = {"powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", sf};
#else
    script =
      "set -e\ndest=\"" + dest + "\"\nos=$(uname -s)\narch=$(uname -m)\n"
      "echo \"Checking llama.cpp releases for $os ($arch)...\"\n"
      "if [ \"$os\" = Darwin ]; then\n"
      "  if [ \"$arch\" = arm64 ]; then pats='bin-macos-arm64'; else pats='bin-macos-x64'; fi\n"
      "else\n"
      "  case \"$arch\" in\n"
      "    x86_64|amd64) pats='bin-ubuntu-x64 bin-ubuntu-vulkan-x64 bin-linux-x64' ;;\n"
      "    aarch64|arm64) pats='bin-ubuntu-arm64 bin-linux-arm64' ;;\n"
      "    *) echo \"Unsupported architecture: $arch\"; exit 1 ;;\n"
      "  esac\n"
      "fi\n"
      "url=''\n"
      "api=$(curl -fsSL -A 'SPS-Browser' --connect-timeout 20 'https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=10' 2>/dev/null || true)\n"
      "for pat in $pats; do\n"
      "  [ -n \"$url\" ] && break\n"
      "  url=$(printf '%s' \"$api\" | grep -oE 'https://github\\.com/ggml-org/llama\\.cpp/releases/download/[^\"]+\\.(tar\\.gz|zip)' | grep \"$pat\" | grep -viE 'cudart|sycl' | head -1 || true)\n"
      "done\n"
      "if [ -z \"$url\" ]; then\n"
      "  echo 'Checking GitHub releases page directly...'\n"
      "  tags=$(curl -fsSL -A 'SPS-Browser' --connect-timeout 20 'https://github.com/ggml-org/llama.cpp/releases' 2>/dev/null | grep -oE '/ggml-org/llama\\.cpp/releases/tag/b[0-9]+' | sed 's|.*/||' | awk '!seen[$0]++' | head -10 || true)\n"
      "  for tag in $tags; do\n"
      "    [ -n \"$url\" ] && break\n"
      "    html=$(curl -fsSL -A 'SPS-Browser' --connect-timeout 20 \"https://github.com/ggml-org/llama.cpp/releases/expanded_assets/$tag\" 2>/dev/null || true)\n"
      "    for pat in $pats; do\n"
      "      rel=$(printf '%s' \"$html\" | grep -oE 'href=\"[^\"]+\\.(tar\\.gz|zip)\"' | sed 's/^href=\"//;s/\"$//' | grep \"$pat\" | grep -viE 'cudart|sycl' | head -1 || true)\n"
      "      if [ -n \"$rel\" ]; then\n"
      "        case \"$rel\" in http*) url=\"$rel\" ;; *) url=\"https://github.com$rel\" ;; esac\n"
      "        break\n"
      "      fi\n"
      "    done\n"
      "  done\n"
      "fi\n"
      "if [ -z \"$url\" ]; then\n"
      "  if [ \"$os\" = Linux ]; then\n"
      "    if [ \"$arch\" = aarch64 ] || [ \"$arch\" = arm64 ]; then\n"
      "      url='https://github.com/ggml-org/llama.cpp/releases/download/b12328/llama-b12328-bin-ubuntu-arm64.tar.gz'\n"
      "    else\n"
      "      url='https://github.com/ggml-org/llama.cpp/releases/download/b12328/llama-b12328-bin-ubuntu-x64.tar.gz'\n"
      "    fi\n"
      "    echo \"Using verified release fallback: $(basename \"$url\")\"\n"
      "  fi\n"
      "fi\n"
      "[ -n \"$url\" ] || { echo \"No compatible llama.cpp build found for $os ($arch).\"; exit 1; }\n"
      "echo \"Downloading $(basename \"$url\")...\"\n"
      "t=$(mktemp -d); trap 'rm -rf \"$t\"' EXIT\n"
      "curl -fSL --retry 3 -A 'SPS-Browser' \"$url\" -o \"$t/pkg\"; mkdir -p \"$t/x\"\n"
      "echo 'Extracting llama.cpp...'\n"
      "case \"$url\" in\n"
      "  *.zip) if command -v unzip >/dev/null 2>&1; then unzip -q \"$t/pkg\" -d \"$t/x\"; else python3 -m zipfile -e \"$t/pkg\" \"$t/x\"; fi ;;\n"
      "  *) tar xzf \"$t/pkg\" -C \"$t/x\" ;;\n"
      "esac\n"
      "f=$(find \"$t/x\" -name llama-server -type f | head -1); [ -n \"$f\" ] || { echo 'llama-server is not in that download.'; exit 1; }\n"
      "pkill -f 'local_ai/bin/llama-server' >/dev/null 2>&1 || true; sleep 0.3\n"
      "mkdir -p \"$dest/bin\"; cp -R \"$(dirname \"$f\")\"/. \"$dest/bin/\"; chmod +x \"$dest/bin/llama-server\"\n"
      "if [ \"$os\" = Darwin ]; then xattr -dr com.apple.quarantine \"$dest/bin\" >/dev/null 2>&1 || true; fi\n"
      "[ -s \"$dest/bin/llama-server\" ] || { echo 'llama-server verification failed.'; exit 1; }\n"
      "echo 'llama.cpp installed and verified.'\n";
    const std::string sf = dest + "/install_engine.sh";
    { std::ofstream(sf, std::ios::binary | std::ios::trunc) << script; }
    argv = {"/bin/sh", sf};
#endif
    std::string e;
    if (!SpawnProc(argv, log, &g_install.pid, &g_install.handle, &e)) { g_install.error = e; return err(e); }
    return ok("{\"ok\":true}");
  }
  if (cmd == "aiLog") {   // the last lines the engine wrote: shown when it stops by itself
    std::string t;
    platform::ReadFileText(data_dir_ + (Str(m, "which") == "install" ? "/local_ai/install_engine.log" : "/local_ai/server.log"), 4u << 20, &t);
    if (t.size() > 1800) t = t.substr(t.size() - 1800);
    return ok("{\"text\":" + JsonEscape(t) + "}");
  }
  if (cmd == "aiAuto") {   // look at this computer and choose everything: model, context size, threads
    const int total = platform::TotalRamMb(), avail = platform::AvailRamMb(), cores = platform::CpuCount();
    CefRefPtr<CefDictionaryValue> ad = store_.Dict("ai");
    const bool pressure = ad->HasKey("pressure") && ad->GetType("pressure") == VTYPE_BOOL && ad->GetBool("pressure");
    const ai::AutoPlan p = ai::PlanAuto(total, avail, cores, Str(m, "mode"), pressure);
    std::string use;
    int best = -1;
    for (auto& c : ai::Catalog()) {   // the best model that is already on the disk and fits
      if (c.file.find("mmproj") != std::string::npos) continue;
      bool inst = false;
      for (auto& d : mdirs) { std::error_code ec; if (fs::exists(d + "/" + c.file, ec)) inst = true; }
      if (!inst) continue;
      const bool fits = c.ram_mb + p.ctx / 8 <= p.budget_mb;
      const int score = (c.file == p.model ? 100000 : 0) + (fits ? 50000 : 0) + (fits ? c.ram_mb : -c.ram_mb);
      if (score > best) { best = score; use = c.file; }
    }
    if (use.empty()) {
      for (auto& d : mdirs) {
        std::error_code ec;
        for (auto& e : fs::directory_iterator(d, ec)) {
          if (e.is_regular_file(ec) && e.path().extension() == ".gguf" && e.path().filename().string().find("mmproj") == std::string::npos && e.file_size(ec) > 50ull * 1024 * 1024) {
            use = e.path().filename().string();
            break;
          }
        }
        if (!use.empty()) break;
      }
    }
    int mb = 0;
    for (auto& c : ai::Catalog()) if (c.file == p.model) mb = c.ram_mb;
    const bool reprobe = m->HasKey("reprobe") && m->GetType("reprobe") == VTYPE_BOOL && m->GetBool("reprobe");
    const GpuProbeInfo gpu = ProbeGpuOnce(data_dir_, reprobe);
    const std::string backend = DetectServerBackend(bin);
    const ai::HwProfile hw = ai::TuneHardware(total, avail, cores, gpu.name, gpu.vram_mb, backend, pressure);
    const int tuned_ctx = std::min(p.ctx, hw.ctx);
    return ok("{\"ramMb\":" + std::to_string(total) + ",\"availMb\":" + std::to_string(avail) + ",\"cores\":" + std::to_string(cores) + ",\"budgetMb\":" + std::to_string(p.budget_mb) +
              ",\"ctx\":" + std::to_string(tuned_ctx) + ",\"threads\":" + std::to_string(hw.threads) + ",\"model\":" + JsonEscape(p.model) + ",\"modelMb\":" + std::to_string(mb) +
              ",\"use\":" + JsonEscape(use) + ",\"low\":" + Jb(p.low) + ",\"pressure\":" + Jb(pressure) +
              ",\"gpuName\":" + JsonEscape(hw.gpu_name) + ",\"gpuVendor\":" + JsonEscape(hw.gpu_vendor) + ",\"vramMb\":" + std::to_string(hw.vram_mb) +
              ",\"gpuLayers\":" + std::to_string(hw.gpu_layers) + ",\"batchSize\":" + std::to_string(hw.batch_size) +
              ",\"tier\":" + JsonEscape(hw.tier) + ",\"backend\":" + JsonEscape(hw.backend) + ",\"hwReason\":" + JsonEscape(hw.reason) + "}");
  }
  if (cmd == "aiStart") {
    const std::string file = Str(m, "file");
    std::string file_ext = file.size() >= 5 ? file.substr(file.size() - 5) : "";
    for (char& c : file_ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (file.empty() || file.find_first_of("/\\") != std::string::npos || file.size() < 6 || file_ext != ".gguf") return err("bad model name");
    if (file.find("mmproj") != std::string::npos) return err("This is a vision projector (eyes) add-on. Start its matching Vision model instead — it loads automatically.");
    std::string path;
    for (int di = static_cast<int>(mdirs.size()) - 1; di >= 0; --di) { if (platform::FileExists(mdirs[di] + "/" + file)) { path = mdirs[di] + "/" + file; break; } }
    if (path.empty()) return err("model file not found in " + active_mdir);
    if (!platform::FileExists(bin)) return err("llama-server is not installed. Put it in " + bin + " (or use an Ollama / LM Studio address in Settings).");
    if (g_server.Alive() && g_server.file == file) return ok("{\"port\":" + std::to_string(g_server.port) + ",\"key\":" + JsonEscape(g_server.key) + ",\"already\":true}");
    const bool force_ram = m->HasKey("forceRam") && m->GetType("forceRam") == VTYPE_BOOL && m->GetBool("forceRam");
    if (!force_ram) {
      const int total_ram = platform::TotalRamMb();
      const int avail_ram = platform::AvailRamMb();
      const int oom_floor = std::max(768, total_ram / 16);
      int est_mb = 0;
      for (auto& c : ai::Catalog()) if (c.file == file) { est_mb = c.ram_mb; break; }
      if (est_mb <= 0) {
        std::error_code ec_sz;
        const auto sz = fs::file_size(path, ec_sz);
        if (!ec_sz) est_mb = static_cast<int>(sz / (1024ull * 1024ull)) + 900;
      }
      if (total_ram > 0 && avail_ram > 0 && est_mb > 0 && (avail_ram - est_mb < oom_floor)) {
        return ok("{\"error\":" + JsonEscape("Memory Guard blocked " + file + ": needs ~" + std::to_string(est_mb) + " MB, but only " + std::to_string(avail_ram) + " MB RAM is free (safe floor: " + std::to_string(oom_floor) + " MB). Close heavy apps or pick a smaller model.") + ",\"oomRisk\":true,\"needMb\":" + std::to_string(est_mb) + ",\"availMb\":" + std::to_string(avail_ram) + ",\"floorMb\":" + std::to_string(oom_floor) + "}");
      }
    }
    g_oom_stopped = false; g_oom_msg.clear(); g_oom_low_ticks = 0;
    g_server.Stop();
    g_server.port = RandomPort(); g_server.key = RandomHex(24); g_server.file = file;
    std::vector<std::string> argv = {bin};
    int req_ctx = m->HasKey("ctx") ? m->GetInt("ctx") : 4096;
    int req_threads = m->HasKey("threads") ? m->GetInt("threads") : 0;
    int model_mb = 0;
    for (auto& c : ai::Catalog()) if (c.file == file) model_mb = c.ram_mb;
    const int avail_now = platform::AvailRamMb();
    const bool is_vl_model = (file.find("VL") != std::string::npos || file.find("vl") != std::string::npos || file.find("gemma-4") != std::string::npos || file.find("Gemma-4") != std::string::npos || file.find("GLM-4.6V") != std::string::npos || file.find("glm-4.6v") != std::string::npos || file.find("SmolVLM") != std::string::npos || file.find("smolvlm") != std::string::npos || file.find("UI-TARS") != std::string::npos || file.find("ui-tars") != std::string::npos);
    // Downscaled vision screenshots (~1024px) need fewer tokens: keep 4096 on tight RAM, 5120 when plenty is free.
    if (is_vl_model) {
      const int vl_floor = (avail_now > 0 && avail_now < 7500) ? 4096 : 5120;
      if (req_ctx < vl_floor) req_ctx = vl_floor;
    }
    if (!is_vl_model && avail_now > 0 && model_mb > 0 && model_mb + req_ctx / 8 > avail_now * 85 / 100) {
      req_ctx = std::min(req_ctx, 2048);  // prevent RAM exhaustion / heavy swapping for text models
    }
    const GpuProbeInfo gpu_s = ProbeGpuOnce(data_dir_, false);
    const std::string backend_s = DetectServerBackend(bin);
    CefRefPtr<CefDictionaryValue> ad_s = store_.Dict("ai");
    const bool press_s = ad_s && ad_s->HasKey("pressure") && ad_s->GetType("pressure") == VTYPE_BOOL && ad_s->GetBool("pressure");
    const ai::HwProfile hw_s = ai::TuneHardware(platform::TotalRamMb(), avail_now, platform::CpuCount(), gpu_s.name, gpu_s.vram_mb, backend_s, press_s);
    if (req_threads <= 0) req_threads = hw_s.threads;
    for (auto& a : ai::ServerArgs(path, g_server.port, g_server.key, req_ctx, req_threads, hw_s.gpu_layers, hw_s.batch_size)) argv.push_back(a);
    if (file.find("UI-TARS") != std::string::npos || file.find("ui-tars") != std::string::npos) {
      const bool is_tars_7b = (file.find("7B") != std::string::npos || file.find("7b") != std::string::npos);
      const char* mm = is_tars_7b ? "UI-TARS-1.5-7B.mmproj-Q8_0.gguf" : "mmproj-UI-TARS-2B-SFT-f16.gguf";
      for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); break; }
    } else if (file.find("SmolVLM") != std::string::npos || file.find("smolvlm") != std::string::npos) {
      static const char* kMmSmol[] = {"SmolVLM2-2.2B-Instruct-Agentic-GUI-mmproj-f16.gguf", "SmolVLM2-2.2B-Instruct-Agentic-GUI.mmproj-f16.gguf", "SmolVLM2-2.2B-Instruct-Agentic-GUI.mmproj-Q8_0.gguf"};
      for (int mmi = 0; mmi < 3; ++mmi) {
        const char* mm = kMmSmol[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("GLM-4.6V") != std::string::npos || file.find("glm-4.6v") != std::string::npos) {
      static const char* kMmGlm[] = {"mmproj-GLM-4.6V-Flash-BF16.gguf", "mmproj-BF16.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmGlm[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("gemma-4-E4B") != std::string::npos || file.find("gemma-4-e4b") != std::string::npos) {
      static const char* kMmG4[] = {"mmproj-gemma-4-E4B-it-F16.gguf", "mmproj-F16.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmG4[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("Qwen3.5-4B") != std::string::npos || file.find("qwen3.5-4b") != std::string::npos) {
      static const char* kMmQ35_4[] = {"mmproj-Qwen3.5-4B-BF16.gguf", "mmproj-BF16.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmQ35_4[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if ((file.find("Qwen3.5-9B") != std::string::npos || file.find("qwen3.5-9b") != std::string::npos) && file.find("Coder") == std::string::npos && file.find("coder") == std::string::npos) {
      static const char* kMmQ35_9[] = {"mmproj-Qwen3.5-9B-BF16.gguf", "mmproj-BF16.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmQ35_9[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("Qwen3VL-4B") != std::string::npos || file.find("qwen3vl-4b") != std::string::npos || file.find("Qwen3-VL-4B") != std::string::npos || file.find("qwen3-vl-4b") != std::string::npos) {
      static const char* kMmQ3_4[] = {"mmproj-Qwen3VL-4B-Instruct-F16.gguf", "mmproj-Qwen3VL-4B-Instruct-Q8_0.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmQ3_4[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("Qwen3VL") != std::string::npos || file.find("qwen3vl") != std::string::npos || file.find("Qwen3-VL") != std::string::npos || file.find("qwen3-vl") != std::string::npos) {
      static const char* kMmQ3[] = {"mmproj-Qwen3VL-2B-Instruct-F16.gguf", "mmproj-Qwen3VL-2B-Instruct-Q8_0.gguf"};
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmQ3[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    } else if (file.find("VL") != std::string::npos || file.find("vl") != std::string::npos) {
      const bool is_7b_vl = (file.find("7B") != std::string::npos || file.find("7b") != std::string::npos);
      static const char* kMm7B[] = {"mmproj-Qwen2.5-VL-7B-Instruct-Q8_0.gguf", "mmproj-Qwen2.5-VL-7B-Instruct-f16.gguf"};
      static const char* kMm3B[] = {"mmproj-Qwen2.5-VL-3B-Instruct-Q8_0.gguf", "mmproj-Qwen2.5-VL-3B-Instruct-f16.gguf"};
      const char* const* kMmprojs = is_7b_vl ? kMm7B : kMm3B;
      for (int mmi = 0; mmi < 2; ++mmi) {
        const char* mm = kMmprojs[mmi];
        bool found_mm = false;
        for (auto& d : mdirs) if (platform::FileExists(d + "/" + mm)) { argv.push_back("--mmproj"); argv.push_back(d + "/" + mm); found_mm = true; break; }
        if (found_mm) break;
      }
    }
    std::string e;
    std::error_code ec0;
    fs::create_directories(data_dir_ + "/local_ai", ec0);
    if (!Spawn(argv, data_dir_ + "/local_ai/server.log", &e)) { g_server.Reset(); return err(e); }
    return ok("{\"port\":" + std::to_string(g_server.port) + ",\"key\":" + JsonEscape(g_server.key) + "}");
  }
  if (cmd == "aiDownload") {
    const std::string file = Str(m, "file"), url = ai::ModelUrl(file);
    if (url.empty()) return err("that model is not in the download list");
    auto it = g_dls.find(file);
    if (it != g_dls.end() && it->second && it->second->active) return err("this model is already downloading");
    std::error_code ec;
    const std::string dir = mdirs[1];
    fs::create_directories(dir, ec);
    if (ec) return err("could not create the models folder");
    auto dl = std::make_shared<ModelDl>();
    dl->file = file; dl->url = url; dl->dest = dir + "/" + file; dl->part = dl->dest + ".part"; dl->active = true;
    g_dls[file] = dl;
    g_last_dl_file = file;
    CefRefPtr<CefRequest> req = CefRequest::Create();
    req->SetURL(url); req->SetMethod("HEAD"); req->SetFlags(UR_FLAG_SKIP_CACHE);
    dl->probe_req = CefURLRequest::Create(req, new ModelProbeClient(dl), nullptr);
    return ok("{\"started\":true,\"file\":" + JsonEscape(file) + ",\"fast\":true}");
  }
  if (cmd == "aiDownloadCancel") {
    const std::string file = Str(m, "file");
    auto cancelOne = [](const std::shared_ptr<ModelDl>& dl) {
      if (!dl) return;
      {
        std::lock_guard<std::mutex> lk(dl->mu);
        if (!dl->active) return;
        dl->error = "cancelled";
        dl->active = false;
      }
      CancelModelDlRequests(dl);
      CleanupModelChunks(dl);
      std::error_code ec;
      fs::remove(dl->part, ec);
    };
    if (!file.empty()) {
      auto it = g_dls.find(file);
      if (it != g_dls.end()) cancelOne(it->second);
    } else {
      for (auto& kv : g_dls) cancelOne(kv.second);
    }
    return ok("{}");
  }
  if (cmd == "aiDeleteModel") {
    const std::string file = Str(m, "file");
    if (ai::ModelUrl(file).empty()) return err("only downloaded catalog models can be removed here");
    if (g_server.Alive() && g_server.file == file) g_server.Stop();
    std::error_code ec; fs::remove(mdirs[1] + "/" + file, ec);
    return ok("{}");
  }
  if (cmd == "aiStop") { g_server.Stop(); return ok("{}"); }

  if (cmd == "aiTabs") {
    std::ostringstream o; o << "{\"tabs\":[";
    bool first = true;
    for (auto& t : tabs_) {
      if (t.priv || !t.internal.empty() || t.url.rfind("http", 0) != 0) continue;   // never private tabs or browser pages
      o << (first ? "" : ",") << "{\"title\":" << JsonEscape(t.title) << ",\"url\":" << JsonEscape(t.url) << "}"; first = false;
    }
    return ok(o.str() + "]}");
  }
  if (cmd == "aiTerms") {   // permanent one-time AI License Terms & Conditions acceptance (cannot be revoked/deleted until uninstall)
    const std::string op = Str(m, "op");
    const std::string lock_path = data_dir_ + "/.sps_ai_terms.lock";
    const std::string magic = "SPS-AI-TERMS-V1|ACCEPTED";
    CefRefPtr<CefDictionaryValue> d = store_.Dict("ai");
    bool store_ok = d->HasKey("terms_accepted_v1") && d->GetBool("terms_accepted_v1");
    std::string accepted_at = d->HasKey("terms_accepted_at") ? d->GetString("terms_accepted_at").ToString() : "";
    bool file_ok = false;
    {
      std::ifstream lf(lock_path, std::ios::binary);
      if (lf) {
        std::string line;
        std::getline(lf, line);
        if (line.find(magic) == 0) {
          file_ok = true;
          if (accepted_at.empty() && line.size() > magic.size() + 1 && line[magic.size()] == '|') {
            accepted_at = TrimAscii(line.substr(magic.size() + 1));
          }
        }
      }
    }
    auto persist_both = [&](const std::string& ts) {
      d->SetBool("terms_accepted_v1", true);
      d->SetString("terms_accepted_at", ts);
      store_.Save();
      std::error_code ec_t;
      fs::create_directories(data_dir_, ec_t);
      std::ofstream of(lock_path, std::ios::binary | std::ios::trunc);
      if (of) { of << magic << "|" << ts << "\n"; of.flush(); }
    };
    if (store_ok || file_ok) {
      // Self-heal if one copy was removed; never allow revoking or deleting acceptance
      if (accepted_at.empty()) accepted_at = "recorded";
      if (!store_ok || !file_ok) persist_both(accepted_at);
      return ok("{\"accepted\":true,\"at\":" + JsonEscape(accepted_at) + "}");
    }
    if (op == "accept") {
      long long secs = (long long)std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch()).count();
      accepted_at = std::to_string(secs);
      persist_both(accepted_at);
      return ok("{\"accepted\":true,\"at\":" + JsonEscape(accepted_at) + "}");
    }
    return ok("{\"accepted\":false}");
  }
  if (cmd == "aiOpenModelsFolder") {   // the folder where downloaded models live (created when missing)
    std::error_code ec2; fs::create_directories(mdirs[1], ec2);
    platform::OpenPath(mdirs[1]);
    return ok("{\"path\":" + JsonEscape(mdirs[1]) + "}");
  }
  if (cmd == "aiSetModelsDir") {   // change the models folder path (empty string resets to default)
    std::string raw = TrimAscii(Str(m, "path"));
    if (raw.empty() || raw == "default") {
      CefRefPtr<CefDictionaryValue> d = store_.Dict("ai");
      d->Remove("models_dir");
      store_.Save();
      return ok("{\"path\":" + JsonEscape(default_mdir) + ",\"defaultDir\":" + JsonEscape(default_mdir) + ",\"custom\":false}");
    }
    if (raw.size() > 512) return err("folder path is too long");
    // Strip surrounding quotes if pasted from Windows Explorer ("Copy as path")
    if (raw.size() >= 2 && ((raw.front() == '"' && raw.back() == '"') || (raw.front() == '\'' && raw.back() == '\''))) {
      raw = TrimAscii(raw.substr(1, raw.size() - 2));
    }
    // Strip trailing slashes except root
    while (raw.size() > 3 && (raw.back() == '/' || raw.back() == '\\')) raw.pop_back();
    std::error_code ec_d;
    fs::path fp(raw);
    if (!fp.is_absolute()) return err("please enter a full folder path (e.g. D:\\AI_Models or /home/user/models)");
    if (fs::exists(fp, ec_d) && !fs::is_directory(fp, ec_d)) return err("that path is a file, not a folder");
    fs::create_directories(fp, ec_d);
    if (ec_d) return err("could not open or create that folder: " + ec_d.message());
    CefRefPtr<CefDictionaryValue> d = store_.Dict("ai");
    d->SetString("models_dir", raw);
    store_.Save();
    return ok("{\"path\":" + JsonEscape(raw) + ",\"defaultDir\":" + JsonEscape(default_mdir) + ",\"custom\":" + Jb(raw != default_mdir) + "}");
  }
  if (cmd == "aiMemory") {
    CefRefPtr<CefDictionaryValue> d = store_.Dict("ai");
    CefRefPtr<CefListValue> l = d->HasKey("memory") && d->GetType("memory") == VTYPE_LIST ? d->GetList("memory")->Copy() : CefListValue::Create();
    const std::string op = Str(m, "op");
    if (op == "add") {
      std::string f = Str(m, "fact"); if (f.empty() || f.size() > 300) return err("bad fact");
      if (l->GetSize() >= 50) l->Remove(0);
      l->SetString(l->GetSize(), f); d->SetList("memory", l); store_.Save();
    } else if (op == "del") {
      const int at = m->HasKey("index") && m->GetType("index") == VTYPE_INT ? m->GetInt("index") : -1;
      if (at >= 0 && at < static_cast<int>(l->GetSize())) { l->Remove(static_cast<size_t>(at)); d->SetList("memory", l); store_.Save(); }
    } else if (op == "clear") { l = CefListValue::Create(); d->SetList("memory", l); store_.Save(); }
    std::ostringstream o; o << "{\"facts\":[";
    for (size_t i = 0; i < l->GetSize(); ++i) o << (i ? "," : "") << JsonEscape(l->GetString(i).ToString());
    return ok(o.str() + "]}");
  }
  if (cmd == "aiFetch") {
    const std::string url = Str(m, "url");
    if (!ai::IsPublicHttpUrl(url) || url.rfind("https://", 0) != 0) return err("only public https addresses can be read");
    FetchText(url, 400 * 1024, [cb](bool good, const std::string& body) { cb->Success(good ? "{\"body\":" + JsonEscape(body) + "}" : "{\"error\":\"could not load that page\"}"); });
    return true;
  }
  if (cmd == "aiSandbox") {
    const std::string op = Str(m, "op"), rel = Str(m, "path");
    std::string full, why;
    if (!ai::SandboxResolve(root, rel, &full, &why)) return err(why);
    std::error_code ec;
    if (op == "list") {
      std::ostringstream t, o; int n = 0;
      for (auto& e : fs::directory_iterator(full, ec)) { if (e.path().filename() == ".trash") continue; if (++n > 200) break; t << (e.is_directory(ec) ? "[dir] " : "") << e.path().filename().string() << (e.is_regular_file(ec) ? " (" + std::to_string(e.file_size(ec)) + " bytes)" : "") << "\n"; }
      return ok("{\"text\":" + JsonEscape(n ? t.str() : "(empty)") + "}");
    }
    if (op == "read") {
      if (!fs::is_regular_file(full, ec) || fs::file_size(full, ec) > 512 * 1024) return err("not a readable text file");
      std::ifstream f(full, std::ios::binary); std::stringstream ss; ss << f.rdbuf();
      return ok("{\"text\":" + JsonEscape(ss.str().substr(0, 60000)) + "}");
    }
    if (rel.empty()) return err("a path is required");
    if (op == "write") {
      const std::string content = Str(m, "content");
      const std::string bad = ai::BadWriteReason(rel, content);
      if (!bad.empty()) return err("refused: " + bad);
      fs::create_directories(fs::path(full).parent_path(), ec);
      std::ofstream f(full, std::ios::binary | std::ios::trunc); f << content; f.close();
      return ok("{\"path\":" + JsonEscape(rel) + ",\"bytes\":" + std::to_string(content.size()) + "}");
    }
    if (op == "mkdir") { fs::create_directories(full, ec); return ok("{\"path\":" + JsonEscape(rel) + "}"); }
    if (op == "delete") {   // recoverable: moved to .trash inside the sandbox
      if (!fs::is_regular_file(full, ec)) return err("not a file");
      const std::string tdir = root + "/.trash"; fs::create_directories(tdir, ec);
      fs::rename(full, tdir + "/" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + "_" + fs::path(full).filename().string(), ec);
      return ec ? err("could not delete") : ok("{\"path\":" + JsonEscape(rel) + "}");
    }
    if (op == "export") {   // user clicked "Save" on a file card: copy into Downloads under a free name
      if (!fs::is_regular_file(full, ec)) return err("not a file");
      const std::string dl = platform::DownloadsDir(); fs::create_directories(dl, ec);
      fs::path dst = fs::path(dl) / fs::path(full).filename(); int i = 1;
      while (fs::exists(dst, ec) && i < 1000) dst = fs::path(dl) / (fs::path(full).stem().string() + " (" + std::to_string(i++) + ")" + fs::path(full).extension().string());
      fs::copy_file(full, dst, ec);
      if (ec) return err("could not save");
      platform::ShowInFolder(dst.generic_string());
      return ok("{\"path\":" + JsonEscape(dst.generic_string()) + "}");
    }
    if (op == "find") {   // names that contain the text, anywhere inside the sandbox (not the trash)
      std::string q = Str(m, "query"), low;
      for (char c : q) low.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
      if (low.empty() || low.size() > 80) return err("a short search text is needed");
      std::ostringstream t; int n = 0;
      for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator() && n < 100; it.increment(ec)) {
        if (ec) break;
        const std::string name = it->path().filename().string();
        if (name == ".trash") { it.disable_recursion_pending(); continue; }
        std::string ln; for (char c : name) ln.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        if (ln.find(low) != std::string::npos) { ++n; t << fs::relative(it->path(), root, ec).generic_string() << (it->is_directory(ec) ? "/" : "") << "\n"; }
      }
      return ok("{\"text\":" + JsonEscape(n ? t.str() : "(nothing found)") + "}");
    }
    if (op == "copy" || op == "move") {
      std::string to_full, to_why; const std::string to_rel = Str(m, "to");
      if (to_rel.empty() || !ai::SandboxResolve(root, to_rel, &to_full, &to_why)) return err(to_rel.empty() ? "a target path is required" : to_why);
      if (!fs::is_regular_file(full, ec)) return err("not a file");
      if (fs::exists(to_full, ec)) return err("the target already exists");
      const std::string bad = ai::BadWriteReason(to_rel, "x");
      if (!bad.empty()) return err("refused: " + bad);
      fs::create_directories(fs::path(to_full).parent_path(), ec);
      if (op == "copy") fs::copy_file(full, to_full, ec); else fs::rename(full, to_full, ec);
      return ec ? err("could not " + op) : ok("{\"path\":" + JsonEscape(to_rel) + "}");
    }
    if (op == "reveal") { platform::ShowInFolder(full); return ok("{}"); }
    return err("unknown operation");
  }
  return false;
}
}  // namespace sps
