// Window layout and tab behaviour: side bar (vertical tabs, bookmarks), status bar, focus mode, full screen, split view, zoom,
// close confirmations, duplicate tabs, links opened from text.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "include/base/cef_callback.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "shell.h"

namespace sps {

bool Shell::IsActiveBrowser(CefRefPtr<CefBrowser> b) {
  Tab* t = ByBrowser(b);
  return t && t->id == active_;
}

void Shell::SetAudible(CefRefPtr<CefBrowser> b, bool on) {
  Tab* t = ByBrowser(b);
  if (!t || t->audible == on) return;
  t->audible = on;
  PushState();
}

void Shell::AddContentView(CefRefPtr<CefBrowserView> v) {
  content_->AddChildView(v);
  if (content_layout_) content_layout_->SetFlexForView(v, 1);   // two visible views (split view) share the width
}

int Shell::SideExpandedWidth() const {
  if (gone_) return 230;
  const double w = const_cast<Shell*>(this)->SettingNum("sidebar_width");
  return static_cast<int>(std::max(160.0, std::min(600.0, w > 0 ? w : 230.0)));
}
int Shell::SideWidth() const {
  if (gone_) return 54;
  if (const_cast<Shell*>(this)->SettingBool("vertical_tabs") && !vert_pinned_ && !sidebar_open_) return 54;
  return SideExpandedWidth();
}

// One place decides what is visible.  Called after any change of: settings, full screen, focus mode, panel, split view.
void Shell::ApplyLayout() {
  if (!root_ || !chrome_view_) return;
  const bool focus = SettingBool("focus_mode");
  const bool fs = window_ && window_->IsFullscreen();
  const bool hide_chrome = focus || html_fs_ || app_mode_ || (fs && SettingBool("immersive_fullscreen"));
  const bool side = !hide_chrome && SettingBool("sidebar_visible") && (SettingBool("vertical_tabs") || sidebar_open_);
  chrome_view_->SetVisible(!hide_chrome);
  if (side_view_) { side_view_->SetVisible(side); if (side) side_view_->InvalidateLayout(); }
  if (status_view_) status_view_->SetVisible(!hide_chrome && SettingBool("show_status_bar"));
  if (devtools_panel_) devtools_panel_->SetVisible(devtools_view_ != nullptr && !focus && !html_fs_ && !app_mode_);
  if (panel_view_) panel_view_->SetVisible(panel_open_ && !focus && !html_fs_ && !app_mode_);
  if (wp_panel_) wp_panel_->SetVisible(wp_open_ && !focus && !html_fs_ && !app_mode_);
  else if (wp_view_) wp_view_->SetVisible(wp_open_ && !focus && !html_fs_ && !app_mode_);
  if (split_id_ && !SettingBool("split_view_enabled")) split_id_ = 0;
  for (auto& x : tabs_) if (x.view) x.view->SetVisible(x.id == active_ || (split_id_ && x.id == split_id_));
  if (hide_chrome && overlay_open_) HideOverlay(true);
  if (body_) { body_->InvalidateLayout(); body_->Layout(); }
  root_->InvalidateLayout();
  root_->Layout();
  if (content_) content_->Layout();
  if (overlay_open_) ResizeOverlay(ov_w_, ov_h_);
  if (!side || vert_pinned_ || !SettingBool("vertical_tabs")) ShowSideFlyout(false);
  else if (side_fly_open_) ResizeSideFlyout();
  PushState();
}

void Shell::ToggleFocusMode() {
  store_.Dict("settings")->SetBool("focus_mode", !SettingBool("focus_mode"));
  store_.Save();
  ApplyLayout();
  if (SettingBool("focus_mode")) Notice("Focus mode", "Press Ctrl+Shift+F to bring the toolbar back.", false);
}

void Shell::OnHtmlFullscreen(CefRefPtr<CefBrowser> b, bool on) {
  if (!ByBrowser(b)) return;
  html_fs_ = on;
  if (window_ && window_->IsFullscreen() != on) window_->SetFullscreen(on);
  ApplyLayout();
}

void Shell::OnLinkHover(const std::string& text) {
  if (status_view_ && SettingBool("show_status_bar")) EmitTo(status_view_, "link", JsonEscape(text.size() > 600 ? text.substr(0, 600) : text));
}

void Shell::SetSplit(int id) {
  if (!SettingBool("split_view_enabled")) { Notice("Split view is off", "Turn on 'Split view' in Settings, Appearance.", false); return; }
  Tab* t = ById(id);
  split_id_ = (t && id != active_ && t->view && !t->sleeping && t->internal.empty()) ? id : 0;
  ApplyLayout();
}

// Closing a tab that holds typed-in form text asks first (confirm_on_form_close).
void Shell::RequestCloseTab(int id, bool force) {
  Tab* t = ById(id);
  if (!t) return;
  if (!force && t->dirty && SettingBool("confirm_on_form_close")) {
    pending_close_id_ = id;
    EmitBar("closeform", "closeform", "This page has text you typed that was not sent. Close it anyway?", {"Close", "Keep"});
    return;
  }
  CloseTab(id);
}

// ----- zoom -----
static double Level(double factor) { return std::log(std::max(0.25, std::min(5.0, factor))) / std::log(1.2); }
double Shell::DefaultZoomLevel() { return Level(SettingNum("zoom_factor") > 0 ? SettingNum("zoom_factor") : 1.0); }

// Order: what you set with the zoom keys on this site, then the factor listed in per_site_zoom, then the default zoom_factor.
double Shell::ZoomFor(const std::string& host, bool priv) {
  CefRefPtr<CefDictionaryValue> zd = store_.Dict("zoom");
  if (!priv && zd->HasKey(host) && zd->GetType(host) == VTYPE_DOUBLE) return zd->GetDouble(host);
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  if (st->HasKey("per_site_zoom") && st->GetType("per_site_zoom") == VTYPE_DICTIONARY) {
    CefRefPtr<CefDictionaryValue> pz = st->GetDictionary("per_site_zoom");
    std::string h = host;
    while (!h.empty()) {   // example.com also matches www.example.com
      if (pz->HasKey(h) && (pz->GetType(h) == VTYPE_DOUBLE || pz->GetType(h) == VTYPE_INT)) return Level(pz->GetType(h) == VTYPE_INT ? pz->GetInt(h) : pz->GetDouble(h));
      const size_t dot = h.find('.');
      if (dot == std::string::npos) break;
      h = h.substr(dot + 1);
    }
  }
  return DefaultZoomLevel();
}

// Sort key: lower case; with tab_sort_ignores_prefix_icons the leading emoji, symbols and spaces are skipped.
// tab_grouping_auto: tabs of the same site end up in one group named after the site (only when the tabs have no group of their own).
void Shell::AutoGroup(Tab* t) {
  if (!SettingBool("tab_grouping_auto") || !SettingBool("enable_tab_groups") || t->priv || !t->group.empty() || !t->internal.empty() || t->url.empty()) return;
  auto host = [](const std::string& u) { size_t a = u.find("://"); if (a == std::string::npos) return std::string(); a += 3; size_t e = u.find_first_of("/?#:", a); std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a); if (h.rfind("www.", 0) == 0) h = h.substr(4); return h; };
  const std::string h = host(t->url);
  if (h.empty() || h.find('.') == std::string::npos) return;
  std::vector<Tab*> mates;
  for (auto& x : tabs_) if (&x != t && !x.priv && x.internal.empty() && !x.url.empty() && (x.group.empty() || x.group == "") && SameSite(host(x.url), h)) mates.push_back(&x);
  if (mates.empty()) return;
  std::vector<std::string> parts;
  { std::string cur; for (char c : h + ".") { if (c == '.') { parts.push_back(cur); cur.clear(); } else cur.push_back(c); } }
  std::string name = parts.size() >= 2 ? parts[parts.size() - 2] : parts[0];
  if (parts.size() >= 3 && parts[parts.size() - 2].size() <= 3 && parts[parts.size() - 1].size() == 2) name = parts[parts.size() - 3];   // example.co.uk
  if (name.empty()) return;
  name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
  CefRefPtr<CefDictionaryValue> g = store_.Dict("groups");
  if (!g->HasKey(name)) { static const char* colors[] = {"blue", "red", "green", "yellow", "purple", "pink", "cyan", "orange"}; g->SetString(name, colors[g->GetSize() % 8]); store_.Save(); }
  t->group = name;
  for (Tab* x : mates) x->group = name;
  PushState();
}

