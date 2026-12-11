#include <fstream>
#include "sandbox.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#include "safety.h"

#if defined(_WIN32)
#include <stdlib.h>
extern "C" char** _environ;
#else
extern char** environ;
#endif

namespace sps::sandbox {
namespace fs = std::filesystem;
namespace {
// store.json lookups (no JSON parser needed for flat keys)
size_t Find(const std::string& t, const char* key) { return t.find(std::string("\"") + key + "\""); }
bool StoreHas(const std::string& t, const char* key) { return Find(t, key) != std::string::npos; }
size_t ValuePos(const std::string& t, size_t p) {
  size_t c = t.find(':', p);
  if (c == std::string::npos) return std::string::npos;
  ++c;
  while (c < t.size() && (t[c] == ' ' || t[c] == '\n' || t[c] == '\t' || t[c] == '\r')) ++c;
  return c;
}
bool StoreBool(const std::string& t, const char* key, bool dflt) {
  const size_t p = Find(t, key);
  if (p == std::string::npos) return dflt;
  const size_t v = ValuePos(t, p);
  if (v == std::string::npos) return dflt;
  if (t.compare(v, 4, "true") == 0) return true;
  if (t.compare(v, 5, "false") == 0) return false;
  return dflt;
}
std::string StoreStr(const std::string& t, const char* key, const std::string& dflt) {
  const size_t p = Find(t, key);
  if (p == std::string::npos) return dflt;
  const size_t v = ValuePos(t, p);
  if (v == std::string::npos || t[v] != '"') return dflt;
  std::string out;
  for (size_t i = v + 1; i < t.size() && t[i] != '"'; ++i) { if (t[i] == '\\' && i + 1 < t.size()) ++i; out.push_back(t[i]); }
  return out;
}
std::string Norm(std::string s) { for (auto& c : s) if (c == '\\') c = '/'; return s; }
}  // namespace

std::string OsName() {
#if defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux";
#endif
}

Options LoadOptions(const std::string& t, const std::string& exe_dir, const std::string& data_dir, const std::string& downloads_dir, const std::string& home) {
  Options o;
  o.level = StoreStr(t, "sandbox_level", "high");
  if (o.level != "standard" && o.level != "high" && o.level != "paranoid") o.level = "high";
  const std::string pj = SandboxLevelJson(o.level);
  // an explicit user toggle wins; otherwise the level decides
  o.file_monitor = StoreHas(t, "sandbox_file_monitor") ? StoreBool(t, "sandbox_file_monitor", true) : PolicyFlag(pj, "fileMonitor");
  o.ask_new_programs = StoreBool(t, "sandbox_ask_new_programs", true);
  o.scrub_env = StoreHas(t, "sandbox_scrub_env") ? StoreBool(t, "sandbox_scrub_env", true) : PolicyFlag(pj, "scrubEnv");
#ifdef _WIN32
  // Windows: a Job Object around the browser and a redirected TEMP stop Chromium's own sandbox from launching the GPU process
  // ("GPU process launch failed: error_code=18"), so these two are opt-in here (switch them on in Settings > Sandbox).
  o.temp_jail = StoreBool(t, "sandbox_temp_jail", false);
  o.job_limits = StoreBool(t, "sandbox_job_limits", false);
#else
  o.temp_jail = StoreHas(t, "sandbox_temp_jail") ? StoreBool(t, "sandbox_temp_jail", true) : PolicyFlag(pj, "tempJail");
  o.job_limits = StoreHas(t, "sandbox_job_limits") ? StoreBool(t, "sandbox_job_limits", true) : PolicyFlag(pj, "jobObject");
#endif
  o.block_child = StoreBool(t, "sandbox_block_child_processes", true);
  o.bwrap = StoreHas(t, "sandbox_linux_bwrap") ? StoreBool(t, "sandbox_linux_bwrap", true) : PolicyFlag(pj, "bwrap");
  o.net_isolation = StoreBool(t, "sandbox_net_isolation", false);
  o.exe_dir = Norm(exe_dir);
  o.data_dir = Norm(data_dir);
  o.downloads_dir = Norm(downloads_dir);
  o.home = Norm(home);
  return o;
}

bool PolicyFlag(const std::string& j, const std::string& name) {
  const size_t p = j.find("\"" + name + "\":");
  return p != std::string::npos && j.compare(p + name.size() + 3, 4, "true") == 0;
}
int PolicyInt(const std::string& j, const std::string& name) {
  const size_t p = j.find("\"" + name + "\":");
  return p == std::string::npos ? 0 : std::atoi(j.c_str() + p + name.size() + 3);
}

std::vector<std::string> ParseJsonStrings(const std::string& j) {
  std::vector<std::string> out;
  for (size_t i = 0; i < j.size(); ++i) {
    if (j[i] != '"') continue;
    std::string s;
    for (++i; i < j.size() && j[i] != '"'; ++i) {
      if (j[i] != '\\') { s.push_back(j[i]); continue; }
      if (++i >= j.size()) break;
      switch (j[i]) {
        case 'n': s.push_back('\n'); break;
        case 't': s.push_back('\t'); break;
        case 'r': s.push_back('\r'); break;
        case 'u': {
          if (i + 4 < j.size()) { s.push_back(static_cast<char>(std::strtol(j.substr(i + 1, 4).c_str(), nullptr, 16))); i += 4; }
          break;
        }
        default: s.push_back(j[i]);
      }
    }
    out.push_back(s);
  }
  return out;
}

std::vector<std::string> ScrubEnvironment() {
  std::string pairs;
#if defined(_WIN32)
  char** env = _environ;
#else
  char** env = environ;
#endif
  for (char** e = env; e && *e; ++e) { pairs += *e; pairs += '\n'; }
  const std::vector<std::string> gone = ParseJsonStrings(SandboxScrubEnvJson(pairs));
  for (const std::string& k : gone) {
#if defined(_WIN32)
    _putenv_s(k.c_str(), "");
#else
    unsetenv(k.c_str());
#endif
  }
  return gone;
}

std::string StatusJson(const Options& o, const EnterResult& r) {
  auto arr = [](const std::vector<std::string>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + JsonEscape(v[i]);
    return s + "]";
  };
  return "{\"os\":" + JsonEscape(OsName()) + ",\"level\":" + JsonEscape(o.level) + ",\"policy\":" + SandboxLevelJson(o.level) + ",\"layers\":" + arr(r.layers) + ",\"notes\":" + arr(r.notes) +
         ",\"insideContainer\":" + (r.inside_container ? "true" : "false") + ",\"fileMonitor\":" + (o.file_monitor ? "true" : "false") + "}";
}

// ---------------------------------------------------------------- file monitor
void FileMonitor::Start(const Options& o, Callback cb, int interval_ms) {
  Stop();
  o_ = o;
  cb_ = std::move(cb);
  {
    std::lock_guard<std::mutex> l(mu_);
    if (dirs_.empty()) {
      dirs_ = {o.downloads_dir, o.home + "/Desktop", o.home + "/Documents", o.home};
      dirs_.erase(std::remove(dirs_.begin(), dirs_.end(), std::string()), dirs_.end());
    }
    seen_.clear();
  }
  ScanOnce();  // everything that exists now is old news
  run_ = true;
  th_ = std::thread([this, interval_ms] {
    while (run_) {
      std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
      if (!run_) break;
      try { for (const FileEvent& e : ScanOnce()) if (cb_ && o_.ask_new_programs) cb_(e); } catch (...) {}   // never let the monitor thread end the browser
    }
  });
}
void FileMonitor::Stop() {
  run_ = false;
  if (th_.joinable()) th_.join();
}
void FileMonitor::Forget(const std::string& path) { std::lock_guard<std::mutex> l(mu_); seen_.erase(Norm(path)); }

namespace {
// std::filesystem::path::string() converts through the Windows ANSI code page and THROWS for a file name that has characters outside it
// (any non-Latin file name in Downloads): the exception was uncaught in the monitor thread and closed the whole browser. UTF-8 never throws.
fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string ToUtf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
}  // namespace

std::vector<FileEvent> FileMonitor::ScanOnce() {
  std::vector<FileEvent> events;
  std::vector<std::string> dirs;
  { std::lock_guard<std::mutex> l(mu_); dirs = dirs_; }
  for (const std::string& d : dirs) {
    std::error_code ec;
    const fs::path dp = FromUtf8(d);
    if (!fs::is_directory(dp, ec)) continue;
    // depth: the user's home itself is scanned flat, other folders two levels deep
    const bool flat = Norm(d) == o_.home;
    auto consider = [&](const fs::directory_entry& e) {
     try {
      std::error_code ec2;
      if (!e.is_regular_file(ec2)) return;
      const std::string p = Norm(ToUtf8(e.path()));
      // (std::chrono::clock_cast is missing in Apple's libc++: compare in the file clock itself instead of converting to the system clock)
      const auto ft = e.last_write_time(ec2);
      if (ec2) return;
      const double age = std::chrono::duration<double>(fs::file_time_type::clock::now() - ft).count();
      const bool fresh = age >= -5 && age <= 20.0;  // FRESH_SECONDS in sandbox.rs
      std::lock_guard<std::mutex> l(mu_);
      if (!fresh) { seen_.insert(p); return; }       // an old file is never "a new write"
      if (seen_.count(p)) return;
      seen_.insert(p);
      if (SandboxAskAbout(OsName(), o_.exe_dir, o_.data_dir, o_.home, p, 1, true)) events.push_back({p, "new_program_file"});
     } catch (...) {}   // one odd file must never stop the scan
    };
    if (flat) { fs::directory_iterator it(dp, fs::directory_options::skip_permission_denied, ec), end; for (; !ec && it != end; it.increment(ec)) consider(*it); }
    else {
      fs::recursive_directory_iterator it(dp, fs::directory_options::skip_permission_denied, ec), end;
      for (; !ec && it != end; it.increment(ec)) {
        if (it.depth() > 2) { it.disable_recursion_pending(); continue; }
        consider(*it);
      }
    }
  }
  return events;
}

}  // namespace sps::sandbox

