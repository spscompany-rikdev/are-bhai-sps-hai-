// Internal sps:// pages. Pure C++ (no CEF) so it is unit-tested on its own.
// In the Python browser every sps:// address was a dispatcher (dialog or action); here each name resolves to one of:
//   kPage     our own HTML page in ui/pages/<target>.html
//   kSettings the settings page, opened on section <target>
//   kPanel    a tab of the side panel
//   kAction   a built-in action ("lockdownOn", "about")
#pragma once
#include <string>
#include <vector>

namespace sps::internal {

enum class Kind { kPage, kSettings, kPanel, kAction };

struct Entry {
  const char* name;    // sps://<name>
  Kind kind;
  const char* target;  // page file name / settings section / panel name / action id
  const char* title;
  const char* bridge;  // kPage only: the ONLY bridge commands the page may call, separated by '|'
};

struct Route {
  const Entry* entry = nullptr;
  std::string fragment;  // without '#'
};

const std::vector<Entry>& All();
const Entry* Find(const std::string& name);

// True for "sps://x", "sps:x" and any letter case of the scheme, even when x is unknown (so the browser never tries to load it as a web address).
bool IsSpsUrl(const std::string& s);
// Parses a known sps address. Names are limited to [a-z0-9-], so a name can never inject anything into a file URL.
bool Parse(const std::string& s, Route* out);

// file:///.../ui/pages/<target>.html[#fragment]
std::string PageFileUrl(const std::string& ui_prefix, const Entry& e, const std::string& fragment);
// Settings section for a route ("" = start page); the route's own fragment is used only for sps://settings.
std::string SettingsSection(const Route& r);
// Page name for a file URL inside ui/pages/ ("" when the URL is not one of our registered pages).
std::string PageNameFromUrl(const std::string& ui_prefix, const std::string& url);
// What the address bar shows for one of our own pages ("sps://support"); "" when the URL is not ours.
std::string DisplayUrl(const std::string& ui_prefix, const std::string& url);
// True when `name` is a registered page that may call bridge command `cmd`.
bool BridgeAllows(const std::string& name, const std::string& cmd);

}  // namespace sps::internal
