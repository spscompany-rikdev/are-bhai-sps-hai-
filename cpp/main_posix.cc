// Linux/macOS entry point.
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
  std::stringstream store;
  { std::ifstream f(data + "/store.json", std::ios::binary); store << f.rdbuf(); }
  const auto opts = sps::sandbox::LoadOptions(store.str(), sps::platform::ExeDir(), data, sps::platform::DownloadsDir(), home ? home : ".");
  // may replace this process by bubblewrap (Linux) - then we run again with SPS_SANDBOX=1
  const auto sbx = sps::sandbox::Enter(opts, argc, argv);
  sps::SetSandboxStatus(sps::sandbox::StatusJson(opts, sbx));
  CefSettings settings;
  sps::FillSettings(settings, data, cdp);
  // Inside bubblewrap the container is the sandbox (Chromium cannot nest its namespace sandbox).  Outside it Chromium's own sandbox stays on
  // unless the developer asks otherwise (SPS_NO_SANDBOX=1, needed on kernels without user namespaces).
  settings.no_sandbox = sbx.inside_container || std::getenv("SPS_NO_SANDBOX") != nullptr;
  if (!CefInitialize(args, settings, app, nullptr)) return 1;
  CefRunMessageLoop();
  CefShutdown();
  return 0;
}
