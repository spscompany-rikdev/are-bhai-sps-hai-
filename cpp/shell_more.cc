// Tab groups, tab order, guest tabs, workspaces (named sessions), bookmark import/export, antivirus scan of downloads, page dialogs.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "platform.h"
#include "shell.h"

namespace sps {
namespace {
namespace fs = std::filesystem;
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
bool IsWebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
long long NowS() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string Json(CefRefPtr<CefValue> v) { return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
CefRefPtr<CefValue> ListVal(CefRefPtr<CefListValue> l) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetList(l); return v; }
std::string Clean(std::string s, size_t max) {  // names typed by the user: no control characters, bounded length
  std::string o;
  for (unsigned char c : s) if (c >= 32 && c != 127) o.push_back(static_cast<char>(c));
  if (o.size() > max) o.resize(max);
  while (!o.empty() && o.back() == ' ') o.pop_back();
  return o;
}
bool ValidColor(const std::string& c) {
  static const char* ok[] = {"blue", "red", "green", "yellow", "purple", "pink", "cyan", "orange", "grey"};
  return std::any_of(std::begin(ok), std::end(ok), [&](const char* x) { return c == x; });
}
std::string HtmlEsc(const std::string& s) {
  std::string o;
  for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else o.push_back(c); }
  return o;
}
std::string HtmlUnesc(std::string s) {
  static const std::pair<const char*, const char*> t[] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}};
  for (auto& p : t) { size_t i = 0; const std::string a = p.first; while ((i = s.find(a, i)) != std::string::npos) { s.replace(i, a.size(), p.second); i += std::string(p.second).size(); } }
  return s;
}
}  // namespace

// ───────────────────────── page dialogs (alert / confirm / prompt) ─────────────────────────
// Shown in the notification bar under the toolbar, always labelled with the site's name so a page cannot pretend to be the browser.
bool Shell::OnJsDialog(CefRefPtr<CefBrowser> b, const std::string& origin, int type, const std::string& text, const std::string& def, CefRefPtr<CefJSDialogCallback> cb) {
  if (picker_ || app_mode_ || !chrome_view_ || !chrome_view_->IsVisible()) return false;
  Tab* t = ByBrowser(b);
  if (!t || dialog_pending_) { cb->Continue(false, ""); return true; }  // background tabs / dialog floods are refused
  if (t->id != active_) { cb->Continue(false, ""); return true; }
  std::string host = origin;
  const size_t p = host.find("://");
  if (p != std::string::npos) { host = host.substr(p + 3); host = host.substr(0, host.find_first_of("/?#")); }
  std::string msg = text.size() > 280 ? text.substr(0, 280) + "…" : text;
  const bool is_alert = type == JSDIALOGTYPE_ALERT, is_prompt = type == JSDIALOGTYPE_PROMPT;
  dialog_pending_ = true;
  pending_dialog_ = {cb, def, is_prompt};
  EmitBar("dialog", "perm", host + " says: " + msg, is_alert ? std::vector<std::string>{"OK"} : std::vector<std::string>{"OK", "Cancel"});
  return true;
}

