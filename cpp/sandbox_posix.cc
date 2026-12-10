// Linux: bubblewrap + seccomp.  macOS: Seatbelt.  Called once in the browser process, before CEF starts.
#include <fcntl.h>
#if defined(__linux__)
#include <sched.h>
#endif
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "safety.h"
#include "sandbox.h"

#if defined(__APPLE__)
extern "C" int sandbox_init(const char* profile, uint64_t flags, char** errorbuf);
extern "C" void sandbox_free_error(char* errorbuf);
#endif

namespace sps::sandbox {
namespace fs = std::filesystem;
namespace {
std::string FindInPath(const char* name) {
  const char* p = std::getenv("PATH");
  std::string path = p ? p : "/usr/local/bin:/usr/bin:/bin";
  size_t a = 0;
  while (a <= path.size()) {
    size_t e = path.find(':', a);
    if (e == std::string::npos) e = path.size();
    const std::string c = path.substr(a, e - a) + "/" + name;
    if (!c.empty() && access(c.c_str(), X_OK) == 0) return c;
    a = e + 1;
  }
  return "";
}
std::string EnvOr(const char* k, const char* d = "") { const char* v = std::getenv(k); return v ? v : d; }
std::string HexToBytes(const std::string& hex) {
  std::string out;
  for (size_t i = 0; i + 1 < hex.size(); i += 2) out.push_back(static_cast<char>(std::strtol(hex.substr(i, 2).c_str(), nullptr, 16)));
  return out;
}
bool BwrapWorks(const std::string& bwrap) {
  // user namespaces can be switched off (Ubuntu 24.04 AppArmor, hardened kernels): try a no-op first
  const pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    int dn = open("/dev/null", O_RDWR);
    if (dn >= 0) { dup2(dn, 1); dup2(dn, 2); }
    execl(bwrap.c_str(), "bwrap", "--ro-bind", "/", "/", "--unshare-pid", "--", "/bin/true", static_cast<char*>(nullptr));
    _exit(127);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
}  // namespace

#if defined(__linux__)
bool ChromiumSandboxUsable(const std::string& exe_dir) {
  struct stat st;
  // Chromium starts the setuid helper through a command line that is split at spaces, so a folder name with a space cannot use it.
  if (exe_dir.find(' ') == std::string::npos && stat((exe_dir + "/chrome-sandbox").c_str(), &st) == 0 && st.st_uid == 0 && (st.st_mode & S_ISUID)) return true;
  const pid_t pid = fork();
  if (pid < 0) return true;                       // cannot test: do not weaken anything
  if (pid == 0) _exit(unshare(CLONE_NEWUSER) == 0 ? 0 : 1);
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif

EnterResult Enter(const Options& o, int argc, char** argv) {
  EnterResult r;
#if defined(__APPLE__)
  if (o.scrub_env) { ScrubEnvironment(); r.layers.push_back("env-scrub"); }
  if (o.level != "standard") {
    const std::string prof = SandboxMacProfile(o.home, o.data_dir, o.downloads_dir);
    char* err = nullptr;
    if (sandbox_init(prof.c_str(), 0, &err) == 0) r.layers.push_back("seatbelt");
    else { r.notes.push_back(std::string("Seatbelt refused the profile: ") + (err ? err : "unknown")); if (err) sandbox_free_error(err); }
  }
  (void)argc; (void)argv;
  return r;
#else
  if (EnvOr("SPS_SANDBOX") == "1") {  // we are the re-launched copy inside bubblewrap
    r.inside_container = true;
    r.layers = {"bubblewrap", "private-home", "private-tmp", "read-only-system", "own-pid-namespace"};
    if (o.level != "standard") r.layers.push_back("seccomp");
    return r;
  }
  if (o.scrub_env) {
    const auto gone = ScrubEnvironment();
    r.layers.push_back("env-scrub");
    if (!gone.empty()) r.notes.push_back(std::to_string(gone.size()) + " secret environment variable(s) removed from the browser.");
  }
  if (!o.bwrap) { r.notes.push_back("Container sandbox is off (Settings > Sandbox)."); return r; }
  if (EnvOr("SPS_NO_BWRAP") == "1") { r.notes.push_back("Container sandbox skipped (SPS_NO_BWRAP=1)."); return r; }
  const std::string bwrap = FindInPath("bwrap");
  if (bwrap.empty()) { r.notes.push_back("bubblewrap (bwrap) is not installed, so the Linux container sandbox is off. Install it: sudo apt install bubblewrap"); return r; }
  if (!BwrapWorks(bwrap)) { r.notes.push_back("bubblewrap cannot create namespaces here (user namespaces disabled?), so the container sandbox is off."); return r; }

  char self[4096] = {};
  const ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
  if (n <= 0) { r.notes.push_back("Could not find the browser executable."); return r; }
  std::error_code ec;
  const std::string sh = o.data_dir + "/sandbox_home", st = o.data_dir + "/sandbox_tmp";
  fs::create_directories(sh, ec);
  fs::create_directories(st, ec);
  const int level = o.level == "paranoid" ? 2 : (o.level == "standard" ? 0 : 1);
  int seccomp_fd = -1;
  if (level > 0) {
    struct utsname u;
    uname(&u);
    const std::string arch = std::strcmp(u.machine, "aarch64") == 0 ? "aarch64" : "x86_64";
    const std::string prog = HexToBytes(SandboxSeccompHex(level, arch));
    int fds[2];
    if (!prog.empty() && prog.size() < 60000 && pipe(fds) == 0) {
      if (write(fds[1], prog.data(), prog.size()) == static_cast<ssize_t>(prog.size())) { close(fds[1]); seccomp_fd = fds[0]; fcntl(seccomp_fd, F_SETFD, 0); }
      else { close(fds[0]); close(fds[1]); }
    }
    if (seccomp_fd < 0) r.notes.push_back("seccomp filter could not be prepared.");
  }
  std::string spec = "exe=" + std::string(self) + "\napp_dir=" + o.exe_dir + "\ndata_dir=" + o.data_dir + "\ndownloads_dir=" + o.downloads_dir + "\nhome=" + o.home +
                     "\nsandbox_home=" + sh + "\nsandbox_tmp=" + st + "\nuid=" + std::to_string(getuid()) + "\ndisplay=" + EnvOr("DISPLAY") + "\nwayland=" + EnvOr("WAYLAND_DISPLAY") +
                     "\nxauthority=" + EnvOr("XAUTHORITY") + "\nxdg_runtime=" + EnvOr("XDG_RUNTIME_DIR") + "\nlang=" + EnvOr("LANG") + "\nseccomp_fd=" + std::to_string(seccomp_fd) + "\n";
  for (int i = 1; i < argc; ++i) {
    if (std::strchr(argv[i], '\n')) continue;  // the spec is line based
    spec += std::string("arg=") + argv[i] + "\n";
  }
  if (o.net_isolation) spec += "arg=--sps-net-isolated\n";
  std::vector<std::string> args = ParseJsonStrings(SandboxBwrapJson(spec));
  if (o.net_isolation) args.insert(args.begin() + 1, "--unshare-net");  // no network at all (proxy-only mode needs a bridge and is not offered)
  if (args.size() < 4) { r.notes.push_back("Could not build the bubblewrap command."); return r; }
  std::vector<char*> cargs;
  for (auto& a : args) cargs.push_back(const_cast<char*>(a.c_str()));
  cargs.push_back(nullptr);
  execv(bwrap.c_str(), cargs.data());  // does not return on success
  r.notes.push_back(std::string("Starting bubblewrap failed: ") + std::strerror(errno));
  return r;
#endif
}

}  // namespace sps::sandbox
