#include <algorithm>
#include <vector>
#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <psapi.h>
#include <tlhelp32.h>

#include "pages.h"
#include "platform.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#include <shlobj.h>
#include <shobjidl.h>

namespace sps::platform {
std::string ExeDir() {
  wchar_t w[MAX_PATH * 2] = {};
  DWORD n = GetModuleFileNameW(nullptr, w, MAX_PATH * 2);
  std::wstring ws(w, n);
  const size_t p = ws.find_last_of(L"\\/");
  if (p != std::wstring::npos) ws.resize(p);
  const int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
  std::string s(static_cast<size_t>(len), '\0');
  WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), s.data(), len, nullptr, nullptr);
  for (char& c : s) if (c == '\\') c = '/';
  return s;
}
std::string FileUrl(const std::string& path) {
  std::string o = "file:///";
  for (char c : path) {
    if (c == '/' || c == ':') o.push_back(c);
    else o += PctEncode(std::string(1, c));
  }
  return o;
}
static bool OsIsDark() {
  DWORD v = 1, sz = sizeof(v);
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz);
  return v == 0;
}
void StyleWindow(void* native) {
  HWND h = static_cast<HWND>(native);
  if (!h) return;
  const BOOL dark = OsIsDark();
  DwmSetWindowAttribute(h, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
  const DWORD corner = 2;  // DWMWCP_ROUND
  DwmSetWindowAttribute(h, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));
  const COLORREF cap = dark ? RGB(0x1b, 0x1c, 0x20) : RGB(0xe9, 0xec, 0xf2);  // = --frame in ui/assets/theme.css
  DwmSetWindowAttribute(h, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof(cap));
  const COLORREF txt = dark ? RGB(0xec, 0xee, 0xf2) : RGB(0x1b, 0x1d, 0x22);
  DwmSetWindowAttribute(h, 36 /*DWMWA_TEXT_COLOR*/, &txt, sizeof(txt));
}
static std::wstring WideEarly(const std::string& s) {
  if (s.empty()) return L"";
  const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring w(static_cast<size_t>(len), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), len);
  return w;
}
void SetWindowIconFile(void* native, const std::string& ico) {
  HWND h = static_cast<HWND>(native);
  if (!h || ico.empty()) return;
  HWND root = GetAncestor(h, GA_ROOT); if (root) h = root;
  static HICON bigIco = nullptr, smallIco = nullptr; static std::string loaded;
  if (loaded != ico) {
    const std::wstring wp = WideEarly(ico);
    bigIco = static_cast<HICON>(LoadImageW(nullptr, wp.c_str(), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_LOADFROMFILE));
    smallIco = static_cast<HICON>(LoadImageW(nullptr, wp.c_str(), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE));
    loaded = ico;
  }
  if (bigIco) SendMessageW(h, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIco));
  if (smallIco) SendMessageW(h, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIco));
}
static std::string Utf8(const std::wstring& ws) {
  const int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
  std::string s(static_cast<size_t>(len), '\0');
  WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), s.data(), len, nullptr, nullptr);
  return s;
}
static std::wstring Wide(const std::string& s) {
  const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring w(static_cast<size_t>(len), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), len);
  return w;
}
std::string DownloadsDir() {
  PWSTR p = nullptr;
  std::string out = ".";
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) { out = Utf8(p); CoTaskMemFree(p); }
  for (char& c : out) if (c == '\\') c = '/';
  return out;
}
void OpenPath(const std::string& path) { ShellExecuteW(nullptr, L"open", Wide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
void ShowInFolder(const std::string& path) {
  std::wstring args = L"/select,\"" + Wide(path) + L"\"";
  for (auto& c : args) if (c == L'/') c = L'\\';
  ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}
bool FileExists(const std::string& path) { return GetFileAttributesW(Wide(path).c_str()) != INVALID_FILE_ATTRIBUTES; }

// DPAPI: the result can only be opened by the same Windows user on the same PC. A fixed "entropy" string is added so that the blob is
// also bound to this program's purpose.
static DATA_BLOB DpapiEntropy() {
  static const char kEntropy[] = "SPS Browser vault key v1";
  DATA_BLOB e;
  e.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);
  e.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy));
  return e;
}
bool OsProtect(const std::string& plain, std::string* wrapped) {
  if (plain.empty() || !wrapped) return false;
  DATA_BLOB in, out = {};
  in.cbData = static_cast<DWORD>(plain.size());
  in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
  DATA_BLOB ent = DpapiEntropy();
  if (!CryptProtectData(&in, L"SPS Browser", &ent, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
  wrapped->assign(reinterpret_cast<char*>(out.pbData), out.cbData);
  LocalFree(out.pbData);
  return true;
}
bool OsUnprotect(const std::string& wrapped, std::string* plain) {
  if (wrapped.empty() || !plain) return false;
  DATA_BLOB in, out = {};
  in.cbData = static_cast<DWORD>(wrapped.size());
  in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(wrapped.data()));
  DATA_BLOB ent = DpapiEntropy();
  if (!CryptUnprotectData(&in, nullptr, &ent, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
  plain->assign(reinterpret_cast<char*>(out.pbData), out.cbData);
  SecureZeroMemory(out.pbData, out.cbData);
  LocalFree(out.pbData);
  return true;
}

void RestrictToOwner(const std::string& path) {
  // %LOCALAPPDATA% is already owner-only; additionally clear inherited ACEs so no other account is ever granted access.
  std::wstring cmd = L"icacls \"" + Wide(path) + L"\" /inheritance:r /grant:r \"%USERNAME%\":F";
  wchar_t ex[2048] = {};
  ExpandEnvironmentStringsW(cmd.c_str(), ex, 2048);
  STARTUPINFOW si = {sizeof(si)};
  si.dwFlags = STARTF_USESHOWWINDOW;
  PROCESS_INFORMATION pi = {};
  if (CreateProcessW(nullptr, ex, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
}
static std::wstring QuoteArg(const std::wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
  std::wstring o = L"\"";
  size_t bs = 0;
  for (wchar_t c : a) {
    if (c == L'\\') { ++bs; continue; }
    if (c == L'"') { o.append(bs * 2 + 1, L'\\'); o += L'"'; bs = 0; continue; }
    o.append(bs, L'\\'); bs = 0; o += c;
  }
  o.append(bs * 2, L'\\');
  return o + L"\"";
}
int RunProcess(const std::vector<std::string>& argv, bool elevated, std::string* output, int timeout_ms) {
  if (argv.empty()) return -1;
  std::wstring params;
  for (size_t i = 1; i < argv.size(); ++i) params += (i > 1 ? L" " : L"") + QuoteArg(Wide(argv[i]));
  if (elevated) {
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    const std::wstring file = Wide(argv[0]);
    sei.lpFile = file.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return -1;
    const DWORD w = WaitForSingleObject(sei.hProcess, static_cast<DWORD>(timeout_ms));
    DWORD code = 1;
    if (w == WAIT_OBJECT_0) GetExitCodeProcess(sei.hProcess, &code); else TerminateProcess(sei.hProcess, 1);
    CloseHandle(sei.hProcess);
    return w == WAIT_OBJECT_0 ? static_cast<int>(code) : -1;
  }
  SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si = {sizeof(si)};
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.hStdOutput = si.hStdError = wr;
  si.hStdInput = INVALID_HANDLE_VALUE;
  PROCESS_INFORMATION pi = {};
  std::wstring cmd = QuoteArg(Wide(argv[0])) + (params.empty() ? L"" : L" " + params);
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { CloseHandle(rd); CloseHandle(wr); return -1; }
  CloseHandle(wr);
  std::string out;
  char buf[4096];
  const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  for (;;) {
    DWORD avail = 0;
    if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
    if (avail) { DWORD n = 0; if (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n && out.size() < 65536) out.append(buf, n); continue; }
    if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) break;
    if (GetTickCount64() > end) { TerminateProcess(pi.hProcess, 1); break; }
  }
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
  if (output) *output = out;
  return static_cast<int>(code);
}
int ScanFile(const std::string& path) {
  // Microsoft Defender command-line scanner (present on normal Windows installs). -DisableRemediation: we only look, the browser decides.
  // newest platform copy in ProgramData (what Windows itself uses), else the one in Program Files
  std::wstring exe;
  wchar_t pd[MAX_PATH] = {};
  if (GetEnvironmentVariableW(L"ProgramData", pd, MAX_PATH)) {
    WIN32_FIND_DATAW fd;
    const std::wstring base = std::wstring(pd) + L"\\Microsoft\\Windows Defender\\Platform\\";
    HANDLE h = FindFirstFileW((base + L"*").c_str(), &fd);
    std::wstring best;
    if (h != INVALID_HANDLE_VALUE) {
      do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.' && std::wstring(fd.cFileName) > best) best = fd.cFileName; } while (FindNextFileW(h, &fd));
      FindClose(h);
    }
    if (!best.empty() && GetFileAttributesW((base + best + L"\\MpCmdRun.exe").c_str()) != INVALID_FILE_ATTRIBUTES) exe = base + best + L"\\MpCmdRun.exe";
  }
  if (exe.empty()) {
    wchar_t pf[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH)) return -1;
    exe = std::wstring(pf) + L"\\Windows Defender\\MpCmdRun.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return -1;
  }
  if (path.find('"') != std::string::npos) return 2;
  std::wstring cmd = L"\"" + exe + L"\" -Scan -ScanType 3 -DisableRemediation -File \"" + Wide(path) + L"\"";
  STARTUPINFOW si = {sizeof(si)};
  PROCESS_INFORMATION pi = {};
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return 2;
  const DWORD w = WaitForSingleObject(pi.hProcess, 180000);
  DWORD code = 1;
  if (w == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code); else TerminateProcess(pi.hProcess, 1);
  CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  if (w != WAIT_OBJECT_0) return 2;
  return code == 0 ? 0 : code == 2 ? 1 : 2;
}

bool OpenInOtherBrowser(const std::string& url) {
  const wchar_t* names[] = {L"chrome.exe", L"msedge.exe", L"brave.exe", L"firefox.exe"};
  for (const wchar_t* n : names)
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", n, Wide(url).c_str(), nullptr, SW_SHOWNORMAL)) > 32) return true;
  return false;
}

bool ReadFileText(const std::string& path, size_t max_bytes, std::string* out) {
  FILE* f = _wfopen(Wide(path).c_str(), L"rb");
  if (!f) return false;
  out->clear();
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) { out->append(buf, n); if (out->size() > max_bytes) { fclose(f); return false; } }
  fclose(f);
  return true;
}
bool SetClipboardText(const std::string& utf8) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
  if (n <= 0 || !OpenClipboard(nullptr)) return false;
  EmptyClipboard();
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(n) * sizeof(wchar_t));
  bool ok = false;
  if (h) {
    wchar_t* p = static_cast<wchar_t*>(GlobalLock(h));
    if (p) { MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, p, n); GlobalUnlock(h); ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr; }
    if (!ok) GlobalFree(h);
  }
  CloseClipboard();
  return ok;
}
int TotalRamMb() { MEMORYSTATUSEX m{}; m.dwLength = sizeof m; return GlobalMemoryStatusEx(&m) ? static_cast<int>(m.ullTotalPhys / (1024 * 1024)) : 0; }
int AvailRamMb() { MEMORYSTATUSEX m{}; m.dwLength = sizeof m; return GlobalMemoryStatusEx(&m) ? static_cast<int>(m.ullAvailPhys / (1024 * 1024)) : 0; }
int CpuCount() { SYSTEM_INFO si{}; GetSystemInfo(&si); return (std::max)(1, static_cast<int>(si.dwNumberOfProcessors)); }