// ───────────────────────── antivirus scan of finished downloads ─────────────────────────
// ───────────────────────── commands ─────────────────────────
bool Shell::HandleMoreCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab*) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  auto fail = [&](int c, const char* why) { cb->Failure(c, why); return true; };

  // ----- dialog answer comes through barAction in HandleFeatureCommand; hooked here via a dedicated command -----
  if (cmd == "dialogAnswer") {
    if (dialog_pending_) {
      const bool yes = Str(m, "action") == "OK";
      pending_dialog_.cb->Continue(yes, yes && pending_dialog_.prompt ? pending_dialog_.def : "");
      pending_dialog_ = {};
      dialog_pending_ = false;
    }
    return ok();
  }

  // ----- tab groups -----
  if (cmd == "tabGroup") {
    if (m->HasKey("ids") && m->GetType("ids") == VTYPE_LIST) {
      auto l = m->GetList("ids");
      std::vector<int> ids;
      for (size_t i = 0; i < l->GetSize() && i < 500; ++i)
        if (l->GetType(i) == VTYPE_INT && ById(l->GetInt(i))) ids.push_back(l->GetInt(i));
      if (ids.empty()) return fail(404, "no such tab");
      const std::string name = Clean(Str(m, "name"), 24), color = Str(m, "color");
      if (name.empty()) { for (int id : ids) ById(id)->group.clear(); PushState(); return ok(); }
      CefRefPtr<CefDictionaryValue> g = store_.Dict("groups");
      if (!g->HasKey(name)) g->SetString(name, ValidColor(color) ? color : "blue");
      else if (ValidColor(color)) g->SetString(name, color);
      store_.Save();
      for (int id : ids) ById(id)->group = name;
      std::stable_sort(tabs_.begin(), tabs_.end(), [&](const Tab& a, const Tab& b) {
        if (a.pinned != b.pinned) return a.pinned > b.pinned;
        return (a.group == name) < (b.group == name);
      });
      PushState();
      return ok();
    }
    Tab* x = ById(m->GetInt("id"));
    if (!x) return fail(404, "no such tab");
    const std::string name = Clean(Str(m, "name"), 24), color = Str(m, "color");
    if (name.empty()) { x->group.clear(); PushState(); return ok(); }
    CefRefPtr<CefDictionaryValue> g = store_.Dict("groups");
    if (!g->HasKey(name)) g->SetString(name, ValidColor(color) ? color : "blue");
    else if (ValidColor(color)) g->SetString(name, color);
    store_.Save();
    x->group = name;
    // keep a group's tabs side by side (pinned tabs stay first)
    std::stable_sort(tabs_.begin(), tabs_.end(), [&](const Tab& a, const Tab& b) { return a.pinned > b.pinned; });
    auto it = std::find_if(tabs_.begin(), tabs_.end(), [&](const Tab& a) { return a.id == x->id; });
    Tab moved = *it;
    tabs_.erase(it);
    auto last = std::find_if(tabs_.rbegin(), tabs_.rend(), [&](const Tab& a) { return a.group == name; });
    auto pos = last == tabs_.rend() ? tabs_.end() : last.base();
    tabs_.insert(pos, moved);
    PushState();
    return ok();
  }
  if (cmd == "groupCloseAll" || cmd == "groupUngroup") {
    const std::string name = Str(m, "name");
    std::vector<int> ids;
    for (auto& t2 : tabs_) if (t2.group == name) ids.push_back(t2.id);
    for (int id : ids) { if (cmd == "groupUngroup") { if (Tab* y = ById(id)) y->group.clear(); } else CloseTab(id); }
    if (cmd == "groupUngroup") { store_.Dict("groups")->Remove(name); store_.Save(); PushState(); }
    return ok();
  }
  if (cmd == "tabMove") {  // drag and drop reorder: move tab `id` so it sits where tab `before` is (before = 0 means last)
    const int id = m->GetInt("id"), before = m->GetInt("before");
    auto it = std::find_if(tabs_.begin(), tabs_.end(), [&](const Tab& a) { return a.id == id; });
    if (it == tabs_.end() || id == before) return ok();
    Tab moved = *it;
    tabs_.erase(it);
    auto pos = tabs_.end();
    if (before) pos = std::find_if(tabs_.begin(), tabs_.end(), [&](const Tab& a) { return a.id == before; });
    if (moved.pinned) { auto fp = std::find_if(tabs_.begin(), tabs_.end(), [](const Tab& a) { return !a.pinned; }); if (pos > fp) pos = fp; }
    else { auto fp = std::find_if(tabs_.begin(), tabs_.end(), [](const Tab& a) { return !a.pinned; }); if (pos < fp) pos = fp; }
    tabs_.insert(pos, moved);
    PushState();
    return ok();
  }

  // ----- guest tab: isolated, nothing saved, no bookmarks shown -----
  if (cmd == "newGuest") { OpenTab("", true, true); return ok(); }

  // ----- workspaces (named sessions) -----
  if (cmd == "wsList") {
    CefRefPtr<CefDictionaryValue> w = store_.Dict("workspaces");
    CefRefPtr<CefListValue> out = CefListValue::Create();
    CefDictionaryValue::KeyList keys;
    w->GetKeys(keys);
    for (auto& k : keys) {
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("name", k);
      e->SetInt("count", w->GetType(k) == VTYPE_LIST ? static_cast<int>(w->GetList(k)->GetSize()) : 0);
      out->SetDictionary(out->GetSize(), e);
    }
    return ok(Json(ListVal(out)));
  }
  if (cmd == "wsSave") {
    const std::string name = Clean(Str(m, "name"), 32);
    if (name.empty()) return fail(400, "give the workspace a name");
    CefRefPtr<CefListValue> urls = CefListValue::Create();
    for (auto& t2 : tabs_) if (!t2.priv && IsWebUrl(t2.url) && urls->GetSize() < 60) urls->SetString(urls->GetSize(), t2.url);
    if (urls->GetSize() == 0) return fail(400, "there are no web tabs to save");
    CefRefPtr<CefDictionaryValue> w = store_.Dict("workspaces");
    if (!w->HasKey(name) && w->GetSize() >= 30) return fail(400, "too many workspaces");
    w->SetList(name, urls);
    store_.Save();
    return ok("{\"saved\":" + std::to_string(urls->GetSize()) + "}");
  }
  if (cmd == "wsOpen") {
    const std::string name = Str(m, "name");
    CefRefPtr<CefDictionaryValue> w = store_.Dict("workspaces");
    if (!w->HasKey(name) || w->GetType(name) != VTYPE_LIST) return fail(404, "no such workspace");
    CefRefPtr<CefListValue> l = w->GetList(name);
    int n = 0;
    for (size_t i = 0; i < l->GetSize(); ++i) { const std::string u = l->GetString(i); if (IsWebUrl(u)) { OpenTab(u, n == 0); ++n; } }
    return ok("{\"opened\":" + std::to_string(n) + "}");
  }
  if (cmd == "wsDelete") {
    store_.Dict("workspaces")->Remove(Str(m, "name"));
    store_.Save();
    return ok();
  }

  // ----- bookmarks: folders, export, import -----
  if (cmd == "bmFolder") {  // move a bookmark into a folder ("" = no folder)
    const std::string url = Str(m, "url"), folder = Clean(Str(m, "folder"), 40);
    CefRefPtr<CefValue> v = store_.Get("bookmarks");
    if (!v || v->GetType() != VTYPE_LIST) return ok();
    CefRefPtr<CefListValue> l = v->GetList()->Copy();
    for (size_t i = 0; i < l->GetSize(); ++i) {
      auto e = l->GetDictionary(i)->Copy(false);
      if (e->GetString("url") == url) { if (folder.empty()) e->Remove("folder"); else e->SetString("folder", folder); l->SetDictionary(i, e); }
    }
    store_.Set("bookmarks", ListVal(l));
    return ok();
  }
  if (cmd == "bmExport") {
    CefRefPtr<CefValue> v = store_.Get("bookmarks");
    std::ostringstream o;
    o << "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n";
    std::map<std::string, std::vector<CefRefPtr<CefDictionaryValue>>> folders;
    std::vector<CefRefPtr<CefDictionaryValue>> loose;
    if (v && v->GetType() == VTYPE_LIST)
      for (size_t i = 0; i < v->GetList()->GetSize(); ++i) {
        auto e = v->GetList()->GetDictionary(i);
        if (e->HasKey("folder") && !e->GetString("folder").empty()) folders[e->GetString("folder")].push_back(e); else loose.push_back(e);
      }
    auto link = [&](CefRefPtr<CefDictionaryValue> e, const char* ind) {
      o << ind << "<DT><A HREF=\"" << HtmlEsc(e->GetString("url")) << "\">" << HtmlEsc(e->GetString("title").empty() ? e->GetString("url").ToString() : e->GetString("title").ToString()) << "</A>\n";
    };
    for (auto& kv : folders) { o << "    <DT><H3>" << HtmlEsc(kv.first) << "</H3>\n    <DL><p>\n"; for (auto& e : kv.second) link(e, "        "); o << "    </DL><p>\n"; }
    for (auto& e : loose) link(e, "    ");
    o << "</DL><p>\n";
    std::error_code ec;
    const std::string dir = platform::DownloadsDir() + "/SPS Browser";
    fs::create_directories(dir, ec);
    const std::string path = dir + "/bookmarks-" + std::to_string(NowS()) + ".html";
    std::ofstream(path, std::ios::binary) << o.str();
    return ok("{\"path\":" + JsonEscape(path) + "}");
  }
  if (cmd == "bmImport") {  // Netscape bookmark HTML (Chrome, Edge, Firefox, Brave all export this)
    const std::string html = Str(m, "html");
    if (html.size() > 8 * 1024 * 1024) return fail(413, "file too large");
    CefRefPtr<CefValue> v = store_.Get("bookmarks");
    CefRefPtr<CefListValue> l = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
    std::set<std::string> have;
    for (size_t i = 0; i < l->GetSize(); ++i) have.insert(l->GetDictionary(i)->GetString("url"));
    // walk tags in order, tracking folder nesting with <DL>/</DL> and the last <H3> title
    std::regex tag("<(/?)(DL|H3|A)([^>]*)>([^<]*)", std::regex::icase);
    std::vector<std::string> stack;
    std::string pending_folder;
    int added = 0;
    for (std::sregex_iterator it(html.begin(), html.end(), tag), end; it != end && l->GetSize() < 20000; ++it) {
      std::string close = (*it)[1], name = (*it)[2], attrs = (*it)[3], text = (*it)[4];
      std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
      if (name == "H3" && close.empty()) pending_folder = Clean(HtmlUnesc(text), 40);
      else if (name == "DL" && close.empty()) { stack.push_back(pending_folder); pending_folder.clear(); }
      else if (name == "DL") { if (!stack.empty()) stack.pop_back(); }
      else if (name == "A" && close.empty()) {
        std::smatch hm;
        if (!std::regex_search(attrs, hm, std::regex("HREF\\s*=\\s*\"([^\"]*)\"", std::regex::icase))) continue;
        const std::string url = HtmlUnesc(hm[1]);
        if (!IsWebUrl(url) || url.size() > 2000 || have.count(url)) continue;
        have.insert(url);
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", url);
        e->SetString("title", Clean(HtmlUnesc(text), 200));
        std::string folder;
        for (auto it2 = stack.rbegin(); it2 != stack.rend(); ++it2) if (!it2->empty()) { folder = *it2; break; }
        if (!folder.empty()) e->SetString("folder", folder);
        l->SetDictionary(l->GetSize(), e);
        ++added;
      }
    }
    store_.Set("bookmarks", ListVal(l));
    PushState();
    return ok("{\"added\":" + std::to_string(added) + "}");
  }
  return false;
}

}  // namespace sps
