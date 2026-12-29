// Downloads: where files go, how many run at once, the question before very large files, the built-in content scan, quarantine,
// the scan log and what happens after a download finishes.  Settings used here: download_path, ask_download_location,
// max_concurrent_downloads, auto_open_download_folder_after_save, download_progress_in_title, auto_open_types, scan_downloads,
// fast_download_scanning, scan_archives_before_saving, skip_safe_file_deep_scan, max_download_scan_mb, download_scan_sample_kb,
// ask_before_large_downloads, large_download_warning_mb, trusted_download_domains, allow_trusted_download_domains,
// keep_download_scan_log, block_unknown_executable_sources, quarantine_blocked_downloads, block_insecure_downloads.
// (open_pdf_in_browser is a browser preference, see ApplyExtraPreferences.)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include <set>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"
#include "include/cef_urlrequest.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "platform.h"
#include "safety.h"
#include "shell.h"

namespace sps {
namespace {
namespace fs = std::filesystem;
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string FileName(std::string n) {
  for (char& c : n) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) c = '_';
  if (n.empty() || n == "." || n == "..") n = "download";
  return n.substr(0, 150);
}
std::string ExtOf(const std::string& name) {
  const size_t d = name.rfind('.');
  return d == std::string::npos || d + 1 >= name.size() ? "" : Lower(name.substr(d + 1));
}
std::string HostOfUrl(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  const size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return Lower(h);
}
bool LocalName(const std::string& h) { return h == "localhost" || h == "[::1]" || h.rfind("127.", 0) == 0; }
const std::set<std::string>& SafeFastExt() {
  static const std::set<std::string> s = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "svg", "ico", "mp3", "wav", "ogg", "mp4", "webm", "mkv", "avi", "mov", "pdf", "txt", "csv", "json", "xml", "md"};
  return s;
}
bool ArchiveExt(const std::string& e) { return e == "zip" || e == "rar" || e == "7z" || e == "tar" || e == "gz" || e == "bz2" || e == "xz"; }
[[maybe_unused]] long long NowMsD() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string Stamp() {
  const std::time_t t = std::time(nullptr);
  char b[32];
  std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  return b;
}
}  // namespace

std::string Shell::DownloadsDir() { return platform::DownloadsDir(); }

// A list setting (JSON list in the store) or, for older text values, one entry per line / comma.
std::vector<std::string> Shell::SettingList(const std::string& key) {
  std::vector<std::string> out;
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  if (s->HasKey(key) && s->GetType(key) == VTYPE_LIST) {
    auto l = s->GetList(key);
    for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_STRING) out.push_back(l->GetString(i).ToString());
  } else if (s->HasKey(key) && s->GetType(key) == VTYPE_STRING) {
    std::string cur;
    for (char c : s->GetString(key).ToString() + "\n") { if (c == '\n' || c == ',' || c == ';' || c == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur.push_back(c); }
  }
  return out;
}

bool Shell::TrustedDownloadHost(const std::string& host) {
  if (!SettingBool("allow_trusted_download_domains") || host.empty()) return false;
  std::vector<std::string> l;
  { std::string cur; for (char c : SettingStr("trusted_download_domains") + "\n") { if (c == '\n' || c == ',' || c == ';' || c == ' ' || c == '\r') { if (!cur.empty()) l.push_back(Lower(cur)); cur.clear(); } else cur.push_back(c); } }
  for (const std::string& d : l) if (host == d || (host.size() > d.size() && host.compare(host.size() - d.size() - 1, std::string::npos, "." + d) == 0)) return true;
  return false;
}

void Shell::OnDownloadStarted(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefBeforeDownloadCallback> cb, const std::string& name, bool* handled) {
  *handled = true;
  const std::string url = item->GetURL(), host = HostOfUrl(url), safe = FileName(name);
  const bool trusted = TrustedDownloadHost(host);
  if (SettingBool("block_insecure_downloads") && url.rfind("http://", 0) == 0 && !LocalName(host)) {
    Notice("Download blocked", safe + " would travel over plain http, where anyone on the network can change it.", true);
    LogEvent("download", host, "blocked: plain http");
    return;
  }
  const DownloadCheck d = CheckDownload(name);
  const bool dbl = d.reason.find("Double extension") != std::string::npos || d.reason.find("right-to-left") != std::string::npos;
  if (d.verdict == Verdict::kBlock && (dbl ? Setting("block_double_extension_downloads", true) : true)) {
    Notice("Download blocked", d.reason, true);
    LogEvent("download", host, "blocked: " + d.reason);
    return;  // no callback = cancelled
  }
  if (d.verdict != Verdict::kAllow && SettingBool("block_unknown_executable_sources") && !trusted) {
    Notice("Download blocked", safe + " is a program and " + (host.empty() ? "its source" : host) + " is not on your trusted list.", true);
    LogEvent("download", host, "blocked: program from an untrusted source");
    return;
  }
  if (d.verdict != Verdict::kAllow && Setting("warn_executable_downloads", true)) Notice("Careful: program file", d.reason, false);
  BigDl b;
  b.cb = cb;
  b.dl.id = item->GetId();
  b.dl.name = safe;
  b.dl.url = url;
  b.dl.trusted = trusted;
  b.dl.verdict = d.verdict == Verdict::kAllow ? "allow" : "program";
  const long long total = item->GetTotalBytes();
  const long long limit = static_cast<long long>(SettingNum("large_download_warning_mb")) * 1024 * 1024;
  if (SettingBool("ask_before_large_downloads") && limit > 0 && total > limit) {
    big_pending_.push_back(b);
    if (big_pending_.size() == 1)
      EmitBar("bigdl", "bigdl", safe + " is " + std::to_string(total / (1024 * 1024)) + " MB. Download it?", {"Download", "Cancel"});
    return;
  }
  DownloadBegin(b);
}