int ProcessMemoryMb() {
  const DWORD self = GetCurrentProcessId();
  std::vector<std::pair<DWORD, DWORD>> procs;   // pid, parent pid
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return 0;
  PROCESSENTRY32W e = {sizeof(e)};
  for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) procs.emplace_back(e.th32ProcessID, e.th32ParentProcessID);
  CloseHandle(snap);
  std::vector<DWORD> tree = {self};
  for (bool grew = true; grew;) {
    grew = false;
    for (auto& p : procs) if (std::find(tree.begin(), tree.end(), p.first) == tree.end() && std::find(tree.begin(), tree.end(), p.second) != tree.end()) { tree.push_back(p.first); grew = true; }
  }
  unsigned long long bytes = 0;
  for (DWORD pid : tree) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) continue;
    PROCESS_MEMORY_COUNTERS pmc = {sizeof(pmc)};
    if (GetProcessMemoryInfo(h, &pmc, sizeof pmc)) bytes += pmc.WorkingSetSize;
    CloseHandle(h);
  }
  return static_cast<int>(bytes / (1024 * 1024));
}

void SetWakeLock(bool on) {
  SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED) : ES_CONTINUOUS);
}

// ------------------------------------------------------------------ browser registration (HKEY_CURRENT_USER only, no UAC)
namespace {
std::string NStr(const std::wstring& w) {
  if (w.empty()) return "";
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  std::string s(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
  return s;
}
bool RegPut(const std::wstring& path, const wchar_t* name, const std::wstring& value) {
  HKEY k = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return false;
  const LONG r = RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
  return r == ERROR_SUCCESS;
}
std::wstring RegGet(const std::wstring& path, const wchar_t* name) {
  HKEY k = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) return L"";
  wchar_t buf[512] = {};
  DWORD sz = sizeof(buf) - sizeof(wchar_t), type = 0;
  const LONG r = RegQueryValueExW(k, name, nullptr, &type, reinterpret_cast<BYTE*>(buf), &sz);
  RegCloseKey(k);
  return r == ERROR_SUCCESS && type == REG_SZ ? std::wstring(buf) : L"";
}
std::wstring ExePathW() {
  wchar_t w[MAX_PATH * 2] = {};
  const DWORD n = GetModuleFileNameW(nullptr, w, MAX_PATH * 2);
  return std::wstring(w, n);
}
const wchar_t* kApp = L"SPS Browser";
const wchar_t* kCaps = L"Software\\SPS Browser\\Capabilities";
const wchar_t* kClient = L"Software\\Clients\\StartMenuInternet\\SPS Browser";
struct FileKind { const wchar_t* progid; const wchar_t* desc; };
const FileKind kKinds[] = {{L"SPSBrowser.HTML", L"SPS Browser HTML Document"}, {L"SPSBrowser.PDF", L"SPS Browser PDF Document"},
                           {L"SPSBrowser.SVG", L"SPS Browser SVG Image"}, {L"SPSBrowser.WEBP", L"SPS Browser WebP Image"},
                           {L"SPSBrowser.MHTML", L"SPS Browser Web Archive"}, {L"SPSBrowser.URL", L"SPS Browser URL"}};
struct Ext { const wchar_t* ext; const wchar_t* progid; const wchar_t* mime; };
const Ext kExts[] = {{L".html", L"SPSBrowser.HTML", L"text/html"}, {L".htm", L"SPSBrowser.HTML", L"text/html"},
                     {L".xhtml", L"SPSBrowser.HTML", L"application/xhtml+xml"}, {L".pdf", L"SPSBrowser.PDF", L"application/pdf"},
                     {L".svg", L"SPSBrowser.SVG", L"image/svg+xml"}, {L".webp", L"SPSBrowser.WEBP", L"image/webp"},
                     {L".mhtml", L"SPSBrowser.MHTML", L"multipart/related"}, {L".mht", L"SPSBrowser.MHTML", L"multipart/related"}};
// extra types that only get the "Open with" entry (never taken over as default)
const wchar_t* kOpenWithOnly[] = {L".png", L".jpg", L".jpeg", L".gif", L".avif", L".txt", L".json", L".xml", L".mp3", L".mp4", L".webm", L".ogg", L".wav"};
}  // namespace

