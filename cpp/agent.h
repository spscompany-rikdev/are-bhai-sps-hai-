// Starts/stops the optional Python helper (automation + AI + Lab text tools). Off unless the user turns it on.
#pragma once
#include <string>

namespace sps {
class Agent {
 public:
  ~Agent() { Stop(); }
  // Returns false (and sets error) if the helper program was not found or could not start.
  bool Start(const std::string& exe_dir, const std::string& data_dir, int cdp_port, const std::string& ai_url, const std::string& ai_model,
             std::string* error);
  void Stop();
  bool running() const { return running_; }
  int port() const { return port_; }
  const std::string& token() const { return token_; }

 private:
  bool running_ = false;
  int port_ = 0;
  std::string token_;
  void* handle_ = nullptr;  // process handle (HANDLE on Windows)
  long pid_ = 0;
};
std::string RandomHex(size_t bytes);
int RandomPort();
}  // namespace sps
