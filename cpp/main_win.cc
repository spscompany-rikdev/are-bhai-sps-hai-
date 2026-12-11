// Windows entry point. With the Chromium sandbox enabled (default) this is built as sps_browser.dll and started by CEF's bootstrap.exe
// (renamed to SPS Browser.exe); otherwise it is a normal GUI executable.
#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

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
  std::ofstream f(g_trace_path, std::ios::app);
  auto where = [&](void* addr) {
    HMODULE m = nullptr; char name[MAX_PATH] = "?";
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(addr), &m);
    if (m) GetModuleFileNameA(m, name, MAX_PATH);
    const std::string n = name;
    const size_t sl = n.find_last_of("\\/");
    f << " " << (sl == std::string::npos ? n : n.substr(sl + 1)) << " rva 0x" << std::hex << (reinterpret_cast<ULONG_PTR>(addr) - reinterpret_cast<ULONG_PTR>(m)) << std::dec << "\n";
  };
  f << "exception 0x" << std::hex << c << std::dec << " thread " << GetCurrentThreadId() << "\n";
  where(ep->ExceptionRecord->ExceptionAddress);
  void* frames[24] = {};
  const USHORT n = CaptureStackBackTrace(0, 24, frames, nullptr);
  for (USHORT i = 0; i < n; ++i) where(frames[i]);
  // When the crash jumped to a bad address the normal stack walk ends there. Scan the top of the crashing thread's own stack for return addresses
  // that point into our modules: the first one after the crash address is the function that made the bad call.
  {
    ULONG_PTR sp = 0;
#if defined(_M_X64)
    sp = static_cast<ULONG_PTR>(ep->ContextRecord->Rsp);
#elif defined(_M_ARM64)
    sp = static_cast<ULONG_PTR>(ep->ContextRecord->Sp);
#elif defined(_M_IX86)
    sp = static_cast<ULONG_PTR>(ep->ContextRecord->Esp);
#endif
    MEMORY_BASIC_INFORMATION mbi{};
    if (sp && VirtualQuery(reinterpret_cast<void*>(sp), &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
      const ULONG_PTR end = reinterpret_cast<ULONG_PTR>(mbi.BaseAddress) + mbi.RegionSize;
      f << " -- stack scan\n";
      int shown = 0;
      for (ULONG_PTR a = sp; a + sizeof(void*) <= end && a < sp + 96 * sizeof(void*) && shown < 12; a += sizeof(void*)) {
        void* v = *reinterpret_cast<void**>(a);
        HMODULE m = nullptr;
        if (v && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(v), &m) && m) { where(v); ++shown; }
      }
    }
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

// After a crash: name the functions in crash_trace.txt using sps_symbols.txt (made from the linker map at build time).
void ResolveTrace(const std::string& data) {
  const std::string tp = data + "/crash_trace.txt", sp = sps::platform::ExeDir() + "/sps_symbols.txt";
  std::ifstream t(tp);
  if (!t) return;
  // Only the part after the LAST "== resolved" marker is new: earlier versions stopped at the first marker, so every crash after the first one was never named.
  std::vector<std::string> lines; std::string l; bool fresh = false;
  while (std::getline(t, l)) {
    if (l.find("== resolved") != std::string::npos) { lines.clear(); fresh = false; continue; }
    lines.push_back(l);
    if (l.find("SPS Browser.dll rva 0x") != std::string::npos) fresh = true;
  }
  t.close();
  if (!fresh || lines.empty()) return;
  std::ifstream sf(sp);
  if (!sf) return;
  std::vector<std::pair<unsigned long long, std::string>> syms;
  while (std::getline(sf, l)) {
    const size_t sp1 = l.find(' ');
    if (sp1 == std::string::npos) continue;
    syms.emplace_back(std::strtoull(l.substr(0, sp1).c_str(), nullptr, 16), l.substr(sp1 + 1));
  }
  std::ofstream o(tp, std::ios::app);
  o << "== resolved with sps_symbols.txt\n";
  for (const std::string& x : lines) {
    const size_t r = x.find("SPS Browser.dll rva 0x");
    if (r == std::string::npos) continue;
    const unsigned long long rva = std::strtoull(x.c_str() + r + 22, nullptr, 16);
    auto it = std::upper_bound(syms.begin(), syms.end(), std::make_pair(rva, std::string("\x7f")));
    if (it != syms.begin()) { --it; o << "0x" << std::hex << rva << std::dec << " = " << it->second << " +0x" << std::hex << (rva - it->first) << std::dec << "\n"; }
  }
}

// Chromium starts its GPU (and other) helper processes in a Windows AppContainer, which can only read folders that grant access to
// "ALL APPLICATION PACKAGES". A folder inside the user's profile (our per-user install, or an unzipped copy) does not, so the helper could not be started
// ("GPU process launch failed: error_code=18") on PCs with a real graphics card. Chrome's own installer sets the same read-only rights. Done once per folder.
void GrantAppContainerRead(const std::string& dir, const std::string& data) {
  const std::string marker = data + "/appcontainer_acl.txt";
  { std::ifstream m(marker); std::string d; if (m && std::getline(m, d) && d == dir) return; }
  char sys[MAX_PATH] = {};
  if (!GetSystemDirectoryA(sys, MAX_PATH)) return;
  std::string d = dir;
  for (char& c : d) if (c == '/') c = '\\';
  std::string cmd = std::string("\"") + sys + "\\icacls.exe\" \"" + d + "\" /grant *S-1-15-2-1:(OI)(CI)(RX) *S-1-15-2-2:(OI)(CI)(RX) /T /C /Q";
  STARTUPINFOA si = {}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
  PROCESS_INFORMATION pi = {};
  if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return;
  const DWORD w = WaitForSingleObject(pi.hProcess, 60000);
  DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
  if (w == WAIT_OBJECT_0 && code == 0) { std::ofstream m(marker, std::ios::trunc); m << dir << "\n"; }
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
  ResolveTrace(data);
  AddVectoredExceptionHandler(1, TraceException);
  std::stringstream store;
  { std::ifstream f(data + "/store.json", std::ios::binary); store << f.rdbuf(); }
  char prof[MAX_PATH] = {};
  const DWORD pn = GetEnvironmentVariableA("USERPROFILE", prof, MAX_PATH);
  std::string home = pn ? prof : data;
  for (char& c : home) if (c == '\\') c = '/';
  const auto opts = sps::sandbox::LoadOptions(store.str(), sps::platform::ExeDir(), data, sps::platform::DownloadsDir(), home);
  GrantAppContainerRead(sps::platform::ExeDir(), data);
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