void Shell::DownloadBigAnswer(const std::string& action) {
  if (big_pending_.empty()) return;
  BigDl b = big_pending_.front();
  big_pending_.erase(big_pending_.begin());
  if (action == "Download") DownloadBegin(b);
  else if (b.cb) { /* no Continue = the download is cancelled */ Notice("Download cancelled", b.dl.name, false); }
  if (!big_pending_.empty()) EmitBar("bigdl", "bigdl", big_pending_.front().dl.name + " is a large file. Download it?", {"Download", "Cancel"});
}


namespace {
constexpr int kWebFastChunks = 8;
constexpr long long kWebFastMinBytes = 5LL * 1024 * 1024;

struct WebChunk {
  int idx = 0;
  long long start = 0, end = 0, got = 0;
  bool done = false;
  std::string path;
  CefRefPtr<CefURLRequest> req;
};

struct FastWebDl {
  std::mutex mu;
  uint32_t id = 0;
  CefRefPtr<Shell> shell;
  CefRefPtr<CefBeforeDownloadCallback> cb;
  std::string url, final_url, target, cache_dir, meta_path, etag, last_mod;
  long long total = 0, got = 0, last_emit_ms = 0, last_save_ms = 0;
  bool active = true, paused = false, falling_back = false, started_chunks = false;
  CefRefPtr<CefURLRequest> probe_req;
  std::vector<std::shared_ptr<WebChunk>> chunks;
};

std::mutex g_fast_dls_mu;
std::map<uint32_t, std::shared_ptr<FastWebDl>> g_fast_dls;

std::string CacheKeyForUrl(const std::string& url) {
  // Deterministic 64-bit FNV-1a hash in hex (safe filename on Windows/Linux/macOS)
  uint64_t h = 14695981039346656037ULL;
  for (unsigned char c : url) { h ^= c; h *= 1099511628211ULL; }
  char buf[24];
  std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
  return buf;
}

void SaveWebCheckpoint(const std::shared_ptr<FastWebDl>& dl) {
  if (!dl || dl->meta_path.empty()) return;
  std::ostringstream o;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    o << "{\"url\":" << JsonEscape(dl->url)
      << ",\"final_url\":" << JsonEscape(dl->final_url)
      << ",\"target\":" << JsonEscape(dl->target)
      << ",\"total\":" << dl->total
      << ",\"chunks\":" << static_cast<int>(dl->chunks.size())
      << ",\"etag\":" << JsonEscape(dl->etag)
      << ",\"last_mod\":" << JsonEscape(dl->last_mod)
      << ",\"got\":[";
    for (size_t i = 0; i < dl->chunks.size(); ++i) o << (i ? "," : "") << (dl->chunks[i] ? dl->chunks[i]->got : 0);
    o << "]}";
  }
  const std::string tmp = dl->meta_path + ".tmp";
  std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
  if (f) {
    const std::string s = o.str();
    f.write(s.data(), static_cast<std::streamsize>(s.size()));
    f.close();
    std::error_code ec;
    fs::rename(tmp, dl->meta_path, ec);
  }
}

void CleanupWebCacheDir(const std::string& cache_dir) {
  if (cache_dir.empty()) return;
  std::error_code ec;
  fs::remove_all(cache_dir, ec);
}

void CancelWebRequests(const std::shared_ptr<FastWebDl>& dl) {
  CefRefPtr<CefURLRequest> pr;
  std::vector<CefRefPtr<CefURLRequest>> cr;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    pr = dl->probe_req; dl->probe_req = nullptr;
    for (auto& ch : dl->chunks) {
      if (ch && ch->req) { cr.push_back(ch->req); ch->req = nullptr; }
    }
  }
  if (pr) pr->Cancel();
  for (auto& r : cr) r->Cancel();
}

void UnregisterFastDl(uint32_t id) {
  std::lock_guard<std::mutex> lk(g_fast_dls_mu);
  g_fast_dls.erase(id);
}

void FallbackWebDl(const std::shared_ptr<FastWebDl>& dl, const std::string& reason) {
  CefRefPtr<CefBeforeDownloadCallback> cb;
  std::string target, url, cache_dir;
  uint32_t id = 0;
  CefRefPtr<Shell> sh;
  std::vector<CefRefPtr<CefURLRequest>> to_cancel;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    if (!dl->active || dl->falling_back) return;
    dl->falling_back = true;
    dl->active = false;
    cb = dl->cb; dl->cb = nullptr;
    target = dl->target; url = dl->url; id = dl->id; sh = dl->shell; cache_dir = dl->cache_dir;
    for (auto& ch : dl->chunks) {
      if (ch && ch->req) { to_cancel.push_back(ch->req); ch->req = nullptr; }
    }
  }
  for (auto& r : to_cancel) r->Cancel();
  CleanupWebCacheDir(cache_dir);
  UnregisterFastDl(id);
  if (cb) {
    if (CefCurrentlyOn(TID_UI)) {
      cb->Continue(target, false);
      if (sh) sh->FastDlProgress(id, 0, -1, "saving to " + target);
    } else {
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefBeforeDownloadCallback> c, CefRefPtr<Shell> s, uint32_t i, std::string t) {
        c->Continue(t, false);
        if (s) s->FastDlProgress(i, 0, -1, "saving to " + t);
      }, cb, sh, id, target));
    }
  } else if (sh) {
    sh->FastDlFallbackToBrowser(id, url, reason);
  }
}

