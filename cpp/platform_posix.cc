#include "platform.h"

#include <limits.h>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <sys/stat.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sstream>
#include <set>

#include "pages.h"
#if defined(__APPLE__)
#include <CoreServices/CoreServices.h>
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace sps::platform {
std::string ExeDir() {
#if defined(__APPLE__)
  // The program lives in SPS Browser.app/Contents/MacOS; ui/, assets/, python/ and vpn/ are in SPS Browser.app/Contents/Resources.
  char res[PATH_MAX] = {};
  CFBundleRef b = CFBundleGetMainBundle();
  CFURLRef u = b ? CFBundleCopyResourcesDirectoryURL(b) : nullptr;
  if (u) {
    const bool ok = CFURLGetFileSystemRepresentation(u, true, reinterpret_cast<UInt8*>(res), sizeof res);
    CFRelease(u);
    if (ok && res[0] == '/') return std::string(res);
  }
  return ".";
#else
  char buf[PATH_MAX] = {};
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  std::string p = n > 0 ? std::string(buf, static_cast<size_t>(n)) : ".";
  return p.substr(0, p.find_last_of('/'));
#endif
}
std::string FileUrl(const std::string& path) {
  std::string o = "file://";
  if (path.empty() || path[0] != '/') o += "/";
  for (char c : path) {
    if (c == '/' || c == ':') o.push_back(c);
    else o += PctEncode(std::string(1, c));
  }
  return o;
}
void StyleWindow(void*) {}
void SetWindowIconFile(void*, const std::string&) {}
std::string DownloadsDir() { const char* h = getenv("HOME"); return std::string(h ? h : ".") + "/Downloads"; }
#if defined(__APPLE__)
static void Spawn(const std::string& a) { if (fork() == 0) { execlp("open", "open", a.c_str(), static_cast<char*>(nullptr)); _exit(127); } }   // macOS has no xdg-open
#else
static void Spawn(const std::string& a) { if (fork() == 0) { execlp("xdg-open", "xdg-open", a.c_str(), static_cast<char*>(nullptr)); _exit(127); } }
#endif
void OpenPath(const std::string& p) { Spawn(p); }
void ShowInFolder(const std::string& p) { Spawn(p.substr(0, p.find_last_of('/'))); }
int RunProcess(const std::vector<std::string>& argv, bool elevated, std::string* output, int timeout_ms);
// ClamAV (clamscan) when it is installed: 0 clean, 1 infected, 2 could not scan, -1 no scanner.  macOS checks downloads itself (XProtect).
int ScanFile(const std::string& path) {
#if defined(__APPLE__)
  (void)path; return -1;
#else
  std::string out;
  const int rc = RunProcess({"clamscan", "--no-summary", "--max-filesize=200M", path}, false, &out, 180000);
  if (rc == -1 || out.find("not found") != std::string::npos) return -1;
  return rc == 0 ? 0 : rc == 1 ? 1 : 2;
#endif
}
bool FileExists(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0; }
void RestrictToOwner(const std::string& path) { chmod(path.c_str(), 0600); }
bool OsProtect(const std::string&, std::string*) { return false; }    // no OS key store without libsecret/Keychain: the key file is owner-only instead
bool OsUnprotect(const std::string&, std::string*) { return false; }
int RunProcess(const std::vector<std::string>& argv, bool, std::string* output, int timeout_ms) {
  if (argv.empty()) return -1;
  int fds[2];
  if (pipe(fds) != 0) return -1;
  const pid_t pid = fork();
  if (pid < 0) { close(fds[0]); close(fds[1]); return -1; }
  if (pid == 0) {
    dup2(fds[1], 1); dup2(fds[1], 2); close(fds[0]); close(fds[1]);
    const int dn = open("/dev/null", O_RDONLY); if (dn >= 0) dup2(dn, 0);
    std::vector<char*> a;
    for (const auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(fds[1]);
  std::string out;
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  char buf[4096];
  for (;;) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
    if (left <= 0) { kill(pid, SIGKILL); break; }
    struct pollfd pf = {fds[0], POLLIN, 0};
    const int r = poll(&pf, 1, static_cast<int>(left));
    if (r <= 0) continue;
    const ssize_t n = read(fds[0], buf, sizeof buf);
    if (n <= 0) break;
    if (out.size() < 65536) out.append(buf, static_cast<size_t>(n));
  }
  close(fds[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (output) *output = out;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

bool OpenInOtherBrowser(const std::string& url) {
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return false;
  static const char* names[] = {"google-chrome", "google-chrome-stable", "microsoft-edge", "microsoft-edge-stable", "brave-browser", "chromium", "chromium-browser", "firefox"};
  static const char* dirs[] = {"/usr/bin", "/usr/local/bin", "/snap/bin", "/bin"};
  for (const char* n : names) for (const char* d : dirs) {
    const std::string full = std::string(d) + "/" + n;
    struct stat st;
    if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || (st.st_mode & 0111) == 0 || (st.st_mode & 0022) != 0) continue;
    const pid_t pid = fork();
    if (pid == 0) {
      setsid();
      int nul = open("/dev/null", O_RDWR);
      if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
      execl(full.c_str(), n, url.c_str(), static_cast<char*>(nullptr));
      _exit(127);
    }
    return pid > 0;
  }
  return false;
}

namespace {
long long MeminfoKb(const char* key) {   // Linux: a line of /proc/meminfo
  std::ifstream f("/proc/meminfo");
  std::string line;
  const std::string k = std::string(key) + ":";
  while (std::getline(f, line)) if (line.compare(0, k.size(), k) == 0) return atoll(line.c_str() + k.size());
  return 0;
}
}  // namespace
bool ReadFileText(const std::string& path, size_t max_bytes, std::string* out) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return false;
  out->clear();
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) { out->append(buf, n); if (out->size() > max_bytes) { fclose(f); return false; } }
  fclose(f);
  return true;
}
bool SetClipboardText(const std::string& utf8) {
  // best effort: macOS pbcopy, Wayland wl-copy, X11 xclip / xsel (a program path is never taken from the text itself)
  static const char* kTools[][4] = {{"pbcopy", nullptr, nullptr, nullptr}, {"wl-copy", nullptr, nullptr, nullptr}, {"xclip", "-selection", "clipboard", nullptr}, {"xsel", "--clipboard", "--input", nullptr}};
  for (const auto& t : kTools) {
    int fd[2];
    if (pipe(fd) != 0) return false;
    const pid_t pid = fork();
    if (pid == 0) {
      dup2(fd[0], 0); close(fd[0]); close(fd[1]);
      const int nul = open("/dev/null", O_WRONLY); if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
      const char* argv[5] = {t[0], t[1], t[2], t[3], nullptr};
      execvp(t[0], const_cast<char* const*>(argv));
      _exit(127);
    }
    close(fd[0]);
    if (pid < 0) { close(fd[1]); continue; }
    const ssize_t w = write(fd[1], utf8.data(), utf8.size());
    close(fd[1]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (w >= 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) return true;
  }
  return false;
}
int TotalRamMb() {
#if defined(__APPLE__)
  unsigned long long b = 0; size_t n = sizeof b;
  return sysctlbyname("hw.memsize", &b, &n, nullptr, 0) == 0 ? static_cast<int>(b / (1024ull * 1024ull)) : 0;
#else
  return static_cast<int>(MeminfoKb("MemTotal") / 1024);
#endif
}
int AvailRamMb() {
#if defined(__APPLE__)
  unsigned int fr = 0, sp = 0, pg = 0; size_t n = sizeof fr;
  if (sysctlbyname("vm.page_free_count", &fr, &n, nullptr, 0) != 0) return 0;
  n = sizeof sp; sysctlbyname("vm.page_speculative_count", &sp, &n, nullptr, 0);
  n = sizeof pg; if (sysctlbyname("hw.pagesize", &pg, &n, nullptr, 0) != 0 || pg == 0) pg = 4096;
  return static_cast<int>((static_cast<unsigned long long>(fr) + sp) * pg / (1024ull * 1024ull));
#else
  return static_cast<int>(MeminfoKb("MemAvailable") / 1024);
#endif
}
int CpuCount() { const long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? static_cast<int>(n) : 1; }

int ProcessMemoryMb() {
  // Walk /proc once: parent of every process, then add the resident memory of this process and everything below it.
  std::map<int, int> parent;
  std::map<int, long long> rss_pages;
  if (DIR* d = opendir("/proc")) {
    while (dirent* e = readdir(d)) {
      const int pid = atoi(e->d_name);
      if (pid <= 0) continue;
      std::ifstream f(std::string("/proc/") + e->d_name + "/stat");
      std::string line;
      std::getline(f, line);
      const size_t close_paren = line.rfind(')');
      if (close_paren == std::string::npos) continue;
      long long ppid = 0, rss = 0;
      char state = 0;
      long long skip;
      std::istringstream ss(line.substr(close_paren + 2));
      ss >> state >> ppid;
      for (int i = 0; i < 19; ++i) ss >> skip;   // fields 5..23
      ss >> rss;
      parent[pid] = static_cast<int>(ppid);
      rss_pages[pid] = rss;
    }
    closedir(d);
  }
  std::set<int> tree = {static_cast<int>(getpid())};
  for (bool grew = true; grew;) {
    grew = false;
    for (auto& kv : parent) if (!tree.count(kv.first) && tree.count(kv.second)) { tree.insert(kv.first); grew = true; }
  }
  long long pages = 0;
  for (int pid : tree) pages += rss_pages[pid];
  return static_cast<int>(pages * (sysconf(_SC_PAGESIZE) / 1024) / 1024);
}

static pid_t g_wake_pid = 0;
void SetWakeLock(bool on) {
  if (on && g_wake_pid == 0) {
    const pid_t pid = fork();
    if (pid == 0) {   // child: hold a systemd "no idle, no sleep" lock for as long as this process lives
      setsid();
      int nul = open("/dev/null", O_RDWR);
      if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
      execlp("systemd-inhibit", "systemd-inhibit", "--what=idle:sleep", "--who=SPS Browser", "--why=Wake lock is on", "sleep", "2147483647", static_cast<char*>(nullptr));
      _exit(127);
    }
    g_wake_pid = pid > 0 ? pid : 0;
  } else if (!on && g_wake_pid != 0) {
    kill(g_wake_pid, SIGTERM);
    int st = 0;
    waitpid(g_wake_pid, &st, 0);
    g_wake_pid = 0;
  }
}

// ------------------------------------------------------------------ browser registration and default browser (Linux: .desktop + xdg, macOS: LaunchServices)
#if defined(__APPLE__)
namespace {
const CFStringRef kBundleId = CFSTR("com.spscompany.spsbrowser.desktop");
std::string CfToString(CFStringRef s) {
  if (!s) return "";
  char buf[512] = {};
  return CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8) ? std::string(buf) : std::string();
}
}  // namespace

DefaultBrowserInfo QueryDefaultBrowser() {
  DefaultBrowserInfo i;
  i.supported = true;
  i.os = "macos";
  i.registered = true;   // the document and URL types are in the Info.plist of the app bundle
  i.how = "macOS asks you to confirm the change in a system window.";
  CFStringRef h = LSCopyDefaultHandlerForURLScheme(CFSTR("https"));
  const std::string id = CfToString(h);
  if (h) CFRelease(h);
  std::string low = id;
  for (char& ch : low) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  i.is_default = low == "com.spscompany.spsbrowser.desktop";
  i.current = id == "com.apple.safari" ? "Safari" : id == "com.google.chrome" ? "Google Chrome" : id == "org.mozilla.firefox" ? "Firefox" : id == "com.microsoft.edgemac" ? "Microsoft Edge" : id == "com.brave.browser" ? "Brave" : i.is_default ? "SPS Browser" : id;
  return i;
}
bool RegisterAsBrowser(std::string* message) {
  if (message) *message = "On macOS the web link and file types come with the app (Info.plist); nothing else to register.";
  return true;
}
bool UnregisterAsBrowser(std::string* message) {
  if (message) *message = "On macOS, drag the app to the Trash to remove it; the system forgets its types by itself.";
  return true;
}
bool SetAsDefaultBrowser(std::string* message, bool* needs_user_step) {
  if (needs_user_step) *needs_user_step = true;
  OSStatus a = LSSetDefaultHandlerForURLScheme(CFSTR("http"), kBundleId);
  OSStatus b = LSSetDefaultHandlerForURLScheme(CFSTR("https"), kBundleId);
  OSStatus c = LSSetDefaultRoleHandlerForContentType(CFSTR("public.html"), kLSRolesViewer, kBundleId);
  LSSetDefaultRoleHandlerForContentType(CFSTR("public.xhtml"), kLSRolesViewer, kBundleId);
  if (a != noErr || b != noErr || c != noErr) {
    if (message) *message = "macOS did not accept the change. Open System Settings > Desktop & Dock > Default web browser and choose SPS Browser.";
    return false;
  }
  if (message) *message = "Confirm the question that macOS shows to finish.";
  return true;
}
#else
namespace {
std::string HomeDir() { struct passwd* pw = getpwuid(getuid()); if (pw && pw->pw_dir && *pw->pw_dir) return pw->pw_dir; return "/tmp"; }
std::string SelfExe() {
  char buf[PATH_MAX] = {};
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  return n > 0 ? std::string(buf, static_cast<size_t>(n)) : std::string();
}
std::string DesktopPath() { return HomeDir() + "/.local/share/applications/sps-browser.desktop"; }
void MakeDirs(const std::string& path) {
  for (size_t i = 1; i < path.size(); ++i) if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
  mkdir(path.c_str(), 0755);
}
std::string DesktopQuote(const std::string& s) {   // quoting rules of the Desktop Entry spec for the Exec key
  std::string o = "\"";
  for (char c : s) { if (c == '"' || c == '`' || c == '$' || c == '\\') o.push_back('\\'); if (c == '\\') o.push_back('\\'); o.push_back(c); }
  return o + "\"";
}
std::string Trimmed(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  return s;
}
const char* kMimes[] = {"text/html", "application/xhtml+xml", "application/pdf", "image/svg+xml", "image/webp", "multipart/related",
                        "x-scheme-handler/http", "x-scheme-handler/https", "x-scheme-handler/ftp"};
}  // namespace

DefaultBrowserInfo QueryDefaultBrowser() {
  DefaultBrowserInfo i;
  i.os = "linux";
  i.how = "SPS Browser writes its menu entry and runs xdg-settings, the standard tool of Linux desktops.";
  i.registered = platform::FileExists(DesktopPath());
  std::string out;
  const int rc = RunProcess({"xdg-settings", "get", "default-web-browser"}, false, &out, 8000);
  i.supported = rc >= 0;
  const std::string cur = Trimmed(out);
  i.is_default = rc == 0 && cur == "sps-browser.desktop";
  if (rc == 0 && !cur.empty()) {
    std::string n = cur;
    if (n.size() > 8 && n.compare(n.size() - 8, 8, ".desktop") == 0) n.resize(n.size() - 8);
    i.current = n == "sps-browser" ? "SPS Browser" : n;
  }
  return i;
}

bool RegisterAsBrowser(std::string* message) {
  const std::string exe = SelfExe();
  if (exe.empty()) { if (message) *message = "The program path could not be read."; return false; }
  std::string icon = ExeDir() + "/assets/sps_browser_256.png";
  if (!FileExists(icon)) icon = "web-browser";
  std::string mime;
  for (const char* m : kMimes) mime += std::string(m) + ";";
  std::ostringstream d;
  d << "[Desktop Entry]\nVersion=1.0\nType=Application\nName=SPS Browser\nGenericName=Web Browser\nComment=Fast, private, secure web browser\n"
    << "Exec=" << DesktopQuote(exe) << " %U\nIcon=" << icon << "\nTerminal=false\nStartupNotify=true\nStartupWMClass=SPS Browser\n"
    << "Categories=Network;WebBrowser;\nMimeType=" << mime << "\nActions=new-window;\n\n"
    << "[Desktop Action new-window]\nName=New Window\nExec=" << DesktopQuote(exe) << "\n";
  MakeDirs(HomeDir() + "/.local/share/applications");
  std::ofstream f(DesktopPath(), std::ios::binary | std::ios::trunc);
  if (!f) { if (message) *message = "The menu entry could not be written to " + DesktopPath(); return false; }
  f << d.str();
  f.close();
  chmod(DesktopPath().c_str(), 0755);
  std::string ignore;
  RunProcess({"update-desktop-database", HomeDir() + "/.local/share/applications"}, false, &ignore, 8000);   // optional tool: a missing one is fine
  if (message) *message = "SPS Browser is registered (menu entry " + DesktopPath() + ").";
  return true;
}

bool UnregisterAsBrowser(std::string* message) {
  unlink(DesktopPath().c_str());
  std::string ignore;
  RunProcess({"update-desktop-database", HomeDir() + "/.local/share/applications"}, false, &ignore, 8000);
  if (message) *message = "The menu entry of SPS Browser was removed.";
  return true;
}

bool SetAsDefaultBrowser(std::string* message, bool* needs_user_step) {
  if (needs_user_step) *needs_user_step = false;
  std::string m;
  if (!RegisterAsBrowser(&m)) { if (message) *message = m; return false; }
  std::string out;
  const int rc = RunProcess({"xdg-settings", "set", "default-web-browser", "sps-browser.desktop"}, false, &out, 15000);
  for (const char* t : kMimes) { std::string o2; RunProcess({"xdg-mime", "default", "sps-browser.desktop", t}, false, &o2, 8000); }
  if (rc != 0) {
    if (message) *message = "xdg-settings could not set it" + (Trimmed(out).empty() ? std::string(".") : ": " + Trimmed(out)) + " Use the Default Applications page of your desktop settings.";
    return false;
  }
  if (message) *message = "SPS Browser is now the default browser.";
  return true;
}
#endif


// ------------------------------------------------------------------ app shortcuts
namespace {
std::string SafeFileName(const std::string& name) {
  std::string o;
  for (unsigned char c : name) o.push_back((c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') ? '_' : static_cast<char>(c));
  while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
  while (!o.empty() && o.front() == '.') o.erase(o.begin());
  if (o.size() > 60) o.resize(60);
  return (o.empty() || o == "." || o == "..") ? "App" : o;
}
std::string HomeDirApp() { struct passwd* pw = getpwuid(getuid()); if (pw && pw->pw_dir && *pw->pw_dir) return pw->pw_dir; return "/tmp"; }
std::string AppId(const std::string& url) {
  unsigned long h = 5381;
  for (unsigned char c : url) h = h * 33 + c;
  return std::to_string(h);
}
}  // namespace

bool CreateAppShortcut(const std::string& name, const std::string& url, std::string* error) {
  if (url.find('"') != std::string::npos || url.find('\n') != std::string::npos || name.find('"') != std::string::npos || name.find('\n') != std::string::npos) {
    if (error) *error = "The name or address contains a character that cannot be used.";
    return false;
  }
#if defined(__APPLE__)
  char path[PATH_MAX] = {};
  CFBundleRef b = CFBundleGetMainBundle();
  CFURLRef u = b ? CFBundleCopyExecutableURL(b) : nullptr;
  if (!u || !CFURLGetFileSystemRepresentation(u, true, reinterpret_cast<UInt8*>(path), sizeof path)) { if (u) CFRelease(u); if (error) *error = "The program path could not be read."; return false; }
  CFRelease(u);
  const std::string file = HomeDirApp() + "/Desktop/" + SafeFileName(name) + ".command";
  std::ofstream f(file, std::ios::trunc);
  if (!f) { if (error) *error = "The Desktop shortcut could not be written."; return false; }
  f << "#!/bin/bash\nexec \"" << path << "\" --app-url=\"" << url << "\" --app-name=\"" << name << "\"\n";
  f.close();
  chmod(file.c_str(), 0755);
  return true;
#else
  char exe[PATH_MAX] = {};
  const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
  if (n <= 0) { if (error) *error = "The program path could not be read."; return false; }
  std::string u2;
  for (char c : url) { if (c == '%') u2 += "%%"; else u2.push_back(c); }
  std::string icon = ExeDir() + "/assets/sps_browser_256.png";
  if (!FileExists(icon)) icon = "web-browser";
  std::ostringstream d;
  d << "[Desktop Entry]\nVersion=1.0\nType=Application\nName=" << name << "\nComment=" << url << "\nExec=\"" << std::string(exe, static_cast<size_t>(n))
    << "\" --app-url=\"" << u2 << "\" --app-name=\"" << name << "\"\nIcon=" << icon << "\nTerminal=false\nCategories=Network;WebBrowser;\nStartupWMClass=" << name << "\n";
  const std::string apps = HomeDirApp() + "/.local/share/applications";
  for (size_t i = 1; i < apps.size(); ++i) if (apps[i] == '/') mkdir(apps.substr(0, i).c_str(), 0755);
  mkdir(apps.c_str(), 0755);
  bool ok = false;
  std::vector<std::string> targets = {apps + "/sps-app-" + AppId(url) + ".desktop"};
  struct stat st;
  const std::string desk = HomeDirApp() + "/Desktop";
  if (stat(desk.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) targets.push_back(desk + "/" + SafeFileName(name) + ".desktop");
  for (const std::string& t : targets) {
    std::ofstream f(t, std::ios::trunc);
    if (!f) continue;
    f << d.str();
    f.close();
    chmod(t.c_str(), 0755);
    ok = true;
  }
  if (!ok && error) *error = "The shortcut could not be written.";
  return ok;
#endif
}

std::string SelfExePath() {
#if defined(__APPLE__)
  char path[PATH_MAX] = {};
  CFBundleRef b = CFBundleGetMainBundle();
  CFURLRef u = b ? CFBundleCopyExecutableURL(b) : nullptr;
  if (!u) return "";
  const bool ok = CFURLGetFileSystemRepresentation(u, true, reinterpret_cast<UInt8*>(path), sizeof path);
  CFRelease(u);
  return ok ? std::string(path) : std::string();
#else
  char buf[PATH_MAX] = {};
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  return n > 0 ? std::string(buf, static_cast<size_t>(n)) : std::string();
#endif
}
std::vector<std::string> RestartCommand(const std::string& exe) { return {"/bin/sh", "-c", "sleep 2; exec \"$0\"", exe}; }

bool FullscreenAppRunning() { return false; }

bool StartDetached(const std::vector<std::string>& argv) {
  if (argv.empty()) return false;
  const pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    setsid();
    std::vector<char*> a;
    for (const std::string& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  return true;
}

void RemoveAppShortcut(const std::string& name, const std::string& url) {
#if defined(__APPLE__)
  unlink((HomeDirApp() + "/Desktop/" + SafeFileName(name) + ".command").c_str());
  (void)url;
#else
  unlink((HomeDirApp() + "/.local/share/applications/sps-app-" + AppId(url) + ".desktop").c_str());
  unlink((HomeDirApp() + "/Desktop/" + SafeFileName(name) + ".desktop").c_str());
#endif
}

}  // namespace sps::platform
