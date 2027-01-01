// Tools layer of the shell: windows, bulk tab actions, WireGuard VPN, encrypted folder sync, extensions, Chrome-style printing.
#include <algorithm>
#include <ctime>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "app.h"
#include "ext_core.h"
#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "internal_pages.h"
#include "minijson.h"
#include "pages.h"
#include "platform.h"
#include "settings_gen.h"
#include "shell.h"

namespace sps {
namespace fs = std::filesystem;
namespace {
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string Json(CefRefPtr<CefValue> v) { return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
std::string JsonDict(CefRefPtr<CefDictionaryValue> d) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); return Json(v); }
std::string ReadFile(const std::string& p, size_t max = 32u * 1024 * 1024) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  return s.size() > max ? std::string() : s;
}
bool IsWebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string Msg(const std::string& m, bool ok = true) { return "{\"ok\":" + std::string(ok ? "true" : "false") + ",\"message\":" + JsonEscape(m) + "}"; }
std::string SafeFile(std::string n) {
  for (char& c : n) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) c = '_';
  if (n.empty() || n == "." || n == "..") n = "page";
  return n.substr(0, 100);
}
std::string Clean(const std::string& s, size_t max) {
  std::string o;
  for (unsigned char c : s) if (c >= 32 && c != 127 && o.size() < max) o.push_back(static_cast<char>(c));
  return o;
}
bool ValidColor(const std::string& c) { static const char* ok[] = {"blue", "red", "green", "yellow", "purple", "pink", "cyan", "orange", "grey"}; return std::any_of(std::begin(ok), std::end(ok), [&](const char* x) { return c == x; }); }
}  // namespace

// ───────────────────────── settings page ─────────────────────────
bool Shell::ShowInDropdown(const std::string& file_url, const std::string& title, const std::string& tab_url) {
  Tab* cur = ById(active_);
  if (force_tab_ || !chrome_view_ || !ui_ready_ || app_mode_ || !cur || cur->priv || !SettingBool("pages_in_dropdown")) return false;
  EmitTo(chrome_view_, "dropPage", "{\"url\":" + JsonEscape(file_url) + ",\"title\":" + JsonEscape(title) + ",\"tab\":" + JsonEscape(tab_url) + "}");
  return true;
}
void Shell::OpenSettingsTab(const std::string& page) {
  if (ShowInDropdown(ui_prefix_ + "settings.html" + (page.empty() ? "" : "#" + page), "Settings", "sps://settings" + (page.empty() ? std::string() : "#" + page))) return;
  for (auto& t : tabs_) if (t.internal == "settings") { ActivateTab(t.id); if (auto b = BrowserOf(&t)) b->GetMainFrame()->LoadURL(ui_prefix_ + "settings.html" + (page.empty() ? "" : "#" + page)); return; }
  OpenTab(ui_prefix_ + "settings.html" + (page.empty() ? "" : "#" + page), true, false);
}

// ───────────────────────── sps:// internal pages ─────────────────────────
void Shell::OpenInternal(const std::string& sps_url) {
  internal::Route r;
  if (!internal::Parse(sps_url, &r)) {
    const int id = OpenTab("");
    if (Tab* t = ById(id)) ShowInternalPage(t, "about", "Unknown SPS page", UnknownInternalHtml(sps_url));
    return;
  }
  const internal::Entry& e = *r.entry;
  switch (e.kind) {
    case internal::Kind::kPage: {
      const std::string target = internal::PageFileUrl(ui_prefix_, e, r.fragment);
      for (auto& t : tabs_) {
        if (t.internal == e.name) {  // already open: bring it to the front instead of opening a second copy
          ActivateTab(t.id);
          if (auto b = BrowserOf(&t)) b->GetMainFrame()->LoadURL(target);
          return;
        }
      }
      if (ShowInDropdown(target, e.title, sps_url)) return;   // everything opens as a drop-down; only sign-in style pop-ups get a window
      if (e.name == std::string("notes") && r.fragment == "quick" && Setting("quick_notes_floating", false)) { NewWindow(target); return; }   // a small notes window of its own
      OpenTab(target, true, false);
      return;
    }
    case internal::Kind::kSettings:
      OpenSettingsTab(internal::SettingsSection(r));
      return;
    case internal::Kind::kPanel:
      ShowPanel(e.target);
      return;
    case internal::Kind::kAction: {
      const std::string action = e.target;
      if (action == "lockdownOn") {
        CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
        s->SetBool("lockdown_mode", true);
        s->SetString("lockdown_reason", "Activated via sps://lockdown");
        store_.Save();
        OnSettingChanged("lockdown_mode");
        OpenSettingsTab("lockdown");  // show the state and the unlock button
      } else if (action == "about") {
        const int id = OpenTab("");
        if (Tab* t = ById(id)) ShowInternalPage(t, "about", "About SPS Browser", AboutHtml(app_version_, EngineText()));
      }
      return;
    }
  }
}

namespace {
std::string TailLines(const std::string& path, size_t n) {
  std::ifstream f(path);
  if (!f) return "";
  std::vector<std::string> lines;
  std::string line;
  while (std::getline(f, line)) {
    if (line.size() > 400) line.resize(400);
    lines.push_back(line);
    if (lines.size() > n) lines.erase(lines.begin());
  }
  std::string out;
  for (const std::string& l : lines) out += l + "\n";
  return out;
}
const char* OsLabel() {  // human-readable, for the support page
#if defined(_WIN32)
  return "Windows";
#elif defined(__APPLE__)
  return "macOS";
#else
  return "Linux";
#endif
}
}  // namespace

std::string Shell::SupportInfoJson() {
  // The support form link: SPS_SUPPORT_FORM_URL, else the first usable line of support_form.txt next to the program (or in the data folder).
  std::string candidate;
  if (const char* env = std::getenv("SPS_SUPPORT_FORM_URL")) candidate = env;
  if (candidate.empty()) {
    for (const std::string& dir : {exe_dir_, data_dir_}) {
      std::ifstream f(dir + "/support_form.txt");
      std::string line;
      while (candidate.empty() && std::getline(f, line)) {
        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        size_t a = 0;
        while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) a++;
        line = line.substr(a);
        if (line.empty() || line[0] == '#' || line.find("PASTE_YOUR") != std::string::npos) continue;
        candidate = line;
      }
      if (!candidate.empty()) break;
    }
  }
  if (candidate.empty()) candidate = "https://docs.google.com/forms/d/e/1FAIpQLSdaE6lOwXHdDy3WJ5_ZjK0QdLt79omPyTG__wISWb9J9C8eeg/viewform?usp=header";
  const std::string form = SupportFormJson(candidate);  // Rust: only Google Forms links survive, empty strings otherwise
  const std::string errors = TailLines(data_dir_ + "/error_log.txt", 14);
  std::string o = "{\"version\":" + JsonEscape(app_version_) + ",\"os\":" + JsonEscape(OsLabel()) + ",\"engine\":" + JsonEscape(EngineText()) +
                  ",\"errors\":" + JsonEscape(errors) + ",";
  return form.size() > 1 && form[0] == '{' ? o + form.substr(1) : o + "\"form\":\"\",\"embed\":\"\"}";
}

