#include "ai_core.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <regex>
#include <set>

#include "ext_core.h"

namespace sps::ai {
namespace fs = std::filesystem;
namespace {
std::string Lower(std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); }); return s; }
bool Has(const std::string& s, const char* k) { return s.find(k) != std::string::npos; }
}  // namespace

const std::vector<ModelInfo>& Catalog() {
  static const std::vector<ModelInfo> c = {
      {"tinyllama-1.1b-chat-v1.0.Q4_K_M.gguf", "TinyLlama 1.1B", "Fastest, about 600 MB RAM", 700, {"chat"}},
      {"qwen2-1_5b-instruct-q4_k_m.gguf", "Qwen2 1.5B", "Fast, about 900 MB RAM", 950, {"chat"}},
      {"gemma-2-2b-it-Q4_K_M.gguf", "Gemma 2 2B", "Balanced, Agent & Special, about 1.5 GB RAM", 1600, {"chat", "agent", "special"}},
      {"Phi-3-mini-4k-instruct-Q4_K_M.gguf", "Phi-3 Mini 3.8B", "Balanced CPU model, normal Chat only, about 2.3 GB RAM", 2400, {"chat"}},
      {"qwen2.5-coder-7b-instruct-q4_k_m.gguf", "Qwen2.5-Coder 7B", "Recommended default Agent for 16 GB RAM (best tool-calling reliability), about 5.2 GB RAM", 5200, {"agent", "special", "do_live"}},
      {"qwen2.5-coder-3b-instruct-q8_0.gguf", "Qwen2.5-Coder 3B", "Fast lightweight Agent fallback, about 3.6 GB RAM", 3900, {"agent", "special", "do_live"}},
      {"UI-TARS-1.5-7B.mmproj-Q8_0.gguf", "UI-TARS 1.5 7B Eyes (mmproj)", "Required vision projector add-on so UI-TARS 1.5 7B can see screenshots", 900, {"vision_addon"}},
      {"mmproj-UI-TARS-2B-SFT-f16.gguf", "UI-TARS 2B SFT Eyes (mmproj)", "Required vision projector add-on so UI-TARS 2B SFT can see screenshots", 900, {"vision_addon"}},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-Q4_K_M.gguf", "SmolVLM2 2.2B GUI Agent (Q4_K_M)", "Fastest & lightest GUI vision agent (~1.11 GB + ~872 MB eyes, under 2.5 GB RAM)", 2000, {"agent", "special", "do_live", "vision"}},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-Q8_0.gguf", "SmolVLM2 2.2B GUI Agent (Q8_0)", "Higher-precision GUI vision agent (~1.93 GB + ~872 MB eyes)", 2800, {"agent", "special", "do_live", "vision"}},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-mmproj-f16.gguf", "SmolVLM2 2.2B GUI Eyes (mmproj)", "Required vision projector add-on so SmolVLM2 2.2B can see screenshots (~872 MB)", 880, {"vision_addon"}},
      {"Qwen3.5-4B-Q4_K_M.gguf", "Qwen3.5 4B Vision (Q4_K_M)", "Best smooth 16 GB RAM vision agent (~2.74 GB + ~676 MB eyes, ~3.4 GB total)", 3500, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen3.5-4B-BF16.gguf", "Qwen3.5 4B Eyes (mmproj)", "Required vision projector add-on so Qwen3.5 4B can see screenshots (~676 MB)", 700, {"vision_addon"}},
      {"GLM-4.6V-Flash-Q4_K_M.gguf", "GLM-4.6V-Flash 9B Vision (Q4_K_M)", "High-RAM screenshot-to-tool agent (~6.17 GB + ~1.84 GB eyes, ~9.0 GB RAM total; 24+ GB RAM recommended)", 9000, {"agent", "special", "do_live", "vision"}},
      {"mmproj-GLM-4.6V-Flash-BF16.gguf", "GLM-4.6V-Flash Eyes (mmproj)", "Required vision projector add-on so GLM-4.6V-Flash can see screenshots (~1.84 GB)", 1900, {"vision_addon"}},
      {"gemma-4-E4B-it-Q4_K_M.gguf", "Gemma 4 E4B Multimodal (Q4_K_M)", "Laptop-friendly vision, text & audio model (~4.9 GB + ~990 MB eyes, ~6.6 GB RAM total)", 6600, {"agent", "special", "do_live", "vision"}},
      {"mmproj-gemma-4-E4B-it-F16.gguf", "Gemma 4 E4B Eyes (mmproj)", "Required vision projector add-on so Gemma 4 E4B can see screenshots (~990 MB)", 1020, {"vision_addon"}},
      {"Qwen3.5-9B-Q4_K_M.gguf", "Qwen3.5 9B Vision (Q4_K_M)", "Highest-accuracy 16 GB RAM vision agent (~5.68 GB + ~922 MB eyes, slower on CPU)", 6600, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen3.5-9B-BF16.gguf", "Qwen3.5 9B Eyes (mmproj)", "Required vision projector add-on so Qwen3.5 9B can see screenshots (~922 MB)", 950, {"vision_addon"}},
      {"Qwen3VL-4B-Instruct-Q4_K_M.gguf", "Qwen3-VL 4B Instruct (Q4_K_M)", "Dedicated 4B GUI vision agent (~2.5 GB + F16 eyes, balanced CPU speed)", 3300, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen3VL-4B-Instruct-F16.gguf", "Qwen3-VL 4B Eyes (mmproj)", "Required vision projector add-on so Qwen3-VL 4B can see screenshots", 860, {"vision_addon"}},
      {"Qwen3VL-2B-Instruct-Q4_K_M.gguf", "Qwen3-VL 2B Instruct (Q4_K_M)", "Fast 2B vision agent like OpenSky (~1.11 GB + ~819 MB eyes, ~1.93 GB total)", 1900, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen3VL-2B-Instruct-F16.gguf", "Qwen3-VL 2B Eyes (mmproj)", "Required vision projector add-on so Qwen3-VL 2B can see screenshots (~819 MB)", 820, {"vision_addon"}},
      {"Qwen2.5-VL-3B-Instruct-Q4_K_M.gguf", "Qwen2.5-VL 3B Vision", "Local Vision brain (pair with Vision Eyes mmproj below to click x,y visually), about 2.6 GB RAM", 2600, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen2.5-VL-3B-Instruct-Q8_0.gguf", "Qwen2.5-VL 3B Eyes (mmproj)", "Required vision projector add-on so Qwen2.5-VL 3B can see screenshots (~850 MB)", 850, {"vision_addon"}},
      {"Qwen2.5-VL-7B-Instruct-Q4_K_M.gguf", "Qwen2.5-VL 7B Vision", "High-accuracy Vision + Agent (~6.1 GB RAM, slower on CPU than 3B)", 6100, {"agent", "special", "do_live", "vision"}},
      {"mmproj-Qwen2.5-VL-7B-Instruct-Q8_0.gguf", "Qwen2.5-VL 7B Eyes (mmproj)", "Required vision projector add-on so Qwen2.5-VL 7B can see screenshots (~853 MB)", 860, {"vision_addon"}},
      {"Qwen3.5-9B-Coder.Q4_K_M.gguf", "Qwen3.5-Coder 9B", "Heavy 9B Coder (slower on CPU), about 7.2 GB RAM", 7200, {"agent", "special", "do_live"}},
      {"DeepSeek-R1-Distill-Qwen-1.5B-Q8_0.gguf", "DeepSeek-R1 1.5B", "Deep thinker (shows reasoning), about 2 GB RAM", 2300, {"think"}}};
  return c;
}

int RecommendedThreads(int cores) {
  if (cores <= 2) return 1;
  if (cores <= 4) return cores - 1;  // e.g. 3 threads on 4-core i3: faster AI while leaving 1 thread for the browser UI
  return std::min(8, std::max(3, cores / 2));
}

HwProfile TuneHardware(int total_mb, int avail_mb, int cores, const std::string& gpu_name, int vram_mb, const std::string& backend, bool pressure) {
  HwProfile hp;
  hp.gpu_name = gpu_name;
  hp.vram_mb = std::max(0, vram_mb);
  hp.ram_mb = std::max(0, total_mb);
  hp.avail_mb = std::max(0, avail_mb);
  hp.cores = std::max(1, cores);
  hp.threads = RecommendedThreads(hp.cores);

  const std::string gl = Lower(gpu_name);
  if (Has(gl, "nvidia") || Has(gl, "geforce") || Has(gl, "rtx") || Has(gl, "gtx") || Has(gl, "quadro")) hp.gpu_vendor = "nvidia";
  else if (Has(gl, "amd") || Has(gl, "radeon")) hp.gpu_vendor = "amd";
  else if (Has(gl, "intel") || Has(gl, "uhd") || Has(gl, "iris") || Has(gl, "arc")) hp.gpu_vendor = "intel";
  else if (Has(gl, "apple") || Has(gl, "m1") || Has(gl, "m2") || Has(gl, "m3") || Has(gl, "m4")) hp.gpu_vendor = "apple";
  else hp.gpu_vendor = "none";

  const std::string bl = Lower(backend);
  hp.backend = (bl == "cuda" || bl == "vulkan" || bl == "metal") ? bl : "cpu";
  const bool gpu_backend_active = (hp.backend != "cpu");

  int budget = hp.ram_mb > 0 ? hp.ram_mb * 45 / 100 : 2500;
  if (hp.avail_mb > 0) budget = std::min(budget, hp.avail_mb * 60 / 100);
  if (pressure) budget = budget * 60 / 100;

  if (pressure) {
    hp.gpu_layers = 0;
    hp.batch_size = 128;
    hp.ctx = 2048;
    hp.tier = "low_cpu";
    hp.reason = "Memory pressure detected; running safely on CPU with smaller context and batch.";
    return hp;
  }

  if (gpu_backend_active && hp.vram_mb >= 7500) {
    hp.gpu_layers = 99;
    hp.batch_size = 512;
    hp.ctx = (hp.ram_mb >= 12288) ? 8192 : 4096;
    hp.tier = "gpu_8gb_plus";
    hp.reason = "High-VRAM GPU detected (" + std::to_string(hp.vram_mb) + " MB); full GPU offload enabled.";
  } else if (gpu_backend_active && hp.vram_mb >= 3500) {
    hp.gpu_layers = 20;
    hp.batch_size = 512;
    hp.ctx = (budget >= 3800) ? 4096 : 2048;
    hp.tier = "gpu_4gb";
    hp.reason = "Mid-VRAM GPU detected (" + std::to_string(hp.vram_mb) + " MB); partial GPU offload (20 layers).";
  } else if (gpu_backend_active && hp.vram_mb >= 1500) {
    hp.gpu_layers = 6;
    hp.batch_size = 256;
    hp.ctx = (budget >= 3800) ? 4096 : 2048;
    hp.tier = "gpu_2gb";
    hp.reason = "Entry GPU detected (" + std::to_string(hp.vram_mb) + " MB VRAM); safe partial offload (6 layers) to avoid out-of-memory.";
  } else {
    hp.gpu_layers = 0;
    hp.batch_size = (hp.ram_mb > 0 && hp.ram_mb <= 8192) ? 128 : 256;
    hp.ctx = (budget >= 7000 && hp.ram_mb > 18432) ? 8192 : (budget >= 3800 ? 4096 : 2048);
    hp.tier = (hp.ram_mb > 0 && hp.ram_mb <= 8192) ? "low_cpu" : "mid_cpu";
    if (hp.vram_mb >= 1500 && !gpu_backend_active) {
      hp.reason = "GPU detected (" + std::to_string(hp.vram_mb) + " MB VRAM), using tuned CPU backend (" + std::to_string(hp.threads) + " threads). Install Vulkan/CUDA llama-server for GPU offload.";
    } else {
      hp.reason = "CPU-only tuned profile (" + std::to_string(hp.threads) + " threads, batch " + std::to_string(hp.batch_size) + ").";
    }
  }
  return hp;
}

AutoPlan PlanAuto(int total_mb, int avail_mb, int cores, const std::string& mode, bool pressure) {
  AutoPlan p;
  int budget = total_mb > 0 ? total_mb * 45 / 100 : 2500;               // never more than 45% of the RAM for the AI
  if (avail_mb > 0) budget = std::min(budget, avail_mb * 60 / 100);      // and never more than 60% of what is free now
  if (pressure) budget = budget * 60 / 100;                              // the memory watchdog had to stop the engine before: go smaller
  p.budget_mb = budget;
  // Keep ctx capped at 4096 on <=18 GB RAM machines so the browser + AI stay responsive without swapping.
  p.ctx = (budget >= 7000 && total_mb > 18432) ? 8192 : budget >= 3800 ? 4096 : 2048;
  p.threads = RecommendedThreads(cores);
  std::vector<std::string> order;
  const bool tool_mode = (mode == "agent" || mode == "special" || mode == "do_live");
  if (tool_mode && p.ctx < 4096) p.ctx = 4096;  // enough room for compact page_snapshot + tool loop (single -np 1 slot)
  // Primary brain for do_live is Qwen2.5-Coder 7B (best tool-calling, web search & DOM reasoning on 16 GB RAM); Vision 3B stays as fallback.
  if (mode == "do_live") order = {"qwen2.5-coder-7b-instruct-q4_k_m.gguf", "Qwen3.5-4B-Q4_K_M.gguf", "Qwen3VL-4B-Instruct-Q4_K_M.gguf", "Qwen3.5-9B-Q4_K_M.gguf", "Qwen3VL-2B-Instruct-Q4_K_M.gguf", "SmolVLM2-2.2B-Instruct-Agentic-GUI-Q4_K_M.gguf", "Qwen2.5-VL-3B-Instruct-Q4_K_M.gguf", "qwen2.5-coder-3b-instruct-q8_0.gguf", "gemma-2-2b-it-Q4_K_M.gguf"};
  else if (tool_mode) order = {"qwen2.5-coder-7b-instruct-q4_k_m.gguf", "qwen2.5-coder-3b-instruct-q8_0.gguf", "Qwen2.5-VL-3B-Instruct-Q4_K_M.gguf", "Qwen3.5-9B-Coder.Q4_K_M.gguf", "gemma-2-2b-it-Q4_K_M.gguf"};
  if (mode == "think") order = {"DeepSeek-R1-Distill-Qwen-1.5B-Q8_0.gguf"};
  if (!tool_mode) order.push_back("Phi-3-mini-4k-instruct-Q4_K_M.gguf");
  for (const char* f : {"gemma-2-2b-it-Q4_K_M.gguf", "qwen2-1_5b-instruct-q4_k_m.gguf", "tinyllama-1.1b-chat-v1.0.Q4_K_M.gguf"}) order.push_back(f);
  for (const std::string& f : order)
    for (const ModelInfo& m : Catalog())
      if (m.file == f && m.ram_mb + p.ctx / 8 <= budget) { p.model = f; return p;}
  p.model = "tinyllama-1.1b-chat-v1.0.Q4_K_M.gguf";
  p.low = true;
  p.ctx = 2048;
  return p;
}

std::string ModelUrl(const std::string& file) {
  if (file == "mmproj-GLM-4.6V-Flash-BF16.gguf") return "https://huggingface.co/unsloth/GLM-4.6V-Flash-GGUF/resolve/main/mmproj-BF16.gguf";
  if (file == "mmproj-gemma-4-E4B-it-F16.gguf") return "https://huggingface.co/unsloth/gemma-4-E4B-it-GGUF/resolve/main/mmproj-F16.gguf";
  if (file == "mmproj-Qwen3.5-4B-BF16.gguf") return "https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/main/mmproj-BF16.gguf";
  if (file == "mmproj-Qwen3.5-9B-BF16.gguf") return "https://huggingface.co/unsloth/Qwen3.5-9B-GGUF/resolve/main/mmproj-BF16.gguf";
  static const std::pair<const char*, const char*> repos[] = {
      {"tinyllama-1.1b-chat-v1.0.Q4_K_M.gguf", "TheBloke/TinyLlama-1.1B-Chat-v1.0-GGUF"},
      {"qwen2-1_5b-instruct-q4_k_m.gguf", "Qwen/Qwen2-1.5B-Instruct-GGUF"},
      {"gemma-2-2b-it-Q4_K_M.gguf", "bartowski/gemma-2-2b-it-GGUF"},
      {"Phi-3-mini-4k-instruct-Q4_K_M.gguf", "bartowski/Phi-3-mini-4k-instruct-GGUF"},
      {"qwen2.5-coder-7b-instruct-q4_k_m.gguf", "Qwen/Qwen2.5-Coder-7B-Instruct-GGUF"},
      {"qwen2.5-coder-3b-instruct-q8_0.gguf", "Qwen/Qwen2.5-Coder-3B-Instruct-GGUF"},
      {"Qwen3.5-9B-Coder.Q4_K_M.gguf", "mradermacher/Qwen3.5-9B-Coder-GGUF"},
      {"DeepSeek-R1-Distill-Qwen-1.5B-Q8_0.gguf", "bartowski/DeepSeek-R1-Distill-Qwen-1.5B-GGUF"},
      {"UI-TARS-1.5-7B.Q4_K_M.gguf", "mradermacher/UI-TARS-1.5-7B-GGUF"},
      {"UI-TARS-1.5-7B.mmproj-Q8_0.gguf", "mradermacher/UI-TARS-1.5-7B-GGUF"},
      {"UI-TARS-2B-SFT-Q4_K_M.gguf", "bartowski/UI-TARS-2B-SFT-GGUF"},
      {"mmproj-UI-TARS-2B-SFT-f16.gguf", "bartowski/UI-TARS-2B-SFT-GGUF"},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-Q4_K_M.gguf", "ahmadw/SmolVLM2-2.2B-Agentic-GUI-GGUF"},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-Q8_0.gguf", "ahmadw/SmolVLM2-2.2B-Agentic-GUI-GGUF"},
      {"SmolVLM2-2.2B-Instruct-Agentic-GUI-mmproj-f16.gguf", "ahmadw/SmolVLM2-2.2B-Agentic-GUI-GGUF"},
      {"GLM-4.6V-Flash-Q4_K_M.gguf", "unsloth/GLM-4.6V-Flash-GGUF"},
      {"gemma-4-E4B-it-Q4_K_M.gguf", "unsloth/gemma-4-E4B-it-GGUF"},
      {"Qwen3.5-4B-Q4_K_M.gguf", "unsloth/Qwen3.5-4B-GGUF"},
      {"Qwen3.5-9B-Q4_K_M.gguf", "unsloth/Qwen3.5-9B-GGUF"},
      {"Qwen3VL-4B-Instruct-Q4_K_M.gguf", "Qwen/Qwen3-VL-4B-Instruct-GGUF"},
      {"mmproj-Qwen3VL-4B-Instruct-F16.gguf", "Qwen/Qwen3-VL-4B-Instruct-GGUF"},
      {"Qwen3VL-2B-Instruct-Q4_K_M.gguf", "Qwen/Qwen3-VL-2B-Instruct-GGUF"},
      {"mmproj-Qwen3VL-2B-Instruct-F16.gguf", "Qwen/Qwen3-VL-2B-Instruct-GGUF"},
      {"Qwen2.5-VL-3B-Instruct-Q4_K_M.gguf", "ggml-org/Qwen2.5-VL-3B-Instruct-GGUF"},
      {"mmproj-Qwen2.5-VL-3B-Instruct-Q8_0.gguf", "ggml-org/Qwen2.5-VL-3B-Instruct-GGUF"},
      {"Qwen2.5-VL-7B-Instruct-Q4_K_M.gguf", "ggml-org/Qwen2.5-VL-7B-Instruct-GGUF"},
      {"mmproj-Qwen2.5-VL-7B-Instruct-Q8_0.gguf", "ggml-org/Qwen2.5-VL-7B-Instruct-GGUF"},
      {"ggml-base.bin", "ggerganov/whisper.cpp"}};
  for (auto& r : repos) if (file == r.first) return std::string("https://huggingface.co/") + r.second + "/resolve/main/" + file;
  return "";
}

std::vector<std::string> ModelRoles(const std::string& file) {
  const std::string f = Lower(file);
  if (Has(f, "deepseek") || Has(f, "r1-distill")) return {"think"};
  if (Has(f, "qwen3vl") || Has(f, "qwen3-vl") || Has(f, "glm-4.6v") || Has(f, "gemma-4-e4b") || ((Has(f, "qwen3.5-4b") || Has(f, "qwen3.5-9b")) && !Has(f, "coder")) || Has(f, "smolvlm") || Has(f, "agentic-gui") || Has(f, "ui-tars")) return {"agent", "special", "do_live", "vision"};
  if (Has(f, "qwen2.5") || Has(f, "qwen2_5") || Has(f, "2.5b") || Has(f, "2_5b") || Has(f, "coder")) return {"agent", "special"};
  if (Has(f, "phi-3") || Has(f, "phi3") || Has(f, "phi-4") || Has(f, "phi")) return {"chat"};
  if (Has(f, "gemma")) return {"chat", "agent", "special"};
  for (const char* k : {"tinyllama", "qwen", "0.5b", "1b", "1.1b", "1_5b", "1.5b", "2b", "llama", "mistral", "smol"}) if (Has(f, k)) return {"chat"};
  return {"chat", "agent", "special"};
}

bool SandboxResolve(const std::string& root, const std::string& rel, std::string* out, std::string* err) {
  auto fail = [&](const char* m) { if (err) *err = m; return false; };
  if (rel.empty()) { *out = root; return true; }
  if (!ext::SafeRelativePath(rel)) return fail("path must be relative to the AI sandbox folder (no .., no drive letters)");
  std::error_code ec;
  fs::create_directories(root, ec);
  fs::path cur = fs::path(root);
  for (const auto& part : fs::path(rel)) {
    cur /= part;
    if (fs::is_symlink(fs::symlink_status(cur, ec))) return fail("links are not allowed in the sandbox");
  }
  const fs::path rc = fs::weakly_canonical(fs::path(root), ec), pc = fs::weakly_canonical(cur, ec);
  const std::string a = rc.generic_string(), b = pc.generic_string();
  if (b.size() < a.size() || b.compare(0, a.size(), a) != 0 || (b.size() > a.size() && b[a.size()] != '/')) return fail("path leaves the sandbox");
  *out = cur.generic_string();
  return true;
}

std::string BadWriteReason(const std::string& path, const std::string& content) {
  static const std::set<std::string> kNever = {".exe", ".dll", ".msi", ".msp", ".scr", ".com", ".pif", ".lnk", ".reg", ".sys", ".drv", ".cpl", ".msc", ".hta", ".wsf", ".wsh", ".jse", ".vbe",
      ".gadget", ".application", ".appref-ms", ".url", ".inf", ".ocx", ".ps1xml", ".psm1", ".psd1", ".jar", ".apk", ".app", ".dmg", ".pkg", ".deb", ".rpm", ".so", ".dylib", ".bin", ".elf",
      ".class", ".pyc", ".pyd", ".cab", ".iso", ".vhd", ".vhdx", ".bat", ".cmd", ".ps1", ".vbs"};
  std::string ext = Lower(fs::path(path).extension().string());
  if (kNever.count(ext)) return "programs, installers and launchers (" + ext + ") can never be created by the AI";
  // double extensions like report.pdf.exe
  std::string stem = Lower(fs::path(path).stem().string());
  if (kNever.count(Lower(fs::path(stem).extension().string()))) return "hidden program extension";
  if (content.size() > 2u * 1024 * 1024) return "file is too large (2 MB limit)";
  if (content.find('\0') != std::string::npos) return "binary content is not allowed";
  static const std::vector<std::pair<std::regex, const char*>> bad = [] {
    const auto F = std::regex::icase | std::regex::ECMAScript;
    std::vector<std::pair<std::regex, const char*>> v;
    v.emplace_back(std::regex(R"(\brm\s+(-[a-z]*\s+)*-[a-z]*[rf][a-z]*\s+(/|~|\*|\$home|\.\.?)(\s|$))", F), "recursive delete");
    v.emplace_back(std::regex(R"(\brm\s+.*--no-preserve-root)", F), "rm --no-preserve-root");
    v.emplace_back(std::regex(R"(\b(curl|wget)\b[^\n|]*\|\s*(sudo\s+)?(ba|z|da)?sh\b)", F), "download piped into a shell");
    v.emplace_back(std::regex(R"(\b(iwr|invoke-webrequest|invoke-expression|iex)\b)", F), "PowerShell download/execute");
    v.emplace_back(std::regex(R"(powershell(\.exe)?\s+.*-(enc|encodedcommand|e)\b)", F), "encoded PowerShell");
    v.emplace_back(std::regex(R"(\bformat\s+[a-z]:)", F), "format a drive");
    v.emplace_back(std::regex(R"(\b(mkfs(\.\w+)?|dd\s+if=.*of=/dev/|diskpart|bcdedit|cipher\s+/w)\b)", F), "disk wiping");
    v.emplace_back(std::regex(R"(\breg(\.exe)?\s+(add|delete|import)\b)", F), "registry edit");
    v.emplace_back(std::regex(R"(:\(\)\s*\{\s*:\|:&\s*\};:)", F), "fork bomb");
    v.emplace_back(std::regex(R"(\b(certutil|bitsadmin|mshta|rundll32|regsvr32|wscript|cscript)\b)", F), "Windows launcher");
    v.emplace_back(std::regex(R"(\bchmod\s+(-R\s+)?[0-7]*7[0-7]*\s+/(\s|$))", F), "chmod on /");
    v.emplace_back(std::regex(R"(\bschtasks\b|\bcrontab\s+-|/etc/(passwd|shadow|sudoers))", F), "system persistence or credentials");
    v.emplace_back(std::regex(R"(\bnc(at)?\s+(-[a-z]*e|.*-e\s)|/dev/tcp/)", F), "reverse shell");
    return v;
  }();
  for (const auto& b : bad) if (std::regex_search(content, b.first)) return std::string("contains a dangerous command (") + b.second + ")";
  return "";
}

bool IsPublicHttpUrl(const std::string& url) {
  const std::string l = Lower(url);
  size_t s = l.rfind("https://", 0) == 0 ? 8 : l.rfind("http://", 0) == 0 ? 7 : std::string::npos;
  if (s == std::string::npos) return false;
  size_t e = l.find_first_of("/?#", s);
  std::string auth = l.substr(s, e == std::string::npos ? std::string::npos : e - s);
  if (auth.find('@') != std::string::npos) return false;           // user:pass@host tricks
  if (!auth.empty() && auth[0] == '[') return false;               // IPv6 literal
  std::string host = auth.substr(0, auth.find(':'));
  if (host.empty() || host.find('.') == std::string::npos) return false;
  for (const char* suf : {".local", ".localhost", ".internal", ".lan", ".home", ".corp"}) {
    const std::string x = suf; if (host.size() >= x.size() && host.compare(host.size() - x.size(), x.size(), x) == 0) return false;
  }
  if (host == "localhost") return false;
  bool all_num = std::all_of(host.begin(), host.end(), [](unsigned char c) { return std::isdigit(c) || c == '.'; });
  if (all_num) {
    int a[4] = {-1, -1, -1, -1}; int n = 0; size_t p = 0;
    while (p <= host.size() && n < 4) { size_t d = host.find('.', p); if (d == std::string::npos) d = host.size(); const std::string part = host.substr(p, d - p); if (part.empty() || part.size() > 3) return false; a[n++] = std::stoi(part); p = d + 1; }
    if (n != 4) return false;
    if (a[0] == 10 || a[0] == 127 || a[0] == 0 || a[0] >= 224 || (a[0] == 169 && a[1] == 254) || (a[0] == 172 && a[1] >= 16 && a[1] <= 31) || (a[0] == 192 && a[1] == 168) || (a[0] == 100 && a[1] >= 64 && a[1] <= 127)) return false;
  }
  return true;
}

std::vector<std::string> ServerArgs(const std::string& model, int port, const std::string& key, int ctx, int threads, int gpu_layers, int batch_size) {
  std::vector<std::string> a = {"--host", "127.0.0.1", "--port", std::to_string(port), "-m", model, "-c", std::to_string(std::max(512, std::min(ctx, 32768))),
                                "--api-key", key, "--no-webui", "-np", "1"};
  if (threads > 0) { a.push_back("-t"); a.push_back(std::to_string(threads)); }
  if (gpu_layers > 0) { a.push_back("-ngl"); a.push_back(std::to_string(gpu_layers)); }
  const int safe_batch = std::max(64, std::min(batch_size > 0 ? batch_size : 256, 2048));
  a.push_back("-b"); a.push_back(std::to_string(safe_batch));
  return a;
}
}  // namespace sps::ai
