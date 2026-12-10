// Linux / macOS: when the browser process crashes (segmentation fault, abort, ...) write the signal and the call stack to <data>/crash_trace.txt,
// so a silent crash can be diagnosed afterwards (same file name as on Windows). Only async-signal-safe calls are used inside the handler.
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#include <string>

#include "platform.h"

namespace sps::platform {
namespace {
char g_path[1024] = {};

void OnCrash(int sig) {
  const int fd = open(g_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
  if (fd >= 0) {
    const char* name = sig == SIGSEGV ? "SIGSEGV" : sig == SIGBUS ? "SIGBUS" : sig == SIGILL ? "SIGILL" : sig == SIGFPE ? "SIGFPE" : sig == SIGABRT ? "SIGABRT" : "signal";
    const char head[] = "crash: ";
    (void)!write(fd, head, sizeof(head) - 1);
    (void)!write(fd, name, strlen(name));
    (void)!write(fd, "\n", 1);
    void* frames[40];
    const int n = backtrace(frames, 40);
    backtrace_symbols_fd(frames, n, fd);
    close(fd);
  }
  signal(sig, SIG_DFL);   // then die the normal way (core dump / system crash report)
  raise(sig);
}
}  // namespace

void InstallCrashTrace(const std::string& data_dir) {
  const std::string p = data_dir + "/crash_trace.txt";
  if (p.size() >= sizeof(g_path)) return;
  memcpy(g_path, p.c_str(), p.size() + 1);
  void* warm[1];
  backtrace(warm, 1);   // loads the unwinder now, not inside the handler
  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = OnCrash;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESETHAND;
  for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(s, &sa, nullptr);
}
}  // namespace sps::platform