std::string Shell::UiSettingsJson() {
  // Only what anim.js needs to theme a page. Never the whole settings dictionary (it holds VPN keys, folders and AI addresses).
  static const char* kKeys[] = {"accent_color", "animation_speed", "animation_style", "animations", "compact_mode", "dark_mode", "double_click_tab_close",
                                "dropdown_windows", "flags_reduce_ui_animations", "instant_answers", "omnibox_calculator", "unit_converter", "emoji_picker", "shortcuts_cheatsheet", "address_suggestions", "search_suggestions", "voice_search", "url_bar_show_etld", "smart_paste_url", "icon_style", "vertical_tabs", "tab_position", "sidebar_visible", "sidebar_width", "sidebar_bookmarks_tree", "show_bookmarks_bar", "open_bookmarks_in_background", "extensions_toolbar_visible", "ext_toolbar_overflow", "pinned_extensions", "toolbar_customizable", "touch_mode", "enable_tab_groups", "tab_emoji_favicon", "tab_preview_hover", "tab_audio_indicator", "tab_audio_waveform", "color_per_tab", "confirm_bulk_tab_actions", "split_view_enabled", "default_qr_service", "clipboard_history_enabled", "clipboard_history_max", "profile_display_name", "custom_theme", "show_status_bar", "focus_mode", "follow_system_dark_mode", "font_size", "page_transition_animation",
                                "panel_slide_animation", "reduce_motion", "ripple_effect", "scroll_tabs_with_wheel", "show_tab_count", "smooth_tab_switch",
                                "tab_close_animation", "tab_open_animation", "tab_tooltip_full_url", "theme", "ui_density", "window_corner_radius"};
  CefRefPtr<CefDictionaryValue> src = store_.Dict("settings");
  CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
  for (const char* k : kKeys) if (src->HasKey(k)) d->SetValue(k, src->GetValue(k)->Copy());
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(d);
  return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
}

// ───────────────────────── extensions ─────────────────────────
void Shell::LoadExtensions() {
  ext_scripts_.clear();
  if (!SettingBool("extensions_enabled")) return;
  CefRefPtr<CefValue> v = store_.Get("extensions");
  if (!v || v->GetType() != VTYPE_LIST) return;
  for (size_t i = 0; i < v->GetList()->GetSize(); ++i) {
    CefRefPtr<CefDictionaryValue> e = v->GetList()->GetDictionary(i);
    if (!e->GetBool("enabled")) continue;
    const std::string id = e->GetString("id"), dir = ProfileDataDir() + "/extensions/" + id;
    ext::Manifest m;
    if (!ext::ParseManifest(ReadFile(dir + "/manifest.json", 1 << 20), &m, nullptr)) continue;
    for (auto& cs : m.scripts) {
      ExtScript x;
      x.matches = cs.matches; x.exclude = cs.exclude; x.run_at = cs.run_at; x.all_frames = cs.all_frames; x.id = id; x.name = m.name; x.version = m.version;
      for (auto& f : cs.js) x.js += ReadFile(dir + "/" + f, 4u << 20) + "\n;\n";
      for (auto& f : cs.css) x.css += ReadFile(dir + "/" + f, 2u << 20) + "\n";
      if (!x.js.empty() || !x.css.empty()) ext_scripts_.push_back(std::move(x));
    }
  }
}

void Shell::InjectExtensions(Tab* t, CefRefPtr<CefFrame> f, bool start) {
  if (f && SettingBool("banking_block_extensions") && IsBankingUrl(f->GetURL().ToString())) return;   // banking shield: no extension code on bank pages
  if (ext_scripts_.empty() || !t || t->priv || !t->internal.empty()) return;
  const std::string url = f->GetURL();
  if (!IsWebUrl(url)) return;
  for (const ExtScript& x : ext_scripts_) {
    if (!x.all_frames && !f->IsMain()) continue;
    if ((x.run_at == "document_start") != start) continue;
    if (!ext::MatchesAny(x.matches, url) || (!x.exclude.empty() && ext::MatchesAny(x.exclude, url))) continue;
    if (!x.css.empty()) f->ExecuteJavaScript("(function(){var s=document.createElement('style');s.textContent=" + JsonEscape(x.css) + ";(document.head||document.documentElement).appendChild(s)})()", "", 0);
    if (!x.js.empty()) f->ExecuteJavaScript(ext::WrapScript(x.id, x.name, x.version, x.js, SettingBool("extension_sandbox")), "sps-ext://" + x.id + "/content.js", 0);
  }
}

void Shell::OnFrameLoadEnd(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f) {
  if (f && f->IsMain()) BankingNote(f->GetURL().ToString());
  if (f && f->IsMain()) PushStoreState();
  Tab* t = ByBrowser(b);
  if (t) InjectExtensions(t, f, false);
}

// VPN: the browser-only part lives in shell_vpn.cc (VpnAutoConnect, vpnb* commands); the whole-PC WireGuard-app path is in HandleToolsCommand below.