void MergeWebChunks(const std::shared_ptr<FastWebDl>& dl) {
  std::vector<std::string> paths;
  std::string target, cache_dir;
  long long total = 0;
  uint32_t id = 0;
  CefRefPtr<Shell> sh;
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    if (!dl->active) return;
    dl->active = false;
    target = dl->target; total = dl->total; id = dl->id; sh = dl->shell; cache_dir = dl->cache_dir;
    for (const auto& ch : dl->chunks) paths.push_back(ch->path);
  }
  // Stage the merged file inside the private cache dir so Downloads/ only ever sees the final complete file.
  const std::string tmp = cache_dir + "/merged.tmp";
  std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
  bool ok_merge = static_cast<bool>(out);
  std::vector<char> buf(1024 * 1024);
  if (ok_merge) {
    for (const auto& p : paths) {
      std::ifstream in(p, std::ios::binary);
      if (!in) { ok_merge = false; break; }
      while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize g = in.gcount();
        if (g > 0) out.write(buf.data(), g);
        if (!out) { ok_merge = false; break; }
      }
      in.close();
      if (!ok_merge) break;
    }
  }
  out.close();
  UnregisterFastDl(id);
  std::error_code ec;
  if (ok_merge) {
    fs::rename(tmp, target, ec);
    if (ec) {
      // Cross-drive fallback (cache dir on C:, Downloads on another drive)
      ec.clear();
      fs::copy_file(tmp, target, fs::copy_options::overwrite_existing, ec);
    }
    if (!ec && sh) {
      CleanupWebCacheDir(cache_dir);
      sh->FastDlComplete(id, target, total);
      return;
    }
  }
  CleanupWebCacheDir(cache_dir);
  if (sh) sh->FastDlFallbackToBrowser(id, dl->url, "merge failed");
}

class WebChunkClient : public CefURLRequestClient {
 public:
  WebChunkClient(std::shared_ptr<FastWebDl> dl, std::shared_ptr<WebChunk> ch, bool append_mode)
      : dl_(std::move(dl)), ch_(std::move(ch)),
        out_(ch_->path, std::ios::binary | (append_mode ? std::ios::app : std::ios::trunc)) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    out_.close();
    ch_->req = nullptr;
    const int status = (r && r->GetResponse()) ? r->GetResponse()->GetStatus() : 0;
    const long long expected = ch_->end - ch_->start + 1;
    bool need_fallback = false, all_done = false;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) return;
      if (r->GetRequestStatus() != UR_SUCCESS || (status != 206 && status != 200) || failed_ || ch_->got != expected) {
        need_fallback = true;
      } else {
        ch_->done = true;
        all_done = true;
        for (const auto& c : dl_->chunks) if (!c || !c->done) { all_done = false; break; }
      }
    }
    SaveWebCheckpoint(dl_);
    if (need_fallback) { FallbackWebDl(dl_, "server blocked parallel range download"); return; }
    if (all_done) MergeWebChunks(dl_);
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest>, const void* d, size_t n) override {
    if (failed_ || !out_) return;
    bool emit = false, save_cp = false;
    long long got = 0, total = 0;
    uint32_t id = 0;
    CefRefPtr<Shell> sh;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) return;
    }
    out_.write(static_cast<const char*>(d), static_cast<std::streamsize>(n));
    if (!out_) { failed_ = true; return; }
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      ch_->got += static_cast<long long>(n);
      long long sum = 0;
      for (const auto& c : dl_->chunks) if (c) sum += c->got;
      dl_->got = sum;
      const long long now = NowMsD();
      if (now - dl_->last_emit_ms >= 220) {
        dl_->last_emit_ms = now;
        emit = true;
        got = dl_->got;
        total = dl_->total;
        id = dl_->id;
        sh = dl_->shell;
      }
      if (now - dl_->last_save_ms >= 3000) {
        dl_->last_save_ms = now;
        save_cp = true;
      }
    }
    if (save_cp) SaveWebCheckpoint(dl_);
    if (emit && sh) sh->FastDlProgress(id, got, total, "fast download (" + std::to_string(kWebFastChunks) + " streams)");
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  std::shared_ptr<FastWebDl> dl_;
  std::shared_ptr<WebChunk> ch_;
  std::ofstream out_;
  bool failed_ = false;
  IMPLEMENT_REFCOUNTING(WebChunkClient);
};

