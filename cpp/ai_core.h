// Local AI helpers that need no CEF (unit-tested): model roles, the AI file sandbox, dangerous-content scan, public-host check, llama-server arguments.
#pragma once
#include <string>
#include <vector>

namespace sps::ai {
struct ModelInfo { std::string file, label, desc; int ram_mb = 0; std::vector<std::string> roles; };
const std::vector<ModelInfo>& Catalog();                         // the six models of the Python browser
// Official https download address of a catalog model ("" when the file is not in the catalog).
std::string ModelUrl(const std::string& file);
std::vector<std::string> ModelRoles(const std::string& file);    // chat / agent / think
// Resolves a relative path inside `root`; refuses ../, absolute paths, symlinks.  Returns false and sets *err.
bool SandboxResolve(const std::string& root, const std::string& rel, std::string* out, std::string* err);
// Reason why the AI may not create this file / content, or "" when fine.  Programs, installers, shortcuts are never allowed.
std::string BadWriteReason(const std::string& path, const std::string& content);
bool IsPublicHttpUrl(const std::string& url);                    // http(s) to a public host only (no localhost, LAN, link-local, bare names)
// What the browser picks for this computer without asking the user: model, context size, threads.
struct AutoPlan { std::string model; int ctx = 2048; int threads = 1; int budget_mb = 0; bool low = false; };
struct HwProfile {
  std::string gpu_name;
  std::string gpu_vendor;   // "nvidia", "amd", "intel", "apple", "none"
  int vram_mb = 0;
  int ram_mb = 0;
  int avail_mb = 0;
  int cores = 1;
  int threads = 1;
  int gpu_layers = 0;       // -ngl value for llama-server (0 = CPU-only, 99 = full offload)
  int batch_size = 256;     // -b value
  int ctx = 2048;           // -c value
  std::string tier;         // "low_cpu", "mid_cpu", "gpu_2gb", "gpu_4gb", "gpu_8gb_plus"
  std::string backend;      // "cpu", "cuda", "vulkan", "metal"
  std::string reason;
};
int RecommendedThreads(int cores);
HwProfile TuneHardware(int total_mb, int avail_mb, int cores, const std::string& gpu_name, int vram_mb, const std::string& backend, bool pressure);
AutoPlan PlanAuto(int total_mb, int avail_mb, int cores, const std::string& mode, bool pressure);
std::vector<std::string> ServerArgs(const std::string& model, int port, const std::string& key, int ctx, int threads, int gpu_layers = 0, int batch_size = 256);
}  // namespace sps::ai