// ───────────────────────── commands ─────────────────────────
namespace {
// Drag a rectangle on the page; the numbers go back through __spsCmd("area:x,y,w,h") (page coordinates in CSS px).
const char* kAreaPicker = R"JS((function(){if(document.getElementById('__sps_pick'))return;
var o=document.createElement('div');o.id='__sps_pick';o.style.cssText='position:fixed;inset:0;z-index:2147483647;cursor:crosshair;background:rgba(0,0,0,.25);font:14px system-ui;color:#fff';
var tip=document.createElement('div');tip.textContent='Drag to choose the area to print - Esc cancels';tip.style.cssText='position:absolute;top:12px;left:50%;transform:translateX(-50%);background:#111;padding:8px 14px;border-radius:8px';o.appendChild(tip);
var box=document.createElement('div');box.style.cssText='position:absolute;border:2px solid #4c8dff;background:rgba(76,141,255,.15);display:none';o.appendChild(box);
var x0=0,y0=0,drag=false;function done(){o.remove();document.removeEventListener('keydown',key,true)}
function key(e){if(e.key==='Escape'){e.preventDefault();done();if(window.__spsCmd)window.__spsCmd('areaCancel')}}document.addEventListener('keydown',key,true);
o.addEventListener('mousedown',function(e){drag=true;x0=e.clientX;y0=e.clientY;box.style.display='block';e.preventDefault()});
o.addEventListener('mousemove',function(e){if(!drag)return;var x=Math.min(x0,e.clientX),y=Math.min(y0,e.clientY);box.style.left=x+'px';box.style.top=y+'px';box.style.width=Math.abs(e.clientX-x0)+'px';box.style.height=Math.abs(e.clientY-y0)+'px'});
o.addEventListener('mouseup',function(e){if(!drag)return;drag=false;var x=Math.min(x0,e.clientX),y=Math.min(y0,e.clientY),w=Math.abs(e.clientX-x0),h=Math.abs(e.clientY-y0);done();
if(w>8&&h>8&&window.__spsCmd)window.__spsCmd('area:'+Math.max(0,Math.round(x+(window.scrollX||0)))+','+Math.max(0,Math.round(y+(window.scrollY||0)))+','+Math.max(1,Math.round(w))+','+Math.max(1,Math.round(h)))});
document.documentElement.appendChild(o)})();)JS";
// Replies exactly once, from any thread (CEF's router callback is thread-safe).
struct Reply {
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb;
  void ok(const std::string& j) const { if (cb) cb->Success(j); }
  void fail(int c, const std::string& w) const { if (cb) cb->Failure(c, w); }
};
std::string OsName() { return sandbox::OsName(); }
std::string WireGuardExe() {
  if (OsName() != "windows") return "";
  for (const char* p : {"C:/Program Files/WireGuard/wireguard.exe", "C:/Program Files (x86)/WireGuard/wireguard.exe"}) if (platform::FileExists(p)) return p;
  return "";
}
}  // namespace