class WebProbeClient : public CefURLRequestClient {
 public:
  explicit WebProbeClient(std::shared_ptr<FastWebDl> dl) : dl_(std::move(dl)) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    std::string final_url, etag, last_mod;
    long long cl = 0;
    bool accepts_ranges = false;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      dl_->probe_req = nullptr;
      if (!dl_->active || dl_->falling_back) return;
    }
    if (r && r->GetRequestStatus() == UR_SUCCESS && r->GetResponse()) {
      auto resp = r->GetResponse();
      const int st = resp->GetStatus();
      if (st == 200 || st == 206) {
        final_url = resp->GetURL().ToString();
        const std::string ar = Lower(resp->GetHeaderByName("Accept-Ranges").ToString());
        accepts_ranges = (ar.find("bytes") != std::string::npos);
        const std::string cls = resp->GetHeaderByName("Content-Length").ToString();
        if (!cls.empty()) cl = atoll(cls.c_str());
        etag = resp->GetHeaderByName("ETag").ToString();
        last_mod = resp->GetHeaderByName("Last-Modified").ToString();
      }
    }
    if (!accepts_ranges || cl < kWebFastMinBytes) {
      FallbackWebDl(dl_, "normal download");
      return;
    }
    if (final_url.empty()) final_url = dl_->url;

    // Check if a valid multi-day checkpoint exists in the private download_cache folder!
    std::error_code ec;
    fs::create_directories(dl_->cache_dir, ec);
    bool resume_ok = false;
    if (fs::exists(dl_->meta_path, ec)) {
      std::ifstream mf(dl_->meta_path, std::ios::binary);
      std::stringstream ss; ss << mf.rdbuf();
      CefRefPtr<CefValue> mv = CefParseJSON(ss.str(), JSON_PARSER_RFC);
      if (mv && mv->GetType() == VTYPE_DICTIONARY) {
        auto md = mv->GetDictionary();
        const long long saved_total = md->HasKey("total") ? static_cast<long long>(md->GetDouble("total")) : -1;
        const std::string saved_etag = md->HasKey("etag") ? md->GetString("etag").ToString() : "";
        const std::string saved_lm = md->HasKey("last_mod") ? md->GetString("last_mod").ToString() : "";
        const int saved_chunks = md->HasKey("chunks") ? md->GetInt("chunks") : 0;
        if (saved_total == cl && saved_chunks == kWebFastChunks &&
            (saved_etag.empty() || etag.empty() || saved_etag == etag) &&
            (saved_lm.empty() || last_mod.empty() || saved_lm == last_mod)) {
          resume_ok = true;
        }
      }
    }

    std::vector<std::shared_ptr<WebChunk>> chunks;
    std::vector<bool> append_flags(kWebFastChunks, false);
    long long initial_got = 0;
    uint32_t id = 0;
    CefRefPtr<Shell> sh;
    bool all_done = true;
    {
      std::lock_guard<std::mutex> lk(dl_->mu);
      if (!dl_->active || dl_->falling_back) return;
      dl_->cb = nullptr;  // drop Chromium callback; OnDownloadChanged will cancel Chromium's stream
      dl_->final_url = final_url;
      dl_->etag = etag;
      dl_->last_mod = last_mod;
      dl_->total = cl;
      dl_->started_chunks = true;
      id = dl_->id;
      sh = dl_->shell;
      const long long piece = cl / kWebFastChunks;
      for (int i = 0; i < kWebFastChunks; ++i) {
        auto ch = std::make_shared<WebChunk>();
        ch->idx = i;
        ch->start = i * piece;
        ch->end = (i == kWebFastChunks - 1) ? (cl - 1) : ((i + 1) * piece - 1);
        ch->path = dl_->cache_dir + "/part." + std::to_string(i);
        const long long expected = ch->end - ch->start + 1;
        if (resume_ok && fs::exists(ch->path, ec)) {
          const long long existing = static_cast<long long>(fs::file_size(ch->path, ec));
          if (!ec && existing > 0 && existing <= expected) {
            ch->got = existing;
            append_flags[i] = true;
            if (existing == expected) ch->done = true;
          } else {
            fs::remove(ch->path, ec);
          }
        } else if (!resume_ok) {
          fs::remove(ch->path, ec);
        }
        initial_got += ch->got;
        if (!ch->done) all_done = false;
        chunks.push_back(ch);
      }
      dl_->got = initial_got;
      dl_->chunks = chunks;
    }
    SaveWebCheckpoint(dl_);
    if (all_done) {
      MergeWebChunks(dl_);
      return;
    }
    if (sh) sh->FastDlProgress(id, initial_got, cl, resume_ok && initial_got > 0 ? "resumed from checkpoint" : ("fast download (" + std::to_string(kWebFastChunks) + " streams)"));
    for (auto& ch : chunks) {
      if (ch->done) continue;
      const long long req_start = ch->start + ch->got;
      CefRefPtr<CefRequest> req = CefRequest::Create();
      req->SetURL(final_url);
      req->SetMethod("GET");
      req->SetFlags(UR_FLAG_SKIP_CACHE);
      CefRequest::HeaderMap hm;
      hm.insert({"Range", "bytes=" + std::to_string(req_start) + "-" + std::to_string(ch->end)});
      req->SetHeaderMap(hm);
      CefRefPtr<CefURLRequest> ur = CefURLRequest::Create(req, new WebChunkClient(dl_, ch, append_flags[ch->idx]), nullptr);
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
  std::shared_ptr<FastWebDl> dl_;
  IMPLEMENT_REFCOUNTING(WebProbeClient);
};
}  // namespace

void Shell::FastDlProgress(uint32_t id, long long bytes, long long total, const std::string& why) {
  if (!CefCurrentlyOn(TID_UI)) {
    CefRefPtr<Shell> self(this);
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, uint32_t i, long long b, long long t, std::string w) { s->FastDlProgress(i, b, t, w); }, self, id, bytes, total, why));
    return;
  }
  const long long now_ms = NowMsD();
  for (Dl& d : downloads_) {
    if (d.id != id) continue;
    d.bytes = bytes;
    if (total > 0) d.total = total;
    if (d.total > 0) d.percent = static_cast<int>((d.bytes * 100LL) / d.total);
    if (d.state != "canceled" && d.state != "done") d.state = "progress";
    if (!why.empty()) d.why = why;
    if (d.state == "progress") {
      if (d.prev_ms <= 0) {
        d.prev_ms = now_ms; d.prev_bytes = bytes;
      } else if (now_ms - d.prev_ms >= 200) {
        const long long dt = now_ms - d.prev_ms;
        const long long db = std::max(0LL, bytes - d.prev_bytes);
        const long long inst = (db * 1000LL) / dt;
        d.speed_bps = d.speed_bps > 0 ? (d.speed_bps * 3 + inst) / 4 : inst;
        d.prev_ms = now_ms; d.prev_bytes = bytes;
      }
      if (d.total > d.bytes && d.speed_bps > 0) d.eta_sec = (d.total - d.bytes) / d.speed_bps;
      else d.eta_sec = -1;
    }
    break;
  }
  EmitDownloads();
}

void Shell::FastDlComplete(uint32_t id, const std::string& target, long long total) {
  if (!CefCurrentlyOn(TID_UI)) {
    CefRefPtr<Shell> self(this);
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, uint32_t i, std::string t, long long tot) { s->FastDlComplete(i, t, tot); }, self, id, target, total));
    return;
  }
  for (Dl& d : downloads_) {
    if (d.id != id) continue;
    d.path = target;
    d.bytes = total;
    d.total = total;
    d.percent = 100;
    d.speed_bps = 0;
    d.eta_sec = -1;
    d.state = "done";
    d.why = "saved (fast download)";
    if (d.scan.empty() && !d.path.empty()) {
      if (SettingBool("scan_downloads") && !d.trusted) { d.scan = "scanning"; ScanDownload(d.id, d.path); }
      else { d.scan = d.trusted ? "trusted" : "off"; FinishDownload(d.id); }
    }
    break;
  }
  ResumeQueued();
  EmitDownloads();
}

