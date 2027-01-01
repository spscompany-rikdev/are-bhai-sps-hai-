#include "internal_pages.h"

#include <cctype>

namespace sps::internal {

namespace {
const std::vector<Entry>& Table() {
  static const std::vector<Entry> t = {
      {"whats-new", Kind::kPage, "whats-new", "What's New", "uiSettings|appVersion|openPage"},
      {"support", Kind::kPage, "support", "Support", "uiSettings|supportInfo|openUrl|openPage"},
      {"notes", Kind::kPage, "notes", "Notes", "uiSettings|notesGet|notesSave"},
      {"security-log", Kind::kPage, "security_log", "Security log", "uiSettings|secLogGet|secLogClear"},
      {"dino", Kind::kPage, "dino", "Dino game", "uiSettings"},
      {"settings", Kind::kSettings, "", "Settings", ""},
      {"extensions", Kind::kPage, "extensions", "Extensions", "uiSettings|extList|extGet|extSave|extToggle|extRemove|extRun|extExport|extReload|extManifest|extAdd|extInstallStore|extInstallPackage|extInstallData|extCheckUpdates|extShortcutGet|extShortcutSet|openUrl"},
      {"tools", Kind::kPage, "tools", "SPS Tools", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"journeys", Kind::kPage, "tools", "Journeys", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"net-internals", Kind::kPage, "tools", "Network internals", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"components", Kind::kPage, "tools", "Components", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"sync-internals", Kind::kPage, "tools", "Sync internals", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"discards", Kind::kPage, "tools", "Discards", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"policy", Kind::kPage, "tools", "Policy", "uiSettings|mediaList|mediaControl|priceList|priceAdd|priceRemove|priceCheck|historyGroups|historyExport|backupExport|backupImport|browserImportList|browserImport|internalsInfo|openUrl"},
      {"default-browser", Kind::kPage, "default_browser", "Default browser", "uiSettings|defaultBrowserInfo|defaultBrowserSet|defaultBrowserRegister|defaultBrowserUnregister|defaultBrowserCheck|defaultBrowserSeen"},
      {"profiles", Kind::kPage, "profiles", "Profiles", "uiSettings|profileList|profileCreate|profileSwitch|profileDelete|openUrl"},
      {"legal", Kind::kPage, "legal", "Legal", "uiSettings|openPage|openUrl"},
      {"terms", Kind::kPage, "legal", "Terms and Conditions", "uiSettings|openPage|openUrl"},
      {"privacy", Kind::kPage, "legal", "Privacy Policy", "uiSettings|openPage|openUrl"},
      {"licenses", Kind::kPage, "legal", "Licenses", "uiSettings|openPage|openUrl"},
      {"license", Kind::kPage, "legal", "License", "uiSettings|openPage|openUrl"},
      {"notice", Kind::kPage, "legal", "Notice", "uiSettings|openPage|openUrl"},
      {"third-party", Kind::kPage, "legal", "Third-party software", "uiSettings|openPage|openUrl"},
      {"help", Kind::kPage, "help", "Help", "uiSettings|openPage|defaultBrowserInfo"},
      {"about", Kind::kPage, "about", "About SPS Browser", "uiSettings|internalsInfo|openPage|updateInfo|updateCheckNow|updateInstallNow|repairCheck|repairRun"},
      {"tour", Kind::kPage, "tour", "Welcome tour", "uiSettings|tourDone|openPage|home"},
      {"dashboard", Kind::kPage, "dashboard", "Dashboard", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"privacy-dashboard", Kind::kPage, "dashboard", "Privacy dashboard", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"stats", Kind::kPage, "dashboard", "Browser stats", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"usage-stats", Kind::kPage, "dashboard", "Usage statistics", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"threat-watch", Kind::kPage, "dashboard", "Threat watch", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"crash-reports", Kind::kPage, "dashboard", "Crash reports", "uiSettings|getSettings|setSetting|stats|filterStats|taskList|storeGet|profileList|internalsInfo|errorLog|threatWatchStatus|threatWatchRun|openPage"},
      {"toolspack", Kind::kPage, "toolspack", "Tools pack", "uiSettings|taskList|tabsBulk|closeDuplicates|closeBlank|reloadAll|tabsStop|tabsZoomReset|sortTabsBy|tabsReverse|tabMove|tabGroup|openMulti|newWindow|reopenWindow|snapshotSave|snapshotRestore|pageScroll|notesGet|notesSave|getSettings|setSetting|openPage"},
      {"organizer", Kind::kPage, "toolspack", "Tab organizer", "uiSettings|taskList|tabsBulk|closeDuplicates|closeBlank|reloadAll|tabsStop|tabsZoomReset|sortTabsBy|tabsReverse|tabMove|tabGroup|openMulti|newWindow|reopenWindow|snapshotSave|snapshotRestore|pageScroll|notesGet|notesSave|getSettings|setSetting|openPage"},
      {"privacy-guide", Kind::kPage, "privacy_guide", "Privacy guide", "uiSettings|getSettings|setSetting|openPage"},
      {"bookmark-manager", Kind::kPage, "bookmarks", "Bookmarks", "uiSettings|storeGet|storeSet|taskList|openUrl|openMulti|bmImport|openPage"},
      {"recently-closed", Kind::kPage, "recent", "Recently closed", "uiSettings|closedList|closedOpen|reopenWindow|snapshotSave|snapshotRestore|snapshotInfo|openPage"},
      {"sync-manager", Kind::kPage, "sync", "Profile sync", "uiSettings|getSettings|setSetting|storeGet|storeSet|syncUpload|syncDownload|openPage"},
      {"controls", Kind::kPage, "controls", "Controls", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"themes", Kind::kPage, "controls", "Theme store", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"zoom-levels", Kind::kPage, "controls", "Per-site zoom", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"auto-open", Kind::kPage, "controls", "Auto-open file types", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"privacy-sandbox", Kind::kPage, "controls", "Privacy sandbox", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"protected-content", Kind::kPage, "controls", "Protected content", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"scan-file", Kind::kPage, "controls", "Scan a file", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"wipe", Kind::kPage, "controls", "Wipe browser data", "uiSettings|getSettings|setSetting|lockdownOn|lockdownOff|lockdownCheck|clearData|sandboxStatus|quitBrowser|drmStatus|scanFileDialog|scanLast|openPage"},
      {"tasks", Kind::kPage, "tasks", "Task manager", "uiSettings|taskList|taskSleep|taskClose|taskWake|errorLog"},
      {"images", Kind::kPage, "images", "All images", "uiSettings|imagesCollect|imageSave|lensImage|openUrl"},
      {"flags", Kind::kSettings, "performance", "Browser flags", ""},
      {"sync", Kind::kSettings, "sync", "Sync and extensions", ""},
      {"emergency", Kind::kSettings, "lockdown", "Emergency controls", ""},
      {"unlock", Kind::kSettings, "lockdown", "Lockdown unlock", ""},
      {"permissions", Kind::kSettings, "persite", "Site permissions", ""},
      {"isolation", Kind::kSettings, "sandbox", "Profile isolation", ""},
      {"security", Kind::kPanel, "privacy", "Security", ""},
      {"local-ai", Kind::kPanel, "ai", "AI", ""},
      {"history", Kind::kPanel, "history", "History", ""},
      {"lockdown", Kind::kAction, "lockdownOn", "Lockdown", ""},
      {"version", Kind::kAction, "about", "About SPS Browser", ""},
  };
  return t;
}
std::string Lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::string Trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
  return s.substr(a, b - a);
}
bool ValidName(const std::string& n) {
  if (n.empty() || n.size() > 32) return false;
  for (char c : n) if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '-')) return false;
  return true;
}
bool ValidFragment(const std::string& f) {
  if (f.size() > 64) return false;
  for (char c : f) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return false;
  return true;
}
// Splits "sps://name/rest?q#frag" -> name, fragment. Returns false when the scheme is not sps.
bool Split(const std::string& input, std::string* name, std::string* frag) {
  const std::string s = Trim(input);
  if (s.size() < 4 || Lower(s.substr(0, 4)) != "sps:") return false;
  size_t i = 4;
  if (s.compare(i, 2, "//") == 0) i += 2;
  size_t e = i;
  while (e < s.size() && s[e] != '/' && s[e] != '?' && s[e] != '#') e++;
  *name = Lower(s.substr(i, e - i));
  const size_t h = s.find('#', e);
  *frag = h == std::string::npos ? "" : s.substr(h + 1);
  return true;
}
}  // namespace

