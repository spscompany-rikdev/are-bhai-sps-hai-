// Linux/macOS entry point.
#include <cstdio>
#include <cstdlib>
#include <string>

#include <fstream>
#include <sstream>

#include "app.h"
#include "platform.h"
#include "sandbox.h"
#include "include/cef_command_line.h"

int main(int argc, char* argv[]) {
  CefMainArgs args(argc, argv);
  const char* home = std::getenv("HOME");
  const std::string data = std::string(home ? home : ".") + "/.sps-browser";
  const int cdp = sps::CdpPortFromStore(data);
  CefRefPtr<sps::App> app = new sps::App(SPS_VERSION, data, cdp);
  int code = CefExecuteProcess(args, app, nullptr);
  if (code >= 0) return code;
  sps::platform::InstallCrashTrace(data);
  std::stringstream store;
  { std::ifstream f(data + "/store.json", std::ios::binary); store << f.rdbuf(); }
  const auto opts = sps::sandbox::LoadOptions(store.str(), sps::platform::ExeDir(), data, sps::platform::DownloadsDir(), home ? home : ".");
  // start-up guard: the copy that bubblewrap starts again (SPS_SANDBOX=1) is the same start, not a new one
  const bool again_inside = std::getenv("SPS_SANDBOX") != nullptr && std::string(std::getenv("SPS_SANDBOX")) == "1";
  const bool safe = again_inside ? false : sps::sandbox::StartupBegin(data);
  // may replace this process by bubblewrap (Linux) - then we run again with SPS_SANDBOX=1
  const auto sbx = safe ? sps::sandbox::SafeModeResult(data) : sps::sandbox::Enter(opts, argc, argv);
  sps::SetSandboxStatus(sps::sandbox::StatusJson(opts, sbx));
  CefSettings settings;
  sps::FillSettings(settings, data, cdp);
  // Inside bubblewrap the container is the sandbox (Chromium cannot nest its namespace sandbox).  Outside it Chromium's own sandbox stays on
  // unless the developer asks otherwise (SPS_NO_SANDBOX=1, needed on kernels without user namespaces).
  settings.no_sandbox = sbx.inside_container || std::getenv("SPS_NO_SANDBOX") != nullptr;
#if defined(__linux__)
  // Chromium aborts at start-up ("No usable sandbox") when neither a setuid chrome-sandbox nor user namespaces are available (Ubuntu 24.04 blocks the
  // namespaces by default). Then the browser runs without Chromium's sandbox instead of not starting at all, and says so.
  if (!settings.no_sandbox && !sps::sandbox::ChromiumSandboxUsable(sps::platform::ExeDir())) {
    settings.no_sandbox = true;
    std::fprintf(stderr, "SPS Browser: Chromium's sandbox is not available on this system, so it runs WITHOUT it.\n"
                         "  Fix: sudo chown root:root \"%s/chrome-sandbox\" && sudo chmod 4755 \"%s/chrome-sandbox\"\n", sps::platform::ExeDir().c_str(), sps::platform::ExeDir().c_str());
  }
#endif
  if (!CefInitialize(args, settings, app, nullptr)) return 1;
  sps::ScheduleStartupDone(data);
  CefRunMessageLoop();
  CefShutdown();
  sps::sandbox::StartupDone(data);
  return 0;
}
