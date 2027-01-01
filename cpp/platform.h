// Small OS-specific helpers.
#pragma once
#include <string>
#include <vector>

namespace sps::platform {
void InstallCrashTrace(const std::string& data_dir);   // Linux/macOS: signal handler that writes <data>/crash_trace.txt (Windows does this in main_win.cc)
std::string ExeDir();                 // directory of the running executable, '/' separators
std::string FileUrl(const std::string& path);  // "C:/Program Files/x" -> "file:///C:/Program%20Files/x"
void SetWindowIconFile(void* native_window, const std::string& ico_path); // gives a window (DevTools, extension pop-ups) the SPS icon instead of the engine's default
void StyleWindow(void* native_window); // Windows 11: rounded corners, caption colour = toolbar colour, dark title bar when the OS is dark
std::string DownloadsDir();            // the user's Downloads folder ('/' separators)
void OpenPath(const std::string& path);      // open a file with its default program
void ShowInFolder(const std::string& path);  // open the folder containing the file
int ScanFile(const std::string& path);        // antivirus scan: 0 clean, 1 threat found, -1 no scanner on this OS, 2 scanner failed
// Runs a program without a shell (argv[0] is the program).  elevated = ask the OS for administrator rights (UAC on Windows; on Linux the argv already
// starts with pkexec).  Output (stdout+stderr) is captured unless elevated on Windows.  Returns the exit code, -1 when it could not start.
int RunProcess(const std::vector<std::string>& argv, bool elevated, std::string* output, int timeout_ms = 60000);
bool FileExists(const std::string& path);
void RestrictToOwner(const std::string& path);   // chmod 600 / owner-only ACL for secrets (VPN keys)
// Operating-system key protection for the vault key: Windows DPAPI (only this Windows user on this PC can open the result).
// Other systems have no such call without extra libraries: both return false and the caller keeps an owner-only key file instead.
bool OsProtect(const std::string& plain, std::string* wrapped);
bool OsUnprotect(const std::string& wrapped, std::string* plain);
bool OpenInOtherBrowser(const std::string& url);   // Chrome, Edge, Brave, Chromium or Firefox if one is installed (false if none)
bool ReadFileText(const std::string& utf8_path, size_t max_bytes, std::string* out);   // whole file (false when missing or bigger than max_bytes)
bool SetClipboardText(const std::string& utf8);   // puts text on the system clipboard (false when the OS gives no way)
int TotalRamMb();                               // RAM of this computer in MB (0 when unknown)
int AvailRamMb();                               // RAM that is free for programs right now, in MB (0 when unknown)
int CpuCount();                                 // logical processors (at least 1)
int ProcessMemoryMb();                          // memory of the browser and all its helper processes, in MB (0 when unknown)
void SetWakeLock(bool on);                      // keep the computer from sleeping while on (call from one thread only)

// ---- system integration: registered browser, default browser, "Open with" (see installer/ for the installer side)
struct DefaultBrowserInfo {
  bool supported = false;       // this OS lets a program ask for the default-browser role
  bool is_default = false;      // SPS Browser is the default for web links right now
  bool registered = false;      // SPS Browser is known to the OS as a browser (Windows: Default apps list; Linux: .desktop file; macOS: always, from Info.plist)
  std::string os;               // "windows" | "linux" | "macos"
  std::string current;          // name of the program that is the default now (empty when unknown)
  std::string how;              // one sentence: what Set as default will do on this OS
};
DefaultBrowserInfo QueryDefaultBrowser();
// Writes the registrations of the browser for the current user (no administrator rights): web links http/https/ftp and the file
// types html, htm, xhtml, pdf, svg, webp, mhtml, plus the "Open with SPS Browser" entry.  Returns false and fills *message on failure.
bool RegisterAsBrowser(std::string* message);
bool UnregisterAsBrowser(std::string* message);   // removes exactly what RegisterAsBrowser wrote
// Registers (if needed) and then asks the OS to make SPS Browser the default.  Windows 10/11 only lets the user confirm this in
// Settings, so the Default apps page is opened for SPS Browser and *needs_user_step is set.
bool SetAsDefaultBrowser(std::string* message, bool* needs_user_step);

// "Install this site as an app": a shortcut (Windows .lnk on the Desktop, Linux .desktop file, macOS .command) that starts SPS Browser with
// --app-url=<url> --app-name=<name>, which opens the site in its own window without address bar or tabs.
bool CreateAppShortcut(const std::string& name, const std::string& url, std::string* error);
void RemoveAppShortcut(const std::string& name, const std::string& url);
// Widevine CDM of an installed Chrome / Edge / Brave (path of the library, version in *version); "" when none is installed.
std::string FindWidevineCdm(std::string* version);
// Root directory containing manifest.json + _platform_specific/<plat>/<lib> for CefRegisterWidevineCdm; "" when none is found.
std::string FindWidevineCdmDir(std::string* version = nullptr);
// Starts a program and does not wait for it (the silent installer of an update).  false when it could not be started.
bool StartDetached(const std::vector<std::string>& argv);
std::string SelfExePath();                                           // full path of the running program
std::vector<std::string> RestartCommand(const std::string& exe);     // command line that starts it again after a short wait
// A full-screen game or app has the screen (Windows: Direct3D full screen or presentation mode); false elsewhere.
bool FullscreenAppRunning();
}  // namespace sps::platform