void Shell::FastDlFallbackToBrowser(uint32_t id, const std::string& url, const std::string& reason) {
  if (!CefCurrentlyOn(TID_UI)) {
    CefRefPtr<Shell> self(this);
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, uint32_t i, std::string u, std::string r) { s->FastDlFallbackToBrowser(i, u, r); }, self, id, url, reason));
    return;
  }
  LogEvent("download", HostOfUrl(url), "fast download fell back to normal browser download: " + reason);
  downloads_.erase(std::remove_if(downloads_.begin(), downloads_.end(), [id](const Dl& d) { return d.id == id; }), downloads_.end());
  dl_fast_skip_.insert(url);
  if (Tab* a = Active()) if (auto b = BrowserOf(a)) b->GetHost()->StartDownload(url);
  EmitDownloads();
}

bool Shell::FastDlPause(uint32_t id) {
  std::shared_ptr<FastWebDl> dl;
  {
    std::lock_guard<std::mutex> lk(g_fast_dls_mu);
    auto it = g_fast_dls.find(id);
    if (it == g_fast_dls.end()) return false;
    dl = it->second;
  }
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    dl->paused = true;
    dl->active = false;
  }
  SaveWebCheckpoint(dl);
  CancelWebRequests(dl);
  UnregisterFastDl(id);
  return true;
}

bool Shell::FastDlResume(uint32_t id) {
  (void)id;
  return false;  // Resume restarts DownloadBegin which loads the saved checkpoint automatically
}

bool Shell::FastDlCancel(uint32_t id) {
  std::shared_ptr<FastWebDl> dl;
  {
    std::lock_guard<std::mutex> lk(g_fast_dls_mu);
    auto it = g_fast_dls.find(id);
    if (it == g_fast_dls.end()) return false;
    dl = it->second;
    g_fast_dls.erase(it);
  }
  {
    std::lock_guard<std::mutex> lk(dl->mu);
    dl->active = false;
    dl->cb = nullptr;
  }
  // Keep checkpoint files in the private cache dir so the user can resume even days later;
  // Downloads/ stays completely clean with zero .spspart.* files.
  SaveWebCheckpoint(dl);
  CancelWebRequests(dl);
  return true;
}

void Shell::RemovePartialDownloadFiles(const std::string& path, const std::string& why) {
  auto try_remove = [](const std::string& p) {
    if (p.empty()) return;
    std::error_code ec;
    fs::remove(p, ec);
    fs::remove(p + ".crdownload", ec);
    fs::remove(p + ".tmp", ec);
  };
  try_remove(path);
  if (why.rfind("saving to ", 0) == 0) {
    const std::string target = why.substr(10);
    if (target != path) try_remove(target);
  }
}

bool Shell::IsFastDlActive(uint32_t id) {
  std::lock_guard<std::mutex> lk(g_fast_dls_mu);
  auto it = g_fast_dls.find(id);
  if (it == g_fast_dls.end() || !it->second) return false;
  std::lock_guard<std::mutex> dlk(it->second->mu);
  return it->second->active && it->second->started_chunks && !it->second->falling_back;
}

void Shell::DownloadBegin(BigDl b) {
  Dl dl = b.dl;
  int active = 0;
  for (const Dl& x : downloads_) if (x.state == "progress" && !x.held) ++active;
  const int max = std::max(1, static_cast<int>(SettingNum("max_concurrent_downloads")));
  dl.queued = active >= max;
  dl.state = dl.queued ? "paused" : "progress";
  dl.percent = -1;
  downloads_.push_back(dl);
  std::string dir = SettingStr("download_path");
  std::error_code ec;
#ifdef _WIN32
  if (!dir.empty() && (dir[0] == '/' || dir[0] == '\\') && dir.rfind("//", 0) != 0 && dir.rfind("\\\\", 0) != 0) dir.clear();   // "/root/Downloads" and the like are not Windows folders: use the real Downloads folder
#endif
  if (dir.empty() || dir[0] == '~') dir = DownloadsDir();
  fs::create_directories(dir, ec);
  if (ec || !fs::is_directory(dir, ec)) dir = DownloadsDir();
  // a name that is already taken gets " (1)", " (2)" ... so nothing is overwritten and no "replace?" box can freeze the window
  std::string leaf = dl.name;
  {
    std::string stem = leaf, ext;
    const size_t dot = leaf.rfind('.');
    if (dot != std::string::npos && dot > 0) { stem = leaf.substr(0, dot); ext = leaf.substr(dot); }
    for (int n = 1; n < 1000 && platform::FileExists((fs::path(dir) / leaf).string()); ++n) leaf = stem + " (" + std::to_string(n) + ")" + ext;
  }
  std::string target = (fs::path(dir) / leaf).make_preferred().string();
#ifdef _WIN32
  for (char& c : target) if (c == '/') c = '\\';
#endif
  // the native Save-as box is only used when the user turned "Ask where to save" on; the default saves straight to the Downloads folder
  const bool retry = dl_retry_.count(b.dl.url) > 0;
  if (retry) { dl_retry_.erase(b.dl.url); LogEvent("download", HostOfUrl(b.dl.url), "retry with the Save-as box"); }
  const bool fast_skip = dl_fast_skip_.count(b.dl.url) > 0;
  if (fast_skip) dl_fast_skip_.erase(b.dl.url);
  // Keep web downloads on Chromium's native DownloadItem path by default to avoid
  // CefBeforeDownloadCallback drop/cancel crashes on CEF 13x/14x (Local AI 8-stream fast download remains enabled).
  (void)fast_skip;
  const bool try_fast = false;
  if (try_fast) {
    auto fdl = std::make_shared<FastWebDl>();
    fdl->id = dl.id;
    fdl->shell = this;
    fdl->cb = b.cb;
    fdl->url = b.dl.url;
    fdl->target = target;
    fdl->cache_dir = data_dir_ + "/download_cache/" + CacheKeyForUrl(b.dl.url);
    fdl->meta_path = fdl->cache_dir + "/meta.json";
    {
      std::lock_guard<std::mutex> lk(g_fast_dls_mu);
      g_fast_dls[dl.id] = fdl;
    }
    for (Dl& x : downloads_) if (x.id == dl.id) x.why = "checking fast download…";
    CefRefPtr<CefRequest> req = CefRequest::Create();
    req->SetURL(b.dl.url);
    req->SetMethod("HEAD");
    req->SetFlags(UR_FLAG_SKIP_CACHE);
    fdl->probe_req = CefURLRequest::Create(req, new WebProbeClient(fdl), nullptr);
  } else {
    b.cb->Continue(retry ? std::string() : target, retry || Setting("ask_download_location", false));
    for (Dl& x : downloads_) if (x.id == dl.id) x.why = "saving to " + target;
  }
  PushState();
  EmitDownloads();
  EmitTo(chrome_view_, "downloadStarted", "true");
}