bool Shell::HandleToolsCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* active) {
  const Reply r{cb};
  auto ok = [&](const std::string& j = "{}") { r.ok(j); return true; };
  auto fail = [&](int c, const char* w) { r.fail(c, w); return true; };
  if (cmd.rfind("vpnb", 0) == 0) return HandleVpnbCommand(cmd, m, cb);   // browser-only SPS VPN (shell_vpn.cc)

  if (cmd == "notice") { Notice(Clean(Str(m, "text"), 120), Clean(Str(m, "tip"), 300), m->HasKey("bad") && m->GetType("bad") == VTYPE_BOOL && m->GetBool("bad")); return ok(); }
  if (HandleUiCommand(cmd, m, cb)) return true;
  if (cmd == "newtabCustom") return ok("{\"html\":" + JsonEscape(CustomNewTabHtml()) + "}");
  if (cmd == "weather") {
    const bool asked_by_box = m->HasKey("omni") && m->GetType("omni") == VTYPE_BOOL && m->GetBool("omni");   // typed in the address bar: follows search_suggestions and never from a private tab
    if (asked_by_box && (!SettingBool("search_suggestions") || (active && active->priv))) return ok("{\"ok\":false}");
    return WeatherLookup(Clean(Str(m, "city"), 80), cb);
  }
  if (cmd == "omniKeywords") return ok(active && active->priv ? "[]" : OmniKeywordsJson());
  if (cmd == "suggest") return OmniSuggest(Str(m, "q"), active && active->priv, cb);   // search_suggestions
  // ---------- windows / pages ----------
  if (cmd == "newWindow") { NewWindow(""); return ok(); }
  if (cmd == "tabNewWindow") { MoveTabToNewWindow(m->GetInt("id")); return ok(); }
  if (cmd == "openSettings") { OpenSettingsTab(Str(m, "page")); return ok(); }
  if (cmd == "filtersReload") { ReloadFilters(); return ok(); }
  if (cmd == "siteSettings") {  // the per-site panel of the address bar opens the settings page on its "Per-site" section
    Tab* t = active;
    if (t && IsWebUrl(t->url)) { std::string h = t->url.substr(t->url.find("://") + 3); h = h.substr(0, h.find_first_of("/?#:")); store_.Dict("ui")->SetString("persite_prefill", h); store_.Save(); }
    OpenSettingsTab("persite");
    return ok();
  }

  // ---------- Send tab: the web addresses of the open tabs (private tabs are never included) ----------
  if (cmd == "tabUrls") {
    std::string cur, curTitle, all;
    int n = 0;
    for (auto& x : tabs_) {
      if (x.priv || !IsWebUrl(x.url)) continue;
      if (x.id == active_) { cur = x.url; curTitle = x.title; }
      if (n < 500) { all += std::string(n ? "," : "") + JsonEscape(x.url); ++n; }
    }
    return ok("{\"current\":" + JsonEscape(cur) + ",\"title\":" + JsonEscape(curTitle) + ",\"urls\":[" + all + "]}");
  }

  // ---------- bulk actions on multi-selected tabs ----------
  if (cmd == "tabsBulk") {
    std::string act = Str(m, "action");
    if (act.empty()) act = Str(m, "act");
    std::vector<int> ids;
    if (m->HasKey("ids") && m->GetType("ids") == VTYPE_LIST) { auto l = m->GetList("ids"); for (size_t i = 0; i < l->GetSize() && i < 500; ++i) if (l->GetType(i) == VTYPE_INT) ids.push_back(l->GetInt(i)); }
    std::vector<int> valid;
    for (int id : ids) if (ById(id) && std::find(valid.begin(), valid.end(), id) == valid.end()) valid.push_back(id);
    if (valid.empty()) return fail(400, "no tabs selected");
    auto sel = [&](int id) { return std::find(valid.begin(), valid.end(), id) != valid.end(); };
    std::string out = "{}";
    if (act == "close") { for (int id : valid) CloseTab(id); }
    else if (act == "closeOthers") { std::vector<int> kill; for (auto& t : tabs_) if (!sel(t.id) && !t.pinned) kill.push_back(t.id); for (int id : kill) CloseTab(id); }
    else if (act == "pin" || act == "unpin") { for (int id : valid) ById(id)->pinned = act == "pin"; std::stable_partition(tabs_.begin(), tabs_.end(), [](const Tab& a) { return a.pinned; }); PushState(); }
    else if (act == "mute" || act == "unmute") { for (int id : valid) { Tab* x = ById(id); x->muted = act == "mute"; if (auto b = BrowserOf(x)) b->GetHost()->SetAudioMuted(x->muted); } PushState(); }
    else if (act == "reload") { for (int id : valid) { Tab* x = ById(id); if (!x || x->sleeping) continue; if (SettingBool("bulk_reload_skips_about_pages") && (!x->internal.empty() || x->url.rfind("about:", 0) == 0)) continue; if (auto b = BrowserOf(x)) b->Reload(); } }
    else if (act == "duplicate") { for (int id : valid) { Tab* x = ById(id); if (x && !x->url.empty() && x->internal.empty()) { const std::string u = x->url; const bool p = x->priv; OpenTab(u, false, p); } } }
    else if (act == "sleep") {
      for (int id : valid) { Tab* x = ById(id); if (x && x->id != active_ && x->view && IsWebUrl(x->url)) { DetachAndClose(x->view); x->view = nullptr; x->sleeping = true; } }
      PushState();
    }
    else if (act == "bookmark") {
      CefRefPtr<CefValue> v = store_.Get("bookmarks");
      CefRefPtr<CefListValue> list = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
      int added = 0;
      for (int id : valid) {
        Tab* x = ById(id);
        if (!x || x->priv || !IsWebUrl(x->url)) continue;
        bool had = false;
        for (size_t i = 0; i < list->GetSize(); ++i) if (list->GetDictionary(i)->GetString("url") == x->url) had = true;
        if (had) continue;
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", x->url); e->SetString("title", x->title);
        std::string folder = Clean(Str(m, "folder"), 40);
        if (folder.empty() && valid.size() > 1) { const std::string pre = Clean(SettingStr("auto_bookmark_folder_prefix"), 30); if (!pre.empty()) { const std::time_t tt = std::time(nullptr); char d[16]; std::strftime(d, sizeof d, "%Y-%m-%d", std::localtime(&tt)); folder = pre + " " + d; } }
        if (!folder.empty()) e->SetString("folder", folder);
        list->SetDictionary(list->GetSize(), e); ++added;
      }
      CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(list); store_.Set("bookmarks", nv); PushState();
      out = "{\"added\":" + std::to_string(added) + "}";
    }
    else if (act == "group") {
      const std::string name = Clean(Str(m, "name"), 24), color = Str(m, "color");
      if (name.empty()) { for (int id : valid) ById(id)->group.clear(); }
      else {
        CefRefPtr<CefDictionaryValue> g = store_.Dict("groups");
        if (!g->HasKey(name) || ValidColor(color)) g->SetString(name, ValidColor(color) ? color : "blue");
        store_.Save();
        for (int id : valid) ById(id)->group = name;
        // keep the group's tabs side by side, in their current order (pinned first)
        std::stable_sort(tabs_.begin(), tabs_.end(), [&](const Tab& a, const Tab& b) {
          if (a.pinned != b.pinned) return a.pinned > b.pinned;
          return false;
        });
        std::vector<Tab> grouped, rest;
        size_t firstPos = tabs_.size();
        for (size_t i = 0; i < tabs_.size(); ++i) { if (tabs_[i].group == name) { grouped.push_back(tabs_[i]); firstPos = std::min(firstPos, rest.size()); } else rest.push_back(tabs_[i]); }
        if (!grouped.empty()) { rest.insert(rest.begin() + static_cast<long>(std::min(firstPos, rest.size())), grouped.begin(), grouped.end()); tabs_ = rest; }
      }
      PushState();
    }
    else if (act == "newWindow") { if (valid.size() >= tabs_.size()) return fail(400, "leave at least one tab in this window"); std::vector<std::string> urls; for (int id : valid) { Tab* x = ById(id); if (x && x->internal.empty() && !x->priv && IsWebUrl(x->url)) urls.push_back(x->url); } NewWindow(urls.empty() ? "" : urls[0]); for (int id : valid) CloseTab(id); }
    else if (act == "copyUrls" || act == "copyMarkdown" || act == "copyJson") {
      std::string text;
      CefRefPtr<CefListValue> arr = CefListValue::Create();
      for (auto& x : tabs_) {
        if (!sel(x.id) || (x.priv && !SettingBool("copy_tabs_include_incognito")) || !IsWebUrl(x.url)) continue;
        if (act == "copyUrls") text += x.url + "\n";
        else if (act == "copyMarkdown") text += SettingBool("markdown_export_include_titles") ? "- [" + x.title + "](" + x.url + ")\n" : "- <" + x.url + ">\n";
        else { CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create(); d->SetString("title", x.title); d->SetString("url", x.url); arr->SetDictionary(arr->GetSize(), d); }
      }
      if (act == "copyJson") { CefRefPtr<CefValue> av = CefValue::Create(); av->SetList(arr); text = Json(av); }
      out = "{\"text\":" + JsonEscape(text) + "}";
    }
    else if (act == "sortTitle" || act == "sortUrl" || act == "reverse") {
      // sorts only the selected tabs among their own positions (the others stay where they are)
      std::vector<size_t> pos; std::vector<Tab> picked;
      for (size_t i = 0; i < tabs_.size(); ++i) if (sel(tabs_[i].id) && !tabs_[i].pinned) { pos.push_back(i); picked.push_back(tabs_[i]); }
      if (act == "reverse") std::reverse(picked.begin(), picked.end());
      else { const bool ign = SettingBool("tab_sort_ignores_prefix_icons"); auto key = [&](const std::string& s) { size_t i = 0; if (ign) while (i < s.size() && (static_cast<unsigned char>(s[i]) >= 0x80 || !std::isalnum(static_cast<unsigned char>(s[i])))) ++i; std::string o = s.substr(i); for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return o; }; std::stable_sort(picked.begin(), picked.end(), [&](const Tab& a, const Tab& b) { return act == "sortTitle" ? key(a.title) < key(b.title) : a.url < b.url; }); }
      for (size_t i = 0; i < pos.size(); ++i) tabs_[pos[i]] = picked[i];
      PushState();
    }
    else return fail(400, "unknown bulk action");
    return ok(out);
  }

  // ---------- extensions (shell_ext.cc) ----------
  if (cmd.rfind("ext", 0) == 0 && HandleExtCommand(cmd, m, cb)) return true;

  // ---------- WireGuard VPN ----------
  if (cmd == "vpnCheck") return ok(WgCheckJson(Str(m, "conf")));
  if (cmd == "vpnConnect" || cmd == "vpnDisconnect" || cmd == "vpnStatus") {
    const std::string os = OsName(), dir = data_dir_ + "/vpn", conf_path = dir + "/spsvpn.conf";
    if (cmd == "vpnConnect") {
      const std::string conf = SettingStr("vpn_conf");
      if (WgCheckJson(conf).find("\"ok\":true") == std::string::npos) return ok(Msg("Save a valid WireGuard config first (Check config).", false));
      std::string rendered;
      if (!WgRender(conf, SettingBool("vpn_kill_switch"), os, &rendered)) return ok(Msg("The config was refused.", false));
      std::error_code ec;
      fs::create_directories(dir, ec);
      { std::ofstream f(conf_path, std::ios::binary | std::ios::trunc); f << rendered; }
      platform::RestrictToOwner(conf_path);
      const std::string cmdjson = WgCommandJson("up", os, conf_path, WireGuardExe());
      const auto argv = sandbox::ParseJsonStrings(cmdjson);
      std::thread([r, argv, conf_path, os] {
        std::string out;
        const int code = platform::RunProcess(argv, os == "windows", &out, 90000);
        if (code == 0) r.ok(Msg("VPN tunnel is up. All traffic of this computer now goes through WireGuard."));
        else if (code == -1) r.ok(Msg("Could not start WireGuard. Is it installed (wireguard.com/install)? " + out.substr(0, 300), false));
        else r.ok(Msg("WireGuard reported an error (code " + std::to_string(code) + "): " + out.substr(0, 400), false));
      }).detach();
      return true;
    }
    if (cmd == "vpnDisconnect") {
      const auto argv = sandbox::ParseJsonStrings(WgCommandJson("down", os, conf_path, WireGuardExe()));
      std::thread([r, argv, conf_path, os] {
        std::string out;
        const int code = platform::RunProcess(argv, os == "windows", &out, 60000);
        std::error_code ec;
        if (code == 0) { fs::remove(conf_path, ec); r.ok(Msg("VPN tunnel is down.")); }
        else r.ok(Msg("Could not stop the tunnel (code " + std::to_string(code) + "): " + out.substr(0, 300), false));
      }).detach();
      return true;
    }
    std::vector<std::string> argv;
    if (os == "windows") argv = {"sc", "query", "WireGuardTunnel$spsvpn"};
    else if (os == "macos") argv = {"ifconfig"};
    else argv = {"ip", "link", "show", "spsvpn"};
    std::thread([r, argv, os] {
      std::string out;
      const int code = platform::RunProcess(argv, false, &out, 8000);
      bool up = false;
      if (os == "windows") up = out.find("RUNNING") != std::string::npos;
      else if (os == "macos") up = out.find("utun") != std::string::npos && out.find("inet ") != std::string::npos;
      else up = code == 0;
      r.ok(Msg(up ? "The tunnel looks active." : "No active SPS tunnel found."));
    }).detach();
    return true;
  }

  // ---------- encrypted folder sync ----------
  if (cmd == "syncUpload" || cmd == "syncDownload") {
    const std::string folder = SettingStr("sync_folder"), pass = Str(m, "passphrase");
    if (SettingStr("sync_mode") != "folder") return ok(Msg("Set \"Sync mode\" to folder in Settings > Sync and extensions.", false));
    if (folder.empty() || !fs::is_directory(folder)) return ok(Msg("Choose an existing sync folder in Settings > Sync and extensions.", false));
    if (pass.size() < 8) return ok(Msg("The passphrase needs at least 8 characters.", false));
    sync_pass_ = pass;
    const std::string file = folder + "/sps-sync.enc";
    const std::string what = SettingStr("local_sync_what");
    auto wants = [&](const char* part) { return what.empty() || what.find(part) != std::string::npos; };
    if (cmd == "syncUpload") {
      CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
      d->SetString("format", "sps-sync-1");
      d->SetDouble("ts", static_cast<double>(NowMs()));
      if (wants("bookmarks")) { CefRefPtr<CefValue> b = store_.Get("bookmarks"); if (b) d->SetValue("bookmarks", b->Copy()); d->SetDictionary("groups", store_.Dict("groups")->Copy(false)); }
      if (wants("history")) { CefRefPtr<CefValue> h = store_.Get("history"); if (h) d->SetValue("history", h->Copy()); }
      if (wants("settings")) {
        CefRefPtr<CefDictionaryValue> s = store_.Dict("settings")->Copy(false);
        for (const char* k : {"vpn_conf", "sync_folder", "ai_url", "ai_model", "proxy_server", "safe_player_pin"}) s->Remove(k);  // machine-specific or secret
        d->SetDictionary("settings", s);
        d->SetDictionary("site_rules", store_.Dict("site_rules")->Copy(false));
      }
      if (wants("passwords")) {
        // The sync file is encrypted with the sync passphrase. The passwords travel inside it as entries; the receiving PC seals them with its own key.
        if (!VaultOpen(true)) return ok(Msg("Passwords can only be synced while the password manager is unlocked. Unlock it first, or untick Passwords.", false));
        d->SetList("vault_entries", vault_->Copy());
      }
      std::string blob;
      if (!VaultEncrypt(pass, JsonDict(d), &blob)) return ok(Msg("Encryption failed.", false));
      const std::string tmp = file + ".tmp";
      { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << blob; if (!f) return ok(Msg("Could not write to the folder.", false)); }
      std::error_code ec;
      fs::rename(tmp, file, ec);
      if (ec) return ok(Msg("Could not finish writing: " + ec.message(), false));
      return ok(Msg("Uploaded " + std::to_string(blob.size() / 1024) + " KB (encrypted) to " + file));
    }
    std::string blob = ReadFile(file, 64u << 20), plain;
    if (blob.empty()) return ok(Msg("No sync file in that folder yet.", false));
    if (!VaultDecrypt(pass, blob, &plain)) return ok(Msg("Wrong passphrase, or the file is damaged.", false));
    { mj::Value q; if (mj::Parse(plain, &q) && q.t == mj::Value::kStr) plain = q.s; }   // the Rust side returns a quoted JSON string
    CefRefPtr<CefValue> pv = CefParseJSON(plain, JSON_PARSER_RFC);
    if (!pv || pv->GetType() != VTYPE_DICTIONARY || Str(pv->GetDictionary(), "format") != "sps-sync-1") return ok(Msg("The sync file has an unknown format.", false));
    CefRefPtr<CefDictionaryValue> in = pv->GetDictionary();
    int nb = 0, nh = 0, ns = 0;
    auto merge_list = [&](const char* key, bool by_ts, int* added) {
      if (!in->HasKey(key) || in->GetType(key) != VTYPE_LIST) return;
      CefRefPtr<CefValue> cur = store_.Get(key);
      CefRefPtr<CefListValue> list = cur && cur->GetType() == VTYPE_LIST ? cur->GetList()->Copy() : CefListValue::Create();
      CefRefPtr<CefListValue> src = in->GetList(key);
      for (size_t i = 0; i < src->GetSize() && i < 20000; ++i) {
        if (src->GetType(i) != VTYPE_DICTIONARY) continue;
        CefRefPtr<CefDictionaryValue> e = src->GetDictionary(i);
        const std::string url = e->GetString("url");
        if (!IsWebUrl(url)) continue;
        bool had = false;
        for (size_t j = 0; j < list->GetSize(); ++j) { auto x = list->GetDictionary(j); if (x->GetString("url") == url && (!by_ts || x->GetDouble("ts") == e->GetDouble("ts"))) { had = true; break; } }
        if (!had) { list->SetDictionary(list->GetSize(), e->Copy(false)); ++*added; }
      }
      if (by_ts) while (list->GetSize() > 1000) list->Remove(0);
      CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(list); store_.Set(key, nv);
    };
    if (wants("bookmarks")) merge_list("bookmarks", false, &nb);
    if (wants("history")) merge_list("history", true, &nh);
    if (wants("settings") && in->HasKey("settings") && in->GetType("settings") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> src = in->GetDictionary("settings"), dst = store_.Dict("settings");
      CefDictionaryValue::KeyList keys;
      src->GetKeys(keys);
      for (auto& k : keys) {
        const SettingDef* def = nullptr;
        for (int i = 0; i < kSettingDefCount; ++i) if (k == kSettingDefs[i].key) def = &kSettingDefs[i];
        if (!def || k == "vpn_conf" || k == "sync_folder" || k == "sync_mode" || k == "safe_player_pin" || (k == "safe_player_on" && SafePlayerLocked()) || k.ToString().rfind("sandbox_", 0) == 0) continue;  // security-critical keys are never overwritten by a sync file
        CefRefPtr<CefValue> x = src->GetValue(k);
        const bool okType = (def->type == kBool && x->GetType() == VTYPE_BOOL) || ((def->type == kInt || def->type == kNum) && (x->GetType() == VTYPE_INT || x->GetType() == VTYPE_DOUBLE)) ||
                            (def->type == kStr && x->GetType() == VTYPE_STRING) || (def->type == kJson && (x->GetType() == VTYPE_DICTIONARY || x->GetType() == VTYPE_LIST));
        if (okType) { dst->SetValue(k, x->Copy()); ++ns; }
      }
      if (in->HasKey("site_rules") && in->GetType("site_rules") == VTYPE_DICTIONARY) {
        CefRefPtr<CefDictionaryValue> sr = in->GetDictionary("site_rules"), cur = store_.Dict("site_rules");
        CefDictionaryValue::KeyList hs;
        sr->GetKeys(hs);
        for (auto& h : hs) if (!cur->HasKey(h) && sr->GetType(h) == VTYPE_DICTIONARY) cur->SetDictionary(h, sr->GetDictionary(h)->Copy(false));
      }
    }
    int np = 0;
    bool pw_skipped = false;
    if (wants("passwords") && in->HasKey("vault_entries") && in->GetType("vault_entries") == VTYPE_LIST) {
      if (!VaultOpen(true)) pw_skipped = true;
      else {
        CefRefPtr<CefListValue> src = in->GetList("vault_entries");
        for (size_t i = 0; i < src->GetSize() && i < 20000; ++i) {
          if (src->GetType(i) != VTYPE_DICTIONARY) continue;
          CefRefPtr<CefDictionaryValue> e = src->GetDictionary(i);
          const std::string host = e->GetString("host"), user = e->GetString("user"), vpass = e->GetString("pass");
          if (host.empty() || vpass.empty() || host.size() > 256 || user.size() > 256 || vpass.size() > 256) continue;
          bool had = false;
          for (size_t j = 0; j < vault_->GetSize() && !had; ++j) { auto x = vault_->GetDictionary(j); had = x->GetString("host") == host && x->GetString("user") == user; }
          if (had) continue;
          CefRefPtr<CefDictionaryValue> n = CefDictionaryValue::Create();
          n->SetString("host", host); n->SetString("user", user); n->SetString("pass", pass); n->SetDouble("ts", e->GetDouble("ts"));
          vault_->SetDictionary(vault_->GetSize(), n);
          ++np;
        }
        if (np) VaultSave();
      }
    }
    store_.Save();
    OnSettingChanged("");
    return ok(Msg("Merged: " + std::to_string(nb) + " new bookmark(s), " + std::to_string(nh) + " history entr" + (nh == 1 ? "y" : "ies") + ", " + std::to_string(ns) + " setting(s)" + (wants("passwords") ? ", " + std::to_string(np) + " password(s)" : "") + "." + (pw_skipped ? " Passwords were skipped: unlock the password manager and sync again." : "")));
  }

  // ---------- Chrome-style printing ----------
  if (cmd == "printInfo") {
    Tab* src = ById(print_source_);
    CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
    d->SetString("title", src ? src->title : "");
    d->SetString("url", src ? src->url : "");
    d->SetBool("ok", src && IsWebUrl(src->url));
    d->SetString("area", print_area_);
    d->SetString("os", OsName());
    d->SetString("paper", SettingStr("print_default_paper"));
    d->SetString("margins", SettingStr("print_default_margins"));
    d->SetInt("scale", static_cast<int>(SettingNum("print_scale")));
    d->SetBool("landscape", SettingBool("print_landscape"));
    d->SetBool("background", SettingBool("print_background"));
    d->SetBool("headers", SettingBool("print_headers"));
    d->SetString("downloads", DownloadsDir());
    return ok(JsonDict(d));
  }
  if (cmd == "printers") {
    const std::string os = OsName();
    std::thread([r, os] {
      std::string out;
      std::string res = "{\"list\":[";
      bool first = true;
      auto push_line = [&](std::string line) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t s = 0; while (s < line.size() && (line[s] == ' ' || line[s] == '\t')) ++s;
        if (s > 0) line = line.substr(s);
        if (!line.empty() && line.size() < 120) {
          res += (first ? "" : ",") + JsonEscape(line);
          first = false;
        }
      };
      if (os == "windows") {
        if (platform::RunProcess({"powershell.exe", "-NoProfile", "-NonInteractive", "-Command", "Get-Printer | Select-Object -ExpandProperty Name"}, false, &out, 7000) == 0) {
          std::stringstream ss(out);
          std::string line;
          while (std::getline(ss, line)) push_line(line);
        }
      } else {
        if (platform::RunProcess({"lpstat", "-e"}, false, &out, 5000) == 0) {
          std::stringstream ss(out);
          std::string line;
          while (std::getline(ss, line)) push_line(line);
        }
      }
      r.ok(res + "]}");
    }).detach();
    return true;
  }
  if (cmd == "printPreview" || cmd == "printSave" || cmd == "printDevice") {
    Tab* src = ById(print_source_);
    auto b = BrowserOf(src);
    if (!src || !b || !IsWebUrl(src->url)) return ok(Msg("The page to print is not open any more.", false));
    CefPdfPrintSettings ps;
    const bool landscape = m->GetBool("landscape");
    ps.landscape = landscape;
    ps.print_background = m->GetBool("background");
    const double scale = std::max(10.0, std::min(200.0, m->HasKey("scale") ? m->GetDouble("scale") : 100.0)) / 100.0;
    ps.scale = scale;
    struct Paper { const char* n; double w, h; };
    static const Paper papers[] = {{"A3", 11.69, 16.54}, {"A4", 8.27, 11.69}, {"A5", 5.83, 8.27}, {"Letter", 8.5, 11}, {"Legal", 8.5, 14}, {"Tabloid", 11, 17}};
    double pw = 8.27, ph = 11.69;
    const std::string paper = Str(m, "paper");
    for (const Paper& p : papers) if (paper == p.n) { pw = p.w; ph = p.h; }
    if (paper == "custom") { pw = std::max(2.0, std::min(60.0, m->GetDouble("paper_w"))); ph = std::max(2.0, std::min(60.0, m->GetDouble("paper_h"))); }
    // a selected area prints on a page of exactly that size
    double ax = 0, ay = 0, aw = 0, ah = 0;
    const bool use_area = m->GetBool("use_area") && !print_area_.empty() && std::sscanf(print_area_.c_str(), "%lf,%lf,%lf,%lf", &ax, &ay, &aw, &ah) == 4 && aw > 4 && ah > 4;
    if (use_area) { pw = aw / 96.0 * scale; ph = ah / 96.0 * scale; ps.landscape = false; }
    ps.paper_width = pw;
    ps.paper_height = ph;
    const std::string mt = Str(m, "margins");
    if (use_area || mt == "none") ps.margin_type = PDF_PRINT_MARGIN_NONE;
    else if (mt == "minimum") { ps.margin_type = PDF_PRINT_MARGIN_CUSTOM; ps.margin_top = ps.margin_bottom = ps.margin_left = ps.margin_right = 0.12; }
    else if (mt == "custom") {
      ps.margin_type = PDF_PRINT_MARGIN_CUSTOM;
      auto mm = [&](const char* k) { return std::max(0.0, std::min(4.0, m->HasKey(k) ? m->GetDouble(k) : 0.4)); };
      ps.margin_top = mm("mt"); ps.margin_bottom = mm("mb"); ps.margin_left = mm("ml"); ps.margin_right = mm("mr");
    } else ps.margin_type = PDF_PRINT_MARGIN_DEFAULT;
    const std::string pages = Str(m, "pages");
    bool pages_ok = true;
    for (char c : pages) if (!(std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == ',' || c == ' ')) pages_ok = false;
    if (!pages_ok || pages.size() > 80) return ok(Msg("Pages: use numbers like 1-3, 5", false));
    if (!pages.empty() && !use_area) CefString(&ps.page_ranges) = pages;
    if (m->GetBool("headers") && !use_area) {
      ps.display_header_footer = true;
      CefString(&ps.header_template) = "<div style='font-size:9px;width:100%;margin:0 0.4in;display:flex;justify-content:space-between'><span class='date'></span><span class='title'></span></div>";
      CefString(&ps.footer_template) = "<div style='font-size:9px;width:100%;margin:0 0.4in;display:flex;justify-content:space-between'><span class='url'></span><span><span class='pageNumber'></span>/<span class='totalPages'></span></span></div>";
    }
    std::error_code ec;
    const std::string dir = data_dir_ + "/print";
    fs::create_directories(dir, ec);
    std::string path;
    if (cmd == "printSave") {
      std::string name = SafeFile(Str(m, "name").empty() ? src->title : Str(m, "name"));
      {
        std::string tail = name.size() >= 4 ? name.substr(name.size() - 4) : name;
        for (auto& c : tail) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (tail != ".pdf") name += ".pdf";
      }
      std::string folder = Str(m, "folder");
      if (folder.empty() || !fs::is_directory(folder, ec)) folder = DownloadsDir();
      path = folder + "/" + name;
      for (int i = 1; fs::exists(path, ec) && i < 500; ++i) path = folder + "/" + name.substr(0, name.size() - 4) + " (" + std::to_string(i) + ").pdf";
    } else path = dir + (cmd == "printPreview" ? "/preview-" : "/job-") + std::to_string(NowMs()) + ".pdf";
    // old previews are deleted so the folder does not grow
    if (cmd == "printPreview") for (auto& e : fs::directory_iterator(dir, ec)) if (e.path().filename().string().rfind("preview-", 0) == 0) fs::remove(e.path(), ec);
    const std::string printer = Str(m, "printer");
    for (char c : printer) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.' || c == ' ')) return ok(Msg("Invalid printer name.", false));
    const int copies = std::max(1, std::min(99, m->HasKey("copies") ? m->GetInt("copies") : 1));
    const bool duplex = m->GetBool("duplex");
    const bool color = m->HasKey("color") ? m->GetBool("color") : true;
    CefRefPtr<CefFrame> fr = b->GetMainFrame();
    auto apply_area_js = [&]() {
      if (!use_area || !fr) return;
      char js[768];
      std::snprintf(js, sizeof js,
        "(function(){var old=document.getElementById('__sps_area');if(old)old.remove();"
        "var s=document.createElement('style');s.id='__sps_area';"
        "s.textContent='@media print,screen{html,body{margin:0!important;padding:0!important;overflow:hidden!important}"
        "html{position:relative!important;width:%.0fpx!important;height:%.0fpx!important}"
        "body{position:absolute!important;left:-%.0fpx!important;top:-%.0fpx!important;transform:none!important}}"
        "@page{size:%.0fpx %.0fpx;margin:0}';"
        "(document.head||document.documentElement).appendChild(s);})();",
        aw, ah, ax, ay, aw, ah);
      fr->ExecuteJavaScript(js, "", 0);
    };
    auto remove_area_js = [](CefRefPtr<CefFrame> f) {
      if (f) f->ExecuteJavaScript("var s=document.getElementById('__sps_area');if(s)s.remove();", "", 0);
    };
    // On Windows, printDevice prints DIRECTLY through Chromium's native print pipeline
    // instead of opening the PDF in an external viewer first.
    if (cmd == "printDevice" && sandbox::OsName() == "windows") {
      if (use_area) {
        apply_area_js();
        CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<CefBrowser> br, CefRefPtr<CefFrame> f) {
          if (br && br->GetHost()) br->GetHost()->Print();
          CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<CefFrame> ff) {
            if (ff) ff->ExecuteJavaScript("var s=document.getElementById('__sps_area');if(s)s.remove();", "", 0);
          }, f), 4000);
        }, b, fr), 150);
      } else {
        b->GetHost()->Print();
      }
      return ok(Msg("Opening printer dialog to print directly."));
    }
    struct Done : CefPdfPrintCallback {
      Done(Reply rr, std::string c, std::string pth, CefRefPtr<Shell> s, std::string printer, int copies, bool duplex, bool color, std::string ptitle, CefRefPtr<CefFrame> f, bool area)
          : r(rr), cmd(std::move(c)), path(std::move(pth)), shell(s), printer(std::move(printer)), copies(copies), duplex(duplex), color(color), title(std::move(ptitle)), frame(f), had_area(area) {}
      void OnPdfPrintFinished(const CefString&, bool good) override {
        if (had_area && frame) {
          frame->ExecuteJavaScript("var s=document.getElementById('__sps_area');if(s)s.remove();", "", 0);
        }
        if (!good) { r.ok(Msg("The page could not be turned into a PDF.", false)); return; }
        if (cmd == "printSave") { shell->Toast("Saved " + path); r.ok("{\"ok\":true,\"path\":" + JsonEscape(path) + "}"); return; }
        if (cmd == "printPreview") { r.ok("{\"ok\":true,\"url\":" + JsonEscape(platform::FileUrl(path)) + "}"); return; }
        // CUPS (Linux/macOS): send directly to the chosen printer with copies, duplex and colour options.
        std::vector<std::string> argv = {"lp"};
        if (!printer.empty()) { argv.push_back("-d"); argv.push_back(printer); }
        argv.push_back("-n"); argv.push_back(std::to_string(copies));
        argv.push_back("-o"); argv.push_back(duplex ? "sides=two-sided-long-edge" : "sides=one-sided");
        argv.push_back("-o"); argv.push_back(color ? "print-color-mode=color" : "print-color-mode=monochrome");
        argv.push_back("-t"); argv.push_back(title.substr(0, 60));
        argv.push_back("--"); argv.push_back(path);
        Reply rr = r; std::string pth = path;
        std::thread([rr, argv, pth] { std::string out; const int code = platform::RunProcess(argv, false, &out, 30000); std::error_code e; if (code == 0) rr.ok(Msg("Sent to the printer. " + out.substr(0, 120))); else rr.ok(Msg("Printing failed: " + out.substr(0, 200), false)); (void)pth; (void)e; }).detach();
      }
      Reply r; std::string cmd, path; CefRefPtr<Shell> shell; std::string printer; int copies; bool duplex, color; std::string title; CefRefPtr<CefFrame> frame; bool had_area;
      IMPLEMENT_REFCOUNTING(Done);
    };
    if (use_area) {
      apply_area_js();
      // Wait briefly so the renderer applies the #__sps_area crop stylesheet before PrintToPDF snapshots the page.
      CefRefPtr<CefPdfPrintCallback> cb_done = new Done(r, cmd, path, this, printer, copies, duplex, color, src->title, fr, true);
      CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<CefBrowser> br, std::string pth, CefPdfPrintSettings s, CefRefPtr<CefPdfPrintCallback> cb, CefRefPtr<CefFrame> f) {
        if (br && br->GetHost()) br->GetHost()->PrintToPDF(pth, s, cb);
        else { if (f) f->ExecuteJavaScript("var s=document.getElementById('__sps_area');if(s)s.remove();", "", 0); }
      }, b, path, ps, cb_done, fr), 150);
    } else {
      b->GetHost()->PrintToPDF(path, ps, new Done(r, cmd, path, this, printer, copies, duplex, color, src->title, fr, false));
    }
    (void)remove_area_js;
    return true;
  }
  if (cmd == "printSystem") {  // the operating system's own print dialog (copies, duplex, colour, any installed printer)
    if (auto b = BrowserOf(ById(print_source_))) b->GetHost()->Print();
    return ok();
  }
  if (cmd == "printArea") {  // choose a rectangle on the page, then the print page opens with it
    Tab* t = (active && active->internal == "print" && print_source_ > 0) ? ById(print_source_) : active;
    if (!t || !IsWebUrl(t->url)) return ok(Msg("Open a web page first.", false));
    print_source_ = t->id;
    if (active && active->internal == "print") ActivateTab(t->id);
    if (auto b = BrowserOf(t)) {
      b->GetHost()->SetFocus(true);
      b->GetMainFrame()->ExecuteJavaScript(kAreaPicker, "sps://area.js", 0);
    }
    return ok();
  }
  if (cmd == "printClose") {
    for (auto& t : tabs_) if (t.internal == "print") { const int src = print_source_; CloseTab(t.id); if (ById(src)) ActivateTab(src); break; }
    print_area_.clear();
    return ok();
  }
  return false;
}

void Shell::OpenPrintTab() {
  Tab* t = Active();
  if (!t || t->internal == "print") return;
  if (!IsWebUrl(t->url)) { Toast("Only web pages can be printed."); return; }
  print_source_ = t->id;
  if (!print_area_pending_) print_area_.clear();
  print_area_pending_ = false;
  OpenTab(ui_prefix_ + "print.html", true, false);
}

}  // namespace sps