const std::vector<Entry>& All() { return Table(); }

const Entry* Find(const std::string& name) {
  for (const Entry& e : Table()) if (name == e.name) return &e;
  return nullptr;
}

bool IsSpsUrl(const std::string& s) {
  std::string n, f;
  return Split(s, &n, &f);
}

bool Parse(const std::string& s, Route* out) {
  std::string n, f;
  if (!Split(s, &n, &f) || !ValidName(n)) return false;
  const Entry* e = Find(n);
  if (!e) return false;
  out->entry = e;
  out->fragment = ValidFragment(f) ? f : "";
  // names that open one section of a shared page: sps://terms -> legal#terms, sps://journeys -> tools#journeys, ...
  if (out->fragment.empty()) {
    static const struct { const char* name; const char* fragment; } kDefaults[] = {
        {"journeys", "journeys"}, {"threat-watch", "threat"}, {"themes", "themes"}, {"zoom-levels", "zoom"}, {"auto-open", "autoopen"}, {"privacy-sandbox", "sandbox"}, {"protected-content", "drm"}, {"wipe", "wipe"}, {"scan-file", "scan"}, {"privacy-dashboard", "privacy"}, {"stats", "stats"}, {"usage-stats", "usage"}, {"crash-reports", "crashes"}, {"organizer", "organizer"}, {"net-internals", "internals"}, {"components", "internals"}, {"sync-internals", "internals"},
        {"discards", "internals"}, {"policy", "internals"}, {"terms", "terms"}, {"privacy", "privacy"}, {"licenses", "licenses"},
        {"license", "licenses"}, {"notice", "notice"}, {"third-party", "third"}};
    for (const auto& d : kDefaults) if (n == d.name) out->fragment = d.fragment;
  }
  return true;
}