namespace sps::sandbox {
namespace {
int ReadStage(const std::string& d) {
  std::ifstream f(std::filesystem::path(d) / "startup_stage.txt");
  int n = 0; f >> n; return n < 0 ? 0 : (n > 2 ? 2 : n);
}
int g_stage = 0;
}  // namespace
int StartupStage(const std::string& data_dir) { return ReadStage(data_dir); }
int CurrentStage() { return g_stage; }
bool StartupBegin(const std::string& data_dir) {
  std::error_code ec;
  std::filesystem::create_directories(data_dir, ec);
  const std::filesystem::path starting = std::filesystem::path(data_dir) / "starting.flag";
  {
    // The crashes that pushed older installs into reduced "safe" stages came from one bug that is fixed (an exception thrown for a file name with
    // non-Latin letters). Bump kStageEpoch when such a cause is fixed: every install then starts again with all protection layers on, once.
    static const char* kStageEpoch = "34";
    const std::filesystem::path mark = std::filesystem::path(data_dir) / "stage_epoch.txt";
    std::string have; { std::ifstream f(mark); f >> have; }
    if (have != kStageEpoch) {
      std::filesystem::remove(std::filesystem::path(data_dir) / "startup_stage.txt", ec);
      std::filesystem::remove(starting, ec);
      std::ofstream f(mark, std::ios::trunc); f << kStageEpoch << "\n";
    }
  }
  int stage = ReadStage(data_dir);
  if (std::filesystem::exists(starting, ec) && stage < 2) {   // the last start did not reach "done": it crashed (or was killed) while starting
    ++stage;   // 1: the layers that touch Chromium's child processes and the GPU go off; 2: every extra SPS layer goes off (Chromium's own sandbox stays on)
    std::ofstream f(std::filesystem::path(data_dir) / "startup_stage.txt", std::ios::trunc);
    f << stage << "\n";
  }
  g_stage = stage;
  { std::ofstream f(starting, std::ios::trunc); f << "starting\n"; }
  const char* env = std::getenv("SPS_SAFE_MODE");
  return stage >= 2 || (env && std::string(env) == "1");
}
void StartupDone(const std::string& data_dir) {
  std::error_code ec;
  std::filesystem::remove(std::filesystem::path(data_dir) / "starting.flag", ec);
}
EnterResult SafeModeResult(const std::string& data_dir) {
  EnterResult r;
  r.notes.push_back("Safe mode: the last starts did not finish, so the extra SPS sandbox layers are off (Chromium's own process sandbox is still on). Delete " + data_dir + "/startup_stage.txt to try them again.");
  return r;
}
}  // namespace sps::sandbox