void Shell::ResumeQueued() {
  const int max = std::max(1, static_cast<int>(SettingNum("max_concurrent_downloads")));
  int active = 0;
  for (const Dl& x : downloads_) if (x.state == "progress" && !x.held && !x.user_paused) ++active;
  for (Dl& x : downloads_) {
    if (active >= max) break;
    if (x.held && !x.user_paused && x.cb) { x.held = false; x.queued = false; x.state = "progress"; x.want_state = "progress"; x.op_until_ms = NowMsD() + 1800; x.cb->Resume(); ++active; }
  }
}

void Shell::UpdateWindowTitle() {
  if (!window_) return;
  if (app_mode_ || picker_) { window_->SetTitle(app_name_.empty() ? "SPS Browser" : app_name_); return; }
  Tab* a = Active();
  std::string t = (a ? a->title : std::string()) + " - " + (window_name_.empty() ? std::string("SPS Browser") : window_name_ + " (SPS Browser)");
  if (dl_title_pct_ >= 0) t = "[" + std::to_string(dl_title_pct_) + "%] " + t;
  window_->SetTitle(t);
}


namespace {
// Chromium's interrupt reason as words the user can act on.
std::string WhyInterrupted(int r) {
  switch (r) {
    case 1: return "the file could not be written";
    case 2: return "no permission to write in the Downloads folder";
    case 3: return "the disk is full";
    case 5: return "the file name is too long";
    case 6: return "the file is too large for this disk";
    case 7: return "the file was flagged as unsafe";
    case 10: return "temporary file error";
    case 11: return "blocked by a security rule";
    case 12: return "the security check failed";
    case 13: return "the file is shorter than announced";
    case 14: return "the file changed while downloading";
    case 15: return "the file would overwrite its own source";
    case 40: return "cancelled";
    case 41: return "the browser was closing";
    case 50: return "the browser crashed";
    default: break;
  }
  if (r >= 20 && r < 30) return "network problem (error " + std::to_string(r) + ")";
  if (r >= 30 && r < 40) return "the server refused or lost the file (error " + std::to_string(r) + ")";
  return "error " + std::to_string(r);
}
}  // namespace