std::string PageFileUrl(const std::string& ui_prefix, const Entry& e, const std::string& fragment) {
  return ui_prefix + "pages/" + e.target + ".html" + (fragment.empty() || !ValidFragment(fragment) ? "" : "#" + fragment);
}

std::string SettingsSection(const Route& r) {
  if (!r.entry || r.entry->kind != Kind::kSettings) return "";
  const std::string t = r.entry->target;
  return t.empty() ? r.fragment : t;
}

std::string PageNameFromUrl(const std::string& ui_prefix, const std::string& url) {
  const std::string pre = ui_prefix + "pages/";
  if (url.compare(0, pre.size(), pre) != 0) return "";
  size_t e = pre.size();
  while (e < url.size() && url[e] != '.' && url[e] != '#' && url[e] != '?') e++;
  const std::string file = url.substr(pre.size(), e - pre.size());
  // The page file name is the route's target (default_browser.html belongs to sps://default-browser): without this lookup those pages were not
  // recognised as our own and every bridge call from them was refused ("Could not reach the browser").
  const Entry* en = Find(file);
  if (!en || en->kind != Kind::kPage) {
    en = nullptr;
    for (const Entry& c : Table()) if (c.kind == Kind::kPage && file == c.target) { en = &c; break; }
  }
  if (!en) return "";
  const std::string name = en->name;
  if (url.compare(e, 5, ".html") != 0) return "";
  const size_t after = e + 5;
  if (after != url.size() && url[after] != '#' && url[after] != '?') return "";
  return name;
}

std::string DisplayUrl(const std::string& ui_prefix, const std::string& url) {
  const std::string pg = PageNameFromUrl(ui_prefix, url);
  const size_t h = url.find('#');
  const std::string frag = h == std::string::npos || !ValidFragment(url.substr(h + 1)) ? "" : url.substr(h);
  if (!pg.empty()) return "sps://" + pg + frag;
  const std::string st = ui_prefix + "settings.html";
  if (url.compare(0, st.size(), st) == 0 && (url.size() == st.size() || url[st.size()] == '#' || url[st.size()] == '?')) return "sps://settings" + frag;
  return "";
}

bool BridgeAllows(const std::string& name, const std::string& cmd) {
  const Entry* e = Find(name);
  if (!e || e->kind != Kind::kPage || cmd.empty()) return false;
  const std::string list = std::string("|") + e->bridge + "|";
  return list.find("|" + cmd + "|") != std::string::npos;
}

}  // namespace sps::internal
