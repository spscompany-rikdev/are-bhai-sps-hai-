// Finds a Widevine CDM that Google Chrome, Microsoft Edge or Brave already put on this computer, so that Netflix, Disney+ and
// similar sites can play protected video without SPS Browser shipping Google's closed module (it is only READ from where the
// other browser keeps it, never copied or changed).
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "platform.h"

namespace fs = std::filesystem;

namespace sps::platform {
namespace {
std::string Env(const char* n) { const char* v = std::getenv(n); return v ? v : ""; }

#if defined(_WIN32)
const char* kPlat = "win_x64";
const char* kLib = "widevinecdm.dll";
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
const char* kPlat = "mac_arm64";
#else
const char* kPlat = "mac_x64";
#endif
const char* kLib = "libwidevinecdm.dylib";
#else
const char* kPlat = "linux_x64";
const char* kLib = "libwidevinecdm.so";
#endif

// "<root>/<version>/_platform_specific/<plat>/<lib>" or "<root>/_platform_specific/<plat>/<lib>" -> library path and version from manifest.json
bool FromRoot(const fs::path& root, std::string* lib_out, std::string* ver_out) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return false;
  std::vector<fs::path> cands;
  if (fs::exists(root / "_platform_specific", ec)) cands.push_back(root);
  for (auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    if (it->is_directory(ec) && fs::exists(it->path() / "_platform_specific", ec)) cands.push_back(it->path());
  std::sort(cands.begin(), cands.end(), [](const fs::path& a, const fs::path& b) { return a.filename().string() > b.filename().string(); });   // newest version first (names compare as text: good enough for 4.10.x style)
  for (const fs::path& c : cands) {
    const fs::path lib = c / "_platform_specific" / kPlat / kLib;
    if (!fs::is_regular_file(lib, ec)) continue;
    std::string ver;
    const fs::path root_canon = fs::weakly_canonical(root, ec);
    const fs::path manifest = fs::weakly_canonical(c / "manifest.json", ec);
    if (ec || manifest.string().rfind(root_canon.string(), 0) != 0 || !fs::is_regular_file(manifest, ec)) {
      *lib_out = lib.string();
      *ver_out = ver;
      return true;
    }
    std::ifstream m(manifest);
    std::stringstream ss; ss << m.rdbuf();
    const std::string j = ss.str();
    const size_t k = j.find("\"version\"");
    if (k != std::string::npos) {
      const size_t q1 = j.find('"', j.find(':', k) + 1), q2 = q1 == std::string::npos ? q1 : j.find('"', q1 + 1);
      if (q2 != std::string::npos) ver = j.substr(q1 + 1, q2 - q1 - 1);
    }
    *lib_out = lib.string();
    *ver_out = ver;
    return true;
  }
  return false;
}
}  // namespace

std::string FindWidevineCdm(std::string* version) {
  std::vector<fs::path> roots;
#if defined(_WIN32)
  const std::string local = Env("LOCALAPPDATA"), pf = Env("ProgramFiles"), pf86 = Env("ProgramFiles(x86)");
  for (const char* b : {"Google\\Chrome", "Microsoft\\Edge", "BraveSoftware\\Brave-Browser"}) {
    roots.push_back(fs::path(local) / b / "User Data" / "WidevineCdm");   // the copy the browser keeps updated
    for (const std::string& base : {local, pf, pf86}) {
      std::error_code ec;
      const fs::path app = fs::path(base) / b / "Application";
      if (!fs::is_directory(app, ec)) continue;
      for (auto it = fs::directory_iterator(app, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) roots.push_back(it->path() / "WidevineCdm");
    }
  }
#elif defined(__APPLE__)
  const std::string home = Env("HOME");
  for (const char* b : {"Google/Chrome", "Microsoft Edge", "BraveSoftware/Brave-Browser"}) roots.push_back(fs::path(home) / "Library/Application Support" / b / "WidevineCdm");
  for (const char* app : {"Google Chrome", "Microsoft Edge", "Brave Browser"}) {
    std::error_code ec;
    const fs::path fw = fs::path("/Applications") / (std::string(app) + ".app/Contents/Frameworks");
    if (!fs::is_directory(fw, ec)) continue;
    for (auto it = fs::recursive_directory_iterator(fw, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (it.depth() > 4) { it.disable_recursion_pending(); continue; }
      if (it->is_directory(ec) && it->path().filename() == "WidevineCdm") roots.push_back(it->path());
    }
  }
#else
  const std::string home = Env("HOME");
  for (const char* b : {"google-chrome", "chromium", "microsoft-edge", "BraveSoftware/Brave-Browser"}) roots.push_back(fs::path(home) / ".config" / b / "WidevineCdm");
  for (const char* r : {"/opt/google/chrome/WidevineCdm", "/opt/microsoft/msedge/WidevineCdm", "/opt/brave.com/brave/WidevineCdm", "/usr/lib/chromium/WidevineCdm", "/usr/lib/chromium-browser/WidevineCdm"}) roots.push_back(r);
#endif
  for (const fs::path& r : roots) {
    std::string lib, ver;
    if (FromRoot(r, &lib, &ver)) { if (version) *version = ver; return lib; }
  }
  return "";
}

std::string FindWidevineCdmDir(std::string* version) {
  const std::string lib = FindWidevineCdm(version);
  if (lib.empty()) return "";
  std::error_code ec;
  fs::path lp(lib);
  if (lp.parent_path().parent_path().filename() == "_platform_specific") {
    const fs::path dir = lp.parent_path().parent_path().parent_path();
    if (fs::is_regular_file(dir / "manifest.json", ec)) return dir.string();
  }
  return "";
}
}  // namespace sps::platform