void Shell::OnDownloadChanged(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> cb) {
  bool ended = false, state_changed = false;
  uint32_t drop_retry_id = 0;
  const long long now_ms = NowMsD();
  for (auto& d : downloads_) {
    if (d.id != item->GetId()) continue;
    if (IsFastDlActive(d.id)) {
      if (cb && !item->IsCanceled()) cb->Cancel();  // abort Chromium's duplicate stream so no .crdownload stays in Downloads/
      continue;  // handled by fast multi-connection downloader
    }
    const std::string prev_state = d.state;
    d.cb = cb;
    d.percent = item->GetPercentComplete();
    d.bytes = item->GetReceivedBytes();
    d.total = item->GetTotalBytes();
    if (!item->GetFullPath().empty()) d.path = item->GetFullPath();
    std::string raw_state = item->IsComplete() ? "done" : item->IsCanceled() ? "canceled" : item->IsInterrupted() ? "failed" : item->IsPaused() ? "paused" : "progress";
    // Honor a very recent Pause/Resume user command until Chromium's asynchronous DownloadItem catches up.
    if (!d.want_state.empty() && (raw_state == "progress" || raw_state == "paused")) {
      if (raw_state == d.want_state) {
        d.want_state.clear();
        d.op_until_ms = 0;
      } else if (now_ms < d.op_until_ms) {
        if (cb) {
          if (d.want_state == "paused" && !item->IsPaused()) cb->Pause();
          else if (d.want_state == "progress" && item->IsPaused()) cb->Resume();
        }
        raw_state = d.want_state;
      } else {
        d.want_state.clear();
        d.op_until_ms = 0;
      }
    } else if (raw_state != "progress" && raw_state != "paused") {
      d.want_state.clear();
      d.op_until_ms = 0;
      d.user_paused = false;
    }
    d.state = raw_state;
    if (d.state != prev_state) state_changed = true;
    if (d.state == "progress" && !d.held) {
      const long long cef_spd = static_cast<long long>(item->GetCurrentSpeed());
      if (d.prev_ms <= 0) {
        d.prev_ms = now_ms;
        d.prev_bytes = d.bytes;
        if (cef_spd > 0) d.speed_bps = cef_spd;
      } else if (now_ms - d.prev_ms >= 200) {
        const long long dt = now_ms - d.prev_ms;
        const long long db = std::max(0LL, d.bytes - d.prev_bytes);
        const long long inst_bps = (db * 1000LL) / dt;
        d.speed_bps = cef_spd > 0 ? cef_spd : (d.speed_bps > 0 ? (d.speed_bps * 3 + inst_bps) / 4 : inst_bps);
        d.prev_ms = now_ms;
        d.prev_bytes = d.bytes;
      } else if (cef_spd > 0) {
        d.speed_bps = cef_spd;
      }
      if (d.total > d.bytes && d.speed_bps > 0) d.eta_sec = (d.total - d.bytes) / d.speed_bps;
      else d.eta_sec = -1;
      if (d.percent < 0 && d.total > 0) d.percent = static_cast<int>((d.bytes * 100LL) / d.total);
    } else {
      d.speed_bps = 0;
      d.eta_sec = -1;
    }
    if (d.state == "failed" && d.why.rfind("saving to", 0) == 0) {
      const int r = static_cast<int>(item->GetInterruptReason());
      const std::string target = d.why.substr(10);
      d.why = WhyInterrupted(r);
      LogError("download failed: " + d.why + " [" + target + "] " + d.url);
      const bool filey = r == 1 || r == 2 || r == 5 || r == 10 || r == 11 || r == 12;
      if (filey && !dl_retry_.count(d.url)) {
        // the automatic save did not work: ask the system Save-as box once and drop the duplicate failed card
        dl_retry_.insert(d.url);
        drop_retry_id = d.id;
        if (Tab* a = Active()) if (auto b = BrowserOf(a)) { b->GetHost()->StartDownload(d.url); Notice("Choose where to save", d.name + " could not be saved automatically (" + d.why + ").", false); }
      }
    }
    if (d.queued && !d.held && !d.user_paused && d.state == "progress") { d.held = true; cb->Pause(); }   // over the limit: wait for a free slot
    if (d.held && (d.state == "paused" || d.state == "progress")) d.state = "paused";
    if (d.state == "canceled") {
      const std::string cpath = d.path, cwhy = d.why;
      RemovePartialDownloadFiles(cpath, cwhy);
      CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string p, std::string w) { if (s && !s->gone_) s->RemovePartialDownloadFiles(p, w); }, CefRefPtr<Shell>(this), cpath, cwhy), 500);
    }
    if (d.state != "progress" && d.state != "paused") { d.cb = nullptr; if (d.held) d.held = false; d.user_paused = false; ended = true; }
    if (d.state == "done" && d.scan.empty() && !d.path.empty()) {
      if (SettingBool("scan_downloads") && !d.trusted) { d.scan = "scanning"; ScanDownload(d.id, d.path); }
      else { d.scan = d.trusted ? "trusted" : "off"; FinishDownload(d.id); }
    }
  }
  if (drop_retry_id) {
    downloads_.erase(std::remove_if(downloads_.begin(), downloads_.end(), [drop_retry_id](const Dl& d) { return d.id == drop_retry_id; }), downloads_.end());
    ended = true;
  }
  if (ended) ResumeQueued();
  // percent of the first running download in the window title
  int pct = -1;
  if (SettingBool("download_progress_in_title"))
    for (const Dl& d : downloads_) if (d.state == "progress" && !d.held && d.total > 0) { pct = d.percent; break; }
  if (pct != dl_title_pct_) { dl_title_pct_ = pct; UpdateWindowTitle(); }
  // progress arrives many times a second: the list is only re-sent about 4 times a second (always at once on state change / end)
  static long long last_emit_ms = 0;
  if (ended || state_changed || now_ms - last_emit_ms >= 250) {
    last_emit_ms = now_ms;
    EmitDownloads();
  }
}

void Shell::EmitDownloads() {
  std::ostringstream o;
  o << "[";
  for (size_t i = 0; i < downloads_.size(); ++i) {
    const Dl& d = downloads_[i];
    o << (i ? "," : "") << "{\"id\":" << d.id << ",\"name\":" << JsonEscape(d.name) << ",\"url\":" << JsonEscape(d.url) << ",\"state\":" << JsonEscape(d.state) << ",\"percent\":" << d.percent
      << ",\"bytes\":" << d.bytes << ",\"total\":" << d.total << ",\"speedBps\":" << d.speed_bps << ",\"etaSec\":" << d.eta_sec
      << ",\"why\":" << JsonEscape(d.why) << ",\"scan\":" << JsonEscape(d.scan) << ",\"queued\":" << (d.held ? "true" : "false") << ",\"autoOpen\":" << (d.auto_open ? "true" : "false") << "}";
  }
  o << "]";
  EmitTo(chrome_view_, "downloads", o.str());
  if (panel_ready_) EmitTo(panel_view_, "downloads", o.str());
  if (overlay_open_ && overlay_ready_) EmitTo(overlay_view_, "downloads", o.str());
}

// What happens when a file is saved and (if it was scanned) found clean.
void Shell::FinishDownload(uint32_t id) {
  for (const Dl& d : downloads_) {
    if (d.id != id || d.path.empty()) continue;
    // A Chrome Web Store "Add extension" click downloads a .crx package: install it instead of leaving it in the downloads folder.
    if (ExtOf(d.name) == "crx" || d.url.find("/service/update2/crx") != std::string::npos) {
      std::string data;
      { std::ifstream f(d.path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); data = ss.str(); }
      const std::string path = d.path, name = d.name;
      if (data.size() < 16 || data.size() > 40u * 1024 * 1024) { Notice("Extension not installed", name + " is not a valid extension package.", true); return; }
      const std::string res = InstallExtensionData(data, "file");
      CefRefPtr<CefValue> rv = CefParseJSON(res, JSON_PARSER_RFC);
      const bool good = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->GetBool("ok");
      const std::string msg = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->HasKey("message") ? rv->GetDictionary()->GetString("message").ToString() : std::string();
      Notice(good ? "Extension installed" : "Extension not installed", msg.empty() ? name : msg, !good);
      if (good) { std::error_code ec; fs::remove(path, ec); ++ext_rev_; PushState(); }   // the package is no longer needed once it is installed; the toolbar shows the new extension at once
      return;
    }
    if (d.auto_open && d.scan != "threat" && d.scan != "warning") {
      Toast("Opening " + d.name);
      platform::OpenPath(d.path);
      return;
    }
    if (SettingBool("auto_open_download_folder_after_save")) platform::ShowInFolder(d.path);
    const std::string ext = ExtOf(d.name);
    if (!ext.empty() && d.verdict != "program") {   // programs are never started automatically
      for (const std::string& t : SettingList("auto_open_types")) {
        std::string x = Lower(t);
        while (!x.empty() && (x[0] == '.' || x[0] == '*')) x.erase(0, 1);
        if (x == ext) { platform::OpenPath(d.path); break; }
      }
    }
    return;
  }
}