DefaultBrowserInfo QueryDefaultBrowser() {
  DefaultBrowserInfo i;
  i.supported = true;
  i.os = "windows";
  i.how = "Windows only lets you confirm the change yourself: SPS Browser is added to the list and the Default apps page opens on it.";
  i.registered = !RegGet(L"Software\\RegisteredApplications", kApp).empty() && !RegGet(std::wstring(kCaps) + L"\\URLAssociations", L"https").empty();
  const std::wstring https = RegGet(L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice", L"ProgId");
  const std::wstring http = RegGet(L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice", L"ProgId");
  i.is_default = https.rfind(L"SPSBrowser", 0) == 0 && (http.empty() || http.rfind(L"SPSBrowser", 0) == 0);
  std::wstring cur = https;
  if (cur.rfind(L"ChromeHTML", 0) == 0) cur = L"Google Chrome";
  else if (cur.rfind(L"MSEdgeHTM", 0) == 0) cur = L"Microsoft Edge";
  else if (cur.rfind(L"BraveHTML", 0) == 0) cur = L"Brave";
  else if (cur.rfind(L"FirefoxURL", 0) == 0) cur = L"Firefox";
  else if (cur.rfind(L"SPSBrowser", 0) == 0) cur = L"SPS Browser";
  i.current = NStr(cur);
  return i;
}

bool RegisterAsBrowser(std::string* message) {
  const std::wstring exe = ExePathW();
  if (exe.empty()) { if (message) *message = "The program path could not be read."; return false; }
  const std::wstring cmd = L"\"" + exe + L"\" \"%1\"";
  bool ok = true;
  for (const FileKind& k : kKinds) {
    const std::wstring base = std::wstring(L"Software\\Classes\\") + k.progid;
    ok &= RegPut(base, nullptr, k.desc);
    if (std::wstring(k.progid) == L"SPSBrowser.URL") { ok &= RegPut(base, L"URL Protocol", L""); ok &= RegPut(base, L"FriendlyTypeName", L"SPS Browser URL"); }
    ok &= RegPut(base + L"\\DefaultIcon", nullptr, L"\"" + exe + L"\",0");
    ok &= RegPut(base + L"\\shell\\open\\command", nullptr, cmd);
  }
  ok &= RegPut(kCaps, L"ApplicationName", kApp);
  ok &= RegPut(kCaps, L"ApplicationDescription", L"Fast, private, secure web browser");
  ok &= RegPut(kCaps, L"ApplicationIcon", L"\"" + exe + L"\",0");
  for (const wchar_t* sch : {L"http", L"https", L"ftp"}) ok &= RegPut(std::wstring(kCaps) + L"\\URLAssociations", sch, L"SPSBrowser.URL");
  for (const Ext& e : kExts) ok &= RegPut(std::wstring(kCaps) + L"\\FileAssociations", e.ext, e.progid);
  ok &= RegPut(L"Software\\RegisteredApplications", kApp, kCaps);
  // Start menu "Internet" client entry (what Windows lists under Default apps > Web browser)
  ok &= RegPut(kClient, nullptr, kApp);
  ok &= RegPut(std::wstring(kClient) + L"\\Capabilities", L"ApplicationName", kApp);
  ok &= RegPut(std::wstring(kClient) + L"\\Capabilities", L"ApplicationDescription", L"Fast, private, secure web browser");
  ok &= RegPut(std::wstring(kClient) + L"\\Capabilities", L"ApplicationIcon", L"\"" + exe + L"\",0");
  for (const wchar_t* sch : {L"http", L"https", L"ftp"}) ok &= RegPut(std::wstring(kClient) + L"\\Capabilities\\URLAssociations", sch, L"SPSBrowser.URL");
  for (const Ext& e : kExts) ok &= RegPut(std::wstring(kClient) + L"\\Capabilities\\FileAssociations", e.ext, e.progid);
  ok &= RegPut(std::wstring(kClient) + L"\\DefaultIcon", nullptr, L"\"" + exe + L"\",0");
  ok &= RegPut(std::wstring(kClient) + L"\\shell\\open\\command", nullptr, L"\"" + exe + L"\"");
  // App Paths: "SPS Browser.exe" works from Win+R
  ok &= RegPut(L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\SPS Browser.exe", nullptr, exe);
  // "Open with" list and the right-click entry "Open with SPS Browser"
  for (const Ext& e : kExts) ok &= RegPut(std::wstring(L"Software\\Classes\\") + e.ext + L"\\OpenWithProgids", e.progid, L"");
  auto verb = [&](const wchar_t* ext) {
    const std::wstring base = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext + L"\\shell\\SPSBrowser";
    bool r = RegPut(base, nullptr, L"Open with SPS Browser");
    r &= RegPut(base, L"Icon", L"\"" + exe + L"\",0");
    r &= RegPut(base + L"\\command", nullptr, cmd);
    return r;
  };
  for (const Ext& e : kExts) ok &= verb(e.ext);
  for (const wchar_t* e : kOpenWithOnly) ok &= verb(e);
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  if (message) *message = ok ? "SPS Browser is registered: web links, web pages, PDF, SVG, WebP and web archives, and the \"Open with SPS Browser\" entry." : "Some registry entries could not be written.";
  return ok;
}

bool UnregisterAsBrowser(std::string* message) {
  auto del = [](const std::wstring& path) { RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str()); };
  auto delval = [](const std::wstring& path, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) { RegDeleteValueW(k, name); RegCloseKey(k); }
  };
  for (const FileKind& k : kKinds) del(std::wstring(L"Software\\Classes\\") + k.progid);
  del(L"Software\\SPS Browser");
  del(kClient);
  del(L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\SPS Browser.exe");
  delval(L"Software\\RegisteredApplications", kApp);
  for (const Ext& e : kExts) {
    delval(std::wstring(L"Software\\Classes\\") + e.ext + L"\\OpenWithProgids", e.progid);
    del(std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + e.ext + L"\\shell\\SPSBrowser");
  }
  for (const wchar_t* e : kOpenWithOnly) del(std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + e + L"\\shell\\SPSBrowser");
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  if (message) *message = "The registrations of SPS Browser were removed.";
  return true;
}

bool SetAsDefaultBrowser(std::string* message, bool* needs_user_step) {
  if (needs_user_step) *needs_user_step = true;
  std::string m;
  if (!RegisterAsBrowser(&m)) { if (message) *message = m; return false; }
  // Windows 11 opens the page of this program directly; Windows 10 shows the general Default apps page.
  const INT_PTR r = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps?registeredAppUser=SPS%20Browser", nullptr, nullptr, SW_SHOWNORMAL));
  if (r <= 32) {
    const INT_PTR r2 = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"control.exe", L"/name Microsoft.DefaultPrograms", nullptr, SW_SHOWNORMAL));
    if (r2 <= 32) { if (message) *message = "SPS Browser is registered, but Windows Settings could not be opened. Open Settings > Apps > Default apps yourself."; return false; }
  }
  if (message) *message = "SPS Browser is registered. In the window that opened, choose SPS Browser for web links (http and https).";
  return true;
}


