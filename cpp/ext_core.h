// Extension runtime, CEF-free part: manifest reading, match patterns, declarativeNetRequest -> ABP filter lines, script wrapping.
#pragma once
#include <string>
#include <vector>

namespace sps::ext {
struct ContentScript { std::vector<std::string> matches, exclude, js, css; std::string run_at = "document_idle"; bool all_frames = false; };
struct Manifest {
  std::string name, version, description;
  int manifest_version = 3;
  std::vector<ContentScript> scripts;
  std::vector<std::string> dnr_files, permissions;
};
bool ParseManifest(const std::string& text, Manifest* m, std::string* err);
// Chrome match patterns: <all_urls>, *://*.example.com/*, https://example.com/path*
bool MatchPattern(const std::string& pattern, const std::string& url);
bool MatchesAny(const std::vector<std::string>& patterns, const std::string& url);
// declarativeNetRequest static rules (JSON array) -> one ABP rule per line; counts the converted rules.  regexFilter / redirect / modifyHeaders rules are skipped.
std::string DnrToAbp(const std::string& rules_json, int* converted, int* skipped);
std::string ExtensionId(const std::string& name, const std::string& path);  // 16 hex chars, stable
// Wraps an extension script in its own function scope with a minimal chrome.* shim (runtime.getManifest/getURL/id, storage.local on localStorage).
std::string WrapScript(const std::string& id, const std::string& name, const std::string& version, const std::string& source, bool sandbox = true);
// sandbox = true (setting extension_sandbox): the script cannot see cookies, the page's own storage or the browser bridge; chrome.storage keeps working.
// A relative path inside the extension folder: no "..", no absolute paths, no backslash tricks.
bool SafeRelativePath(const std::string& p);
}  // namespace sps::ext