struct ScanPlan {
  std::string path, name, quarantine_dir, log_path;
  bool content = true, deep = false, archives = false, defender = true, quarantine = true, keep_log = true;
  size_t sample = 512 * 1024;
};

void Shell::ScanDownload(uint32_t id, const std::string& path) {
  std::string name = path;
  for (const Dl& d : downloads_) if (d.id == id) name = d.name;
  const std::string ext = ExtOf(name);
  ScanPlan p;
  p.path = path;
  p.name = name;
  p.quarantine_dir = data_dir_ + "/quarantine";
  p.log_path = data_dir_ + "/download_scan_log.txt";
  p.quarantine = SettingBool("quarantine_blocked_downloads");
  p.keep_log = SettingBool("keep_download_scan_log");
  p.sample = static_cast<size_t>(std::max(16.0, std::min(16384.0, SettingNum("download_scan_sample_kb")))) * 1024;
  p.archives = SettingBool("scan_archives_before_saving") && ArchiveExt(ext);
  const bool fast = SettingBool("fast_download_scanning");
  // deep pattern scan: programs and scripts always, archives when asked, everything else only when "fast" is off and the type is not a plain document
  const DownloadCheck chk = CheckDownload(name);
  bool deep = chk.verdict != Verdict::kAllow || p.archives;
  if (!deep && !fast) deep = !(SettingBool("skip_safe_file_deep_scan") && SafeFastExt().count(ext));
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  const unsigned long long maxScan = static_cast<unsigned long long>(std::max(1.0, SettingNum("max_download_scan_mb"))) * 1024 * 1024;
  if (!ec && size > maxScan && fast) deep = false;       // too large for the deep scan: fast path
  p.deep = deep;
  p.defender = ec || size <= maxScan || !fast;
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce(
      [](CefRefPtr<Shell> s, uint32_t id, ScanPlan p) {
        std::string head, tail;
        {
          std::ifstream f(p.path, std::ios::binary);
          head.resize(p.sample);
          f.read(&head[0], static_cast<std::streamsize>(p.sample));
          head.resize(static_cast<size_t>(f.gcount()));
          if (p.archives) {
            std::error_code e2;
            const auto sz = fs::file_size(p.path, e2);
            const size_t n = static_cast<size_t>(std::min<unsigned long long>(sz, 1024 * 1024));
            std::ifstream g(p.path, std::ios::binary);
            g.seekg(static_cast<std::streamoff>(sz - n));
            tail.resize(n);
            g.read(&tail[0], static_cast<std::streamsize>(n));
            tail.resize(static_cast<size_t>(g.gcount()));
          }
        }
        const ScanResult r = ScanContent(p.name, head, tail, p.deep, p.archives);
        const int av = p.defender ? platform::ScanFile(p.path) : -1;
        bool threat = !r.threats.empty() || av == 1;
        std::string why = r.threats.empty() ? (av == 1 ? "antivirus scanner" : "") : r.threats[0];
        std::string movedTo;
        if (threat) {
          std::error_code ec;
          if (p.quarantine) {   // keep the file for inspection under a harmless name instead of deleting it
            fs::create_directories(p.quarantine_dir, ec);
            const std::string dst = p.quarantine_dir + "/" + std::to_string(id) + "_" + FileName(p.name) + ".quarantine";
            ec.clear();
            fs::rename(p.path, dst, ec);
            if (ec) { ec.clear(); fs::copy_file(p.path, dst, fs::copy_options::overwrite_existing, ec); if (!ec) { movedTo = dst; fs::remove(p.path, ec); } else fs::remove(p.path, ec); }
            else movedTo = dst;
          } else fs::remove(p.path, ec);
        }
        if (p.keep_log) {
          std::error_code ec;
          if (fs::exists(p.log_path, ec) && fs::file_size(p.log_path, ec) > 512 * 1024) fs::remove(p.log_path, ec);
          std::ofstream lg(p.log_path, std::ios::app);
          lg << Stamp() << "\t" << (threat ? "BLOCKED" : r.warnings.empty() ? "clean" : "warning") << "\t" << p.name << "\t" << (threat ? why : r.warnings.empty() ? "" : r.warnings[0]) << "\n";
        }
        CefPostTask(TID_UI, base::BindOnce(
            [](CefRefPtr<Shell> s, uint32_t id, std::string name, bool threat, int av, ScanResult r, std::string why, std::string movedTo) {
              for (auto& d : s->downloads_) {
                if (d.id != id) continue;
                d.scan = threat ? "threat" : av == 2 ? "failed" : !r.warnings.empty() ? "warning" : av == -1 ? "checked" : "clean";
                if (threat) {
                  d.state = "failed";
                  s->Notice("Download removed", name + ": " + why + (movedTo.empty() ? " The file was deleted." : " The file was moved to quarantine."), true);
                } else if (!r.warnings.empty()) s->Notice("Careful with " + name, r.warnings[0], false);
                s->LogEvent("download-scan", HostOfUrl(d.url), name + ": " + (threat ? "blocked (" + why + ")" : r.warnings.empty() ? "clean" : r.warnings[0]));
              }
              if (!threat) s->FinishDownload(id);
              s->PushState();
              if (s->panel_open_ && s->panel_name_ == "downloads") s->ShowPanel("downloads");
            },
            s, id, p.name, threat, av, r, why, movedTo));
      },
      CefRefPtr<Shell>(this), id, p));
}

}  // namespace sps
