// SPS sandbox (C++ half).  Policy decisions come from the Rust core (rust/sps_safety/src/sandbox.rs); this file does the OS work:
//   Windows : Job Object (kill-on-close, UI limits, process cap), DLL-search hardening, process mitigation policies, temp-folder jail, env scrub.
//   Linux   : re-launch under bubblewrap (own pid/ipc/uts namespaces, read-only system, private $HOME and /tmp) + seccomp deny-list, env scrub.
//   macOS   : Seatbelt profile (home is read-only except the profile and Downloads, secrets folders unreadable).
//   all     : file monitor - a new program file (.exe/.sh/.msi ...) that appears in Downloads/Desktop/Home triggers a question to the user.
// Nothing in this file includes CEF, so it is unit-tested with a plain compiler (tests/sandbox_test.cc).
#pragma once
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace sps::sandbox {

struct Options {
  std::string level = "high";            // standard | high | paranoid
  bool file_monitor = true, ask_new_programs = true, scrub_env = true, temp_jail = true, job_limits = true;
  bool block_child = true, bwrap = true, net_isolation = false;
  std::string exe_dir, data_dir, downloads_dir, home;
};

struct EnterResult {
  bool relaunched = false;               // Linux: the process was replaced by bubblewrap (never true when execv succeeded - it does not return)
  bool inside_container = false;         // already running under bubblewrap -> CEF must not try its own namespace sandbox
  std::vector<std::string> layers;       // what is really active, e.g. "job-object", "env-scrub"
  std::vector<std::string> notes;        // what could not be enabled and why (shown in Settings > Sandbox)
};

// Pure parts (identical on every OS, covered by tests)
Options LoadOptions(const std::string& store_json, const std::string& exe_dir, const std::string& data_dir, const std::string& downloads_dir, const std::string& home);
std::string OsName();                    // "windows" | "linux" | "macos"
bool PolicyFlag(const std::string& level_json, const std::string& name);
int PolicyInt(const std::string& level_json, const std::string& name);
std::vector<std::string> ParseJsonStrings(const std::string& json_array);
std::vector<std::string> ScrubEnvironment();       // unsets secrets (API keys, tokens, cloud credentials) in this process, returns the removed names
std::string StatusJson(const Options& o, const EnterResult& r);

// Start-up guard (same on every OS). If the previous start never finished (crash while starting), a marker file "startup_stage.txt" is created in the data
// folder and from then on the extra SPS sandbox layers (Job Object / process mitigations / bubblewrap + seccomp / Seatbelt) stay off, so a layer that does not
// work on this computer can never lock the user out of the browser. Delete startup_stage.txt (or set SPS_SAFE_MODE=0 is NOT needed) to try the layers again.
int StartupStage(const std::string& data_dir);        // 0 normal, 1 = layers that touch child processes / GPU are off, 2 = safe mode
int CurrentStage();                                   // the stage StartupBegin() settled on for this run
bool StartupBegin(const std::string& data_dir);       // true = run in safe mode. Call once, in the browser process, before Enter().
void StartupDone(const std::string& data_dir);        // the start worked (called 15 s after CefInitialize and on a clean exit)
EnterResult SafeModeResult(const std::string& data_dir);

// Platform part: sandbox_win.cc / sandbox_posix.cc
EnterResult Enter(const Options& o, int argc, char** argv);
#if defined(__linux__)
// Can Chromium's own sandbox start here? (setuid chrome-sandbox next to the program, or unprivileged user namespaces.)  Ubuntu 24.04 blocks the second by default.
bool ChromiumSandboxUsable(const std::string& exe_dir);
#endif

struct FileEvent { std::string path, reason; };
class FileMonitor {
 public:
  using Callback = std::function<void(const FileEvent&)>;
  FileMonitor() = default;
  ~FileMonitor() { Stop(); }
  void Start(const Options& o, Callback cb, int interval_ms = 2000);
  void Stop();
  std::vector<FileEvent> ScanOnce();     // one pass over the watched folders (called by the thread; tests call it directly)
  void Forget(const std::string& path);
  void SetWatched(std::vector<std::string> dirs) { std::lock_guard<std::mutex> l(mu_); dirs_ = std::move(dirs); }
 private:
  Options o_;
  Callback cb_;
  std::vector<std::string> dirs_;
  std::set<std::string> seen_;
  std::mutex mu_;
  std::atomic<bool> run_{false};
  std::thread th_;
};

}  // namespace sps::sandbox