// ------------------------------------------------------------------ app shortcuts (Desktop .lnk)
namespace {
std::wstring SafeFile(const std::string& name) {
  std::wstring w = Wide(name.empty() ? "App" : name);
  for (wchar_t& c : w) if (wcschr(L"<>:\"/\\|?*", c) || c < 32) c = L'_';
  while (!w.empty() && (w.back() == L' ' || w.back() == L'.')) w.pop_back();
  if (w.size() > 60) w.resize(60);
  return w.empty() ? L"App" : w;
}
std::wstring DesktopDir() {
  PWSTR p = nullptr;
  std::wstring d;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p)) && p) d = p;
  if (p) CoTaskMemFree(p);
  return d;
}
}  // namespace

bool CreateAppShortcut(const std::string& name, const std::string& url, std::string* error) {
  if (url.find('"') != std::string::npos || name.find('"') != std::string::npos) { if (error) *error = "The name or address contains a quote."; return false; }
  const std::wstring dir = DesktopDir();
  if (dir.empty()) { if (error) *error = "The Desktop folder was not found."; return false; }
  const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  IShellLinkW* link = nullptr;
  bool ok = false;
  if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))) && link) {
    wchar_t exe[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
    link->SetPath(exe);
    link->SetArguments((L"--app-url=\"" + Wide(url) + L"\" --app-name=\"" + Wide(name) + L"\"").c_str());
    link->SetIconLocation(exe, 0);
    link->SetDescription(Wide(name).c_str());
    IPersistFile* pf = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
      ok = SUCCEEDED(pf->Save((dir + L"\\" + SafeFile(name) + L".lnk").c_str(), TRUE));
      pf->Release();
    }
    link->Release();
  }
  if (SUCCEEDED(co)) CoUninitialize();
  if (!ok && error) *error = "The shortcut could not be written to the Desktop.";
  return ok;
}

bool FullscreenAppRunning() {
  QUERY_USER_NOTIFICATION_STATE st;
  if (FAILED(SHQueryUserNotificationState(&st))) return false;
  return st == QUNS_RUNNING_D3D_FULL_SCREEN || st == QUNS_BUSY;
}

std::string SelfExePath() { return NStr(ExePathW()); }
std::vector<std::string> RestartCommand(const std::string& exe) { return {"cmd.exe", "/c", "ping -n 3 127.0.0.1 >nul & start \"\" \"" + exe + "\""}; }

bool StartDetached(const std::vector<std::string>& argv) {
  if (argv.empty()) return false;
  std::wstring cmd;
  for (size_t i = 0; i < argv.size(); ++i) { if (i) cmd += L" "; cmd += QuoteArg(Wide(argv[i])); }
  STARTUPINFOW si{}; si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(L'\0');
  if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi)) return false;
  CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
  return true;
}

void RemoveAppShortcut(const std::string& name, const std::string&) {
  const std::wstring dir = DesktopDir();
  if (!dir.empty()) DeleteFileW((dir + L"\\" + SafeFile(name) + L".lnk").c_str());
}

}  // namespace sps::platform