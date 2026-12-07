#include "agent.h"

#include <random>

#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sps {
std::string RandomHex(size_t bytes) {
  std::random_device rd;
  static const char* h = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < bytes; ++i) { unsigned v = rd() & 0xff; s.push_back(h[v >> 4]); s.push_back(h[v & 15]); }
  return s;
}
int RandomPort() { std::random_device rd; return 49200 + static_cast<int>(rd() % 15000); }

static bool Exists(const std::string& p) {
#if defined(_WIN32)
  return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st; return stat(p.c_str(), &st) == 0;
#endif
}

bool Agent::Start(const std::string& exe_dir, const std::string& data_dir, int cdp_port, const std::string& ai_url, const std::string& ai_model,
                  std::string* error) {
  if (running_) return true;
  port_ = RandomPort();
  token_ = RandomHex(24);
#if defined(_WIN32)
  const std::string frozen = exe_dir + "/agent/sps_agent.exe";
  std::string cmdline;
  if (Exists(frozen)) cmdline = "\"" + frozen + "\"";
  else if (Exists(exe_dir + "/python/sps_agent/__main__.py")) cmdline = "python -m sps_agent";
  else { if (error) *error = "helper not installed (agent/sps_agent.exe missing)"; return false; }
  SetEnvironmentVariableA("SPS_AGENT_PORT", std::to_string(port_).c_str());
  SetEnvironmentVariableA("SPS_AGENT_TOKEN", token_.c_str());
  SetEnvironmentVariableA("SPS_CDP_PORT", std::to_string(cdp_port).c_str());
  SetEnvironmentVariableA("SPS_DATA_DIR", data_dir.c_str());
  SetEnvironmentVariableA("SPS_AI_URL", ai_url.c_str());
  SetEnvironmentVariableA("SPS_AI_MODEL", ai_model.c_str());
  STARTUPINFOA si = {}; si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  std::string wd = Exists(frozen) ? exe_dir : exe_dir + "/python";
  if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, wd.c_str(), &si, &pi)) {
    if (error) *error = "could not start helper (error " + std::to_string(GetLastError()) + ")";
    return false;
  }
  CloseHandle(pi.hThread);
  handle_ = pi.hProcess;
  pid_ = static_cast<long>(pi.dwProcessId);
#else
  const std::string pydir = exe_dir + "/python";
  if (!Exists(pydir + "/sps_agent/__main__.py")) { if (error) *error = "helper not installed (python/sps_agent missing)"; return false; }
  pid_t pid = fork();
  if (pid < 0) { if (error) *error = "fork failed"; return false; }
  if (pid == 0) {
    setenv("SPS_AGENT_PORT", std::to_string(port_).c_str(), 1);
    setenv("SPS_AGENT_TOKEN", token_.c_str(), 1);
    setenv("SPS_CDP_PORT", std::to_string(cdp_port).c_str(), 1);
    setenv("SPS_DATA_DIR", data_dir.c_str(), 1);
    setenv("SPS_AI_URL", ai_url.c_str(), 1);
    setenv("SPS_AI_MODEL", ai_model.c_str(), 1);
    setenv("PYTHONPATH", pydir.c_str(), 1);
    execlp("python3", "python3", "-m", "sps_agent", static_cast<char*>(nullptr));
    _exit(127);
  }
  pid_ = pid;
#endif
  running_ = true;
  return true;
}

void Agent::Stop() {
  if (!running_) return;
#if defined(_WIN32)
  if (handle_) { TerminateProcess(static_cast<HANDLE>(handle_), 0); CloseHandle(static_cast<HANDLE>(handle_)); handle_ = nullptr; }
#else
  if (pid_ > 0) { kill(static_cast<pid_t>(pid_), SIGTERM); int st; waitpid(static_cast<pid_t>(pid_), &st, 0); }
#endif
  running_ = false;
}
}  // namespace sps
