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

// Writes the first serious exception (code, address, module+offset) to <data>/crash_trace.txt, so a silent crash can be diagnosed afterwards.
std::string g_trace_path;
LONG CALLBACK TraceException(EXCEPTION_POINTERS* ep) {
  static volatile LONG written = 0;
  const DWORD c = ep->ExceptionRecord->ExceptionCode;
  if (c != 0xC0000005 && c != 0xC0000409 && c != 0x80000003 && c != 0xC0000374 && c != 0xC00000FD && c != 0xE06D7363 + 1) return EXCEPTION_CONTINUE_SEARCH;
  if (InterlockedIncrement(&written) > 5) return EXCEPTION_CONTINUE_SEARCH;
  HMODULE m = nullptr; char name[MAX_PATH] = "?";
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(ep->ExceptionRecord->ExceptionAddress), &m);
  if (m) GetModuleFileNameA(m, name, MAX_PATH);
  std::ofstream f(g_trace_path, std::ios::app);
  f << "exception 0x" << std::hex << c << " at " << ep->ExceptionRecord->ExceptionAddress << " in " << name << " +0x"
    << (reinterpret_cast<ULONG_PTR>(ep->ExceptionRecord->ExceptionAddress) - reinterpret_cast<ULONG_PTR>(m)) << " thread " << std::dec << GetCurrentThreadId() << "\n";
  return EXCEPTION_CONTINUE_SEARCH;
}

int RunMain(HINSTANCE inst, void* sandbox_info) {
  // High-DPI awareness comes from the application manifest (cpp/win/sps_browser.exe.manifest); CefEnableHighDPISupport() no longer exists in current CEF.
  CefMainArgs args(inst);
  const std::string data = DataDir();
  const int cdp = sps::CdpPortFromStore(data);
  CefRefPtr<sps::App> app = new sps::App(SPS_VERSION, data, cdp);
  int code = CefExecuteProcess(args, app, sandbox_info);
  if (code >= 0) return code;
  g_trace_path = data + "/crash_trace.txt";
  AddVectoredExceptionHandler(1, TraceException);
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
