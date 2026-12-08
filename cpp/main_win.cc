// Windows entry point. With the Chromium sandbox enabled (default) this is built as sps_browser.dll and started by CEF's bootstrap.exe
// (renamed to SPS Browser.exe); otherwise it is a normal GUI executable.
#include <windows.h>

#include <string>

#include <fstream>
#include <sstream>

#include "app.h"
#include "platform.h"
#include "sandbox.h"
#include "include/cef_command_line.h"
#include "include/cef_sandbox_win.h"
#include "include/cef_version_info.h"

namespace {
std::string DataDir() {
  char buf[MAX_PATH] = {};
  DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);
  std::string d = (n ? std::string(buf) : std::string(".")) + "\\SPS Browser";
  CreateDirectoryA(d.c_str(), nullptr);
  for (char& c : d) if (c == '\\') c = '/';
  return d;
}

int RunMain(HINSTANCE inst, void* sandbox_info) {
  // High-DPI awareness comes from the application manifest (cpp/win/sps_browser.exe.manifest); CefEnableHighDPISupport() no longer exists in current CEF.
  CefMainArgs args(inst);
  const std::string data = DataDir();
  const int cdp = sps::CdpPortFromStore(data);
  CefRefPtr<sps::App> app = new sps::App(SPS_VERSION, data, cdp);
  int code = CefExecuteProcess(args, app, sandbox_info);
  if (code >= 0) return code;
  std::stringstream store;
  { std::ifstream f(data + "/store.json", std::ios::binary); store << f.rdbuf(); }
  char prof[MAX_PATH] = {};
  const DWORD pn = GetEnvironmentVariableA("USERPROFILE", prof, MAX_PATH);
  std::string home = pn ? prof : data;
  for (char& c : home) if (c == '\\') c = '/';
  const auto opts = sps::sandbox::LoadOptions(store.str(), sps::platform::ExeDir(), data, sps::platform::DownloadsDir(), home);
  const bool safe = sps::sandbox::StartupBegin(data);
  const auto sbx = safe ? sps::sandbox::SafeModeResult(data) : sps::sandbox::Enter(opts, 0, nullptr);
  sps::SetSandboxStatus(sps::sandbox::StatusJson(opts, sbx));
  CefSettings settings;
  sps::FillSettings(settings, data, cdp);
  if (!sandbox_info) settings.no_sandbox = true;
  if (!CefInitialize(args, settings, app, sandbox_info)) return CefGetExitCode();
  sps::ScheduleStartupDone(data);
  CefRunMessageLoop();
  CefShutdown();
  sps::sandbox::StartupDone(data);
  return 0;
}
}  // namespace

#if defined(CEF_USE_BOOTSTRAP)
CEF_BOOTSTRAP_EXPORT int RunWinMain(HINSTANCE inst, LPWSTR, int, void* sandbox_info, cef_version_info_t*) { return RunMain(inst, sandbox_info); }
#else
int APIENTRY wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
  void* sandbox_info = nullptr;
#if defined(CEF_USE_SANDBOX)
  CefScopedSandboxInfo scoped_sandbox;
  sandbox_info = scoped_sandbox.sandbox_info();
#endif
  return RunMain(inst, sandbox_info);
}
#endif