static std::string TitleKey(const std::string& s, bool ignore_prefix) {
  size_t i = 0;
  if (ignore_prefix) while (i < s.size() && (static_cast<unsigned char>(s[i]) >= 0x80 || !std::isalnum(static_cast<unsigned char>(s[i])))) ++i;
  std::string o = s.substr(i);
  for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return o;
}

bool Shell::HandleUiCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& body = "{}") { cb->Success(body); return true; };
  if (cmd == "focusMode") { ToggleFocusMode(); return ok(); }
  if (cmd == "sidebarToggle") { sidebar_open_ = !sidebar_open_; ApplyLayout(); return ok(); }
  if (cmd == "sideHover") { ShowSideFlyout(m->HasKey("on") && m->GetBool("on")); return ok(); }
  if (cmd == "sidePin") { vert_pinned_ = !vert_pinned_; if (vert_pinned_) ShowSideFlyout(false); ApplyLayout(); return ok(); }
  if (cmd == "splitView") { SetSplit(m->GetType("id") == VTYPE_INT ? m->GetInt("id") : 0); return ok(); }
  if (cmd == "closeDuplicates") {   // same address twice: keep one (the active one when close_duplicate_keep_active is on)
    std::map<std::string, std::vector<int>> by;
    for (auto& t : tabs_) if (t.internal.empty() && !t.priv && !t.url.empty() && !t.pinned) by[t.url].push_back(t.id);
    std::vector<int> kill;
    for (auto& kv : by) {
      if (kv.second.size() < 2) continue;
      int keep = kv.second.front();
      if (SettingBool("close_duplicate_keep_active")) for (int id : kv.second) if (id == active_) keep = id;
      for (int id : kv.second) if (id != keep) kill.push_back(id);
    }
    for (int id : kill) CloseTab(id);
    Notice(kill.empty() ? "No duplicate tabs" : "Closed " + std::to_string(kill.size()) + " duplicate tab" + (kill.size() == 1 ? "" : "s"), "", false);
    return ok("{\"closed\":" + std::to_string(kill.size()) + "}");
  }
  if (cmd == "sortTabs") {   // whole window, by title; pinned tabs stay first
    const bool ignore = SettingBool("tab_sort_ignores_prefix_icons");
    std::stable_sort(tabs_.begin(), tabs_.end(), [&](const Tab& a, const Tab& b) {
      if (a.pinned != b.pinned) return a.pinned > b.pinned;
      return TitleKey(a.title, ignore) < TitleKey(b.title, ignore);
    });
    PushState();
    return ok();
  }
  if (cmd == "reloadAll") {   // bulk_reload_skips_about_pages: our own pages and about: pages are left alone
    int n = 0;
    for (auto& t : tabs_) {
      if (!t.view || t.sleeping) continue;
      if (SettingBool("bulk_reload_skips_about_pages") && (!t.internal.empty() || t.url.rfind("about:", 0) == 0 || t.url.rfind("chrome:", 0) == 0)) continue;
      if (auto b = BrowserOf(&t)) { b->Reload(); ++n; }
    }
    return ok("{\"n\":" + std::to_string(n) + "}");
  }
  if (cmd == "openMulti") {   // every address found in the text opens in a background tab, up to clipboard_multi_url_open_limit
    const std::string text = m->GetType("text") == VTYPE_STRING ? m->GetString("text").ToString() : "";
    const size_t limit = static_cast<size_t>(std::max(1.0, std::min(200.0, SettingNum("clipboard_multi_url_open_limit"))));
    std::vector<std::string> urls;
    size_t p = 0;
    while (p < text.size() && urls.size() < limit && text.size() < 200000) {
      size_t a = std::min(text.find("http://", p), text.find("https://", p));
      if (a == std::string::npos) break;
      size_t e = text.find_first_of(" \t\r\n\"'<>()[]{}", a);
      std::string u = text.substr(a, e == std::string::npos ? std::string::npos : e - a);
      while (!u.empty() && std::string(".,;:!?").find(u.back()) != std::string::npos) u.pop_back();
      if (u.size() > 8 && u.size() < 2000 && std::find(urls.begin(), urls.end(), u) == urls.end()) urls.push_back(u);
      p = e == std::string::npos ? text.size() : e;
    }
    for (size_t i = 0; i < urls.size(); ++i) OpenTab(urls[i], i == 0 && !SettingBool("open_links_in_background"));
    Notice(urls.empty() ? "No web addresses found in the clipboard" : "Opened " + std::to_string(urls.size()) + " page" + (urls.size() == 1 ? "" : "s"), "", false);
    return ok("{\"n\":" + std::to_string(urls.size()) + "}");
  }
  return false;
}

}  // namespace sps
