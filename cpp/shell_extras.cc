// More tools, ported from the Python browser: journeys (history by site), history export, price tracker, media hub, backup and restore,
// import of bookmarks from other browsers, internals (components, network, sync, memory, policy), clear site data, close blank tabs,
// open in another browser and naming a window. Started by the browser UI or by the sps://tools page; web pages cannot call these.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_cookie.h"
#include "include/cef_parser.h"
#include "include/cef_version.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "internal_pages.h"
#include "platform.h"
#include "shell.h"
#include "update_check.h"

namespace sps {
namespace fs = std::filesystem;
namespace {
std::string StrOf(CefRefPtr<CefDictionaryValue> d, const char* k) { return d && d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
int IntOf(CefRefPtr<CefDictionaryValue> d, const char* k, int def = 0) { return d && d->HasKey(k) && d->GetType(k) == VTYPE_INT ? d->GetInt(k) : def; }
bool WebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string HostPart(const std::string& u) {
  const size_t a = u.find("://");
  if (a == std::string::npos) return "";
  const size_t b = u.find_first_of("/?#", a + 3);
  std::string h = u.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  for (char& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return h;
}
std::string OriginOf(const std::string& u) {
  const size_t a = u.find("://");
  if (a == std::string::npos) return "";
  const size_t b = u.find_first_of("/?#", a + 3);
  return u.substr(0, b == std::string::npos ? std::string::npos : b);
}
std::string JsonOf(CefRefPtr<CefDictionaryValue> d) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
CefRefPtr<CefValue> ListVal(CefRefPtr<CefListValue> l) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetList(l); return v; }
CefRefPtr<CefListValue> ListOf(CefRefPtr<CefValue> v) { return v && v->GetType() == VTYPE_LIST ? v->GetList() : CefListValue::Create(); }
long long UnixNow() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string EvalString(const std::string& cdp_json) {
  CefRefPtr<CefValue> v = CefParseJSON(cdp_json, JSON_PARSER_RFC);
  if (!v || v->GetType() != VTYPE_DICTIONARY || !v->GetDictionary()->HasKey("result") || v->GetDictionary()->GetType("result") != VTYPE_DICTIONARY) return "";
  CefRefPtr<CefDictionaryValue> r = v->GetDictionary()->GetDictionary("result");
  return r->HasKey("value") && r->GetType("value") == VTYPE_STRING ? r->GetString("value").ToString() : "";
}
CefRefPtr<CefDictionaryValue> ParseObj(const std::string& s) {
  CefRefPtr<CefValue> v = CefParseJSON(s, JSON_PARSER_RFC);
  return v && v->GetType() == VTYPE_DICTIONARY ? v->GetDictionary() : nullptr;
}
std::string HtmlEsc(const std::string& s) {
  std::string o;
  for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else o.push_back(c); }
  return o;
}
std::string Stamp() { char b[32]; const std::time_t t = static_cast<std::time_t>(UnixNow()); std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", std::localtime(&t)); return b; }
std::string ReadFile(const std::string& path, size_t cap) {
  std::ifstream f(path, std::ios::binary);
  std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (s.size() > cap) s.resize(cap);
  return s;
}
// A price out of page text: JSON-LD, product meta tags, microdata. Returns -1 when nothing usable is found.
double FindPrice(const std::string& body, std::string* currency) {
  static const std::regex pats[] = {
      std::regex("\"price\"\\s*:\\s*\"?([0-9][0-9.,]*)", std::regex::icase),
      std::regex("property=\"(?:product|og):price:amount\"[^>]*content=\"([0-9][0-9.,]*)\"", std::regex::icase),
      std::regex("content=\"([0-9][0-9.,]*)\"[^>]*property=\"(?:product|og):price:amount\"", std::regex::icase),
      std::regex("itemprop=\"price\"[^>]*content=\"([0-9][0-9.,]*)\"", std::regex::icase),
      std::regex("content=\"([0-9][0-9.,]*)\"[^>]*itemprop=\"price\"", std::regex::icase)};
  static const std::regex cur("\"priceCurrency\"\\s*:\\s*\"([A-Za-z]{3})\"|price:currency\"[^>]*content=\"([A-Za-z]{3})\"", std::regex::icase);
  for (const std::regex& re : pats) {
    std::smatch m;
    if (!std::regex_search(body, m, re)) continue;
    std::string n = m[1];
    n.erase(std::remove(n.begin(), n.end(), ','), n.end());
    const double v = std::atof(n.c_str());
    if (v <= 0 || v > 1e9) continue;
    std::smatch c;
    if (currency) *currency = std::regex_search(body, c, cur) ? (c[1].matched ? c[1].str() : c[2].str()) : "";
    return v;
  }
  return -1;
}
// Reads a Chrome-family Bookmarks file: roots -> children, folders keep their name.
void WalkBookmarks(CefRefPtr<CefDictionaryValue> node, const std::string& folder, std::set<std::string>* have, CefRefPtr<CefListValue> out, int* added) {
  if (!node || out->GetSize() >= 20000) return;
  const std::string type = StrOf(node, "type");
  if (type == "url") {
    const std::string url = StrOf(node, "url");
    if (!WebUrl(url) || url.size() > 2000 || have->count(url)) return;
    have->insert(url);
    CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
    e->SetString("url", url);
    e->SetString("title", StrOf(node, "name").substr(0, 200));
    if (!folder.empty()) e->SetString("folder", folder);
    out->SetDictionary(out->GetSize(), e);
    ++*added;
    return;
  }
  if (!node->HasKey("children") || node->GetType("children") != VTYPE_LIST) return;
  const std::string name = StrOf(node, "name");
  CefRefPtr<CefListValue> ch = node->GetList("children");
  for (size_t i = 0; i < ch->GetSize(); ++i) if (ch->GetType(i) == VTYPE_DICTIONARY) WalkBookmarks(ch->GetDictionary(i), type == "folder" && !name.empty() ? name.substr(0, 40) : folder, have, out, added);
}
struct BrowserSrc { const char* name; std::string path; };
std::vector<BrowserSrc> BrowserSources() {
  std::vector<BrowserSrc> v;
  const char* home = std::getenv("HOME");
  const char* local = std::getenv("LOCALAPPDATA");
  const std::string h = home ? home : "", l = local ? local : "";
  if (!l.empty()) {
    v.push_back({"Google Chrome", l + "/Google/Chrome/User Data/Default/Bookmarks"});
    v.push_back({"Microsoft Edge", l + "/Microsoft/Edge/User Data/Default/Bookmarks"});
    v.push_back({"Brave", l + "/BraveSoftware/Brave-Browser/User Data/Default/Bookmarks"});
    v.push_back({"Chromium", l + "/Chromium/User Data/Default/Bookmarks"});
    v.push_back({"Vivaldi", l + "/Vivaldi/User Data/Default/Bookmarks"});
  }
  if (!h.empty()) {
    v.push_back({"Google Chrome", h + "/.config/google-chrome/Default/Bookmarks"});
    v.push_back({"Chromium", h + "/.config/chromium/Default/Bookmarks"});
    v.push_back({"Microsoft Edge", h + "/.config/microsoft-edge/Default/Bookmarks"});
    v.push_back({"Brave", h + "/.config/BraveSoftware/Brave-Browser/Default/Bookmarks"});
    v.push_back({"Google Chrome", h + "/Library/Application Support/Google/Chrome/Default/Bookmarks"});
    v.push_back({"Microsoft Edge", h + "/Library/Application Support/Microsoft Edge/Default/Bookmarks"});
    v.push_back({"Brave", h + "/Library/Application Support/BraveSoftware/Brave-Browser/Default/Bookmarks"});
  }
  return v;
}
}  // namespace

bool Shell::HandleExtrasCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome) {
  if (HandleParityCommand(cmd, m, cb, from_chrome)) return true;
  if (HandleGuardCommand(cmd, m, cb)) return true;
  auto ok = [&](const std::string& j) { cb->Success(j); return true; };
  std::error_code ec;
  // ---------------------------------------------------------------- journeys: history grouped by site
  if (cmd == "historyGroups") {
    struct G { int n = 0; double last = 0; std::vector<CefRefPtr<CefDictionaryValue>> items; };
    std::map<std::string, G> g;
    CefRefPtr<CefListValue> h = ListOf(store_.Get("history"));
    for (size_t i = 0; i < h->GetSize(); ++i) {
      if (h->GetType(i) != VTYPE_DICTIONARY) continue;
      CefRefPtr<CefDictionaryValue> e = h->GetDictionary(i);
      const std::string host = HostPart(StrOf(e, "url"));
      if (host.empty()) continue;
      G& x = g[host];
      ++x.n;
      const double ts = e->HasKey("ts") ? e->GetDouble("ts") : 0;
      x.last = std::max(x.last, ts);
      if (x.items.size() < 8) x.items.push_back(e);
    }
    std::vector<std::pair<std::string, G*>> order;
    for (auto& kv : g) order.push_back({kv.first, &kv.second});
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.second->last > b.second->last; });
    CefRefPtr<CefListValue> out = CefListValue::Create();
    for (size_t i = 0; i < order.size() && i < 80; ++i) {
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("host", order[i].first);
      e->SetInt("count", order[i].second->n);
      e->SetDouble("last", order[i].second->last);
      CefRefPtr<CefListValue> its = CefListValue::Create();
      for (auto& it : order[i].second->items) { CefRefPtr<CefDictionaryValue> c = CefDictionaryValue::Create(); c->SetString("url", StrOf(it, "url")); c->SetString("title", StrOf(it, "title")); its->SetDictionary(its->GetSize(), c); }
      e->SetList("items", its);
      out->SetDictionary(out->GetSize(), e);
    }
    CefRefPtr<CefDictionaryValue> r = CefDictionaryValue::Create();
    r->SetList("groups", out);
    r->SetInt("total", static_cast<int>(h->GetSize()));
    return ok(JsonOf(r));
  }
  // ---------------------------------------------------------------- history export (JSON or HTML)
  if (cmd == "historyExport") {
    const bool html = StrOf(m, "format") == "html";
    CefRefPtr<CefListValue> h = ListOf(store_.Get("history"));
    const std::string dir = DownloadsDir() + "/SPS Browser";
    fs::create_directories(dir, ec);
    const std::string path = dir + "/history-" + Stamp() + (html ? ".html" : ".json");
    std::ofstream f(path, std::ios::binary);
    if (html) {
      f << "<!doctype html><meta charset=\"utf-8\"><title>SPS Browser history</title><h1>SPS Browser history</h1><ul>\n";
      for (size_t i = 0; i < h->GetSize(); ++i) if (h->GetType(i) == VTYPE_DICTIONARY) {
        const std::string u = StrOf(h->GetDictionary(i), "url");
        if (!WebUrl(u)) continue;
        std::string t = StrOf(h->GetDictionary(i), "title");
        f << "<li><a href=\"" << HtmlEsc(u) << "\">" << HtmlEsc(t.empty() ? u : t) << "</a></li>\n";
      }
      f << "</ul>\n";
    } else {
      f << CefWriteJSON(ListVal(h->Copy()), JSON_WRITER_PRETTY_PRINT).ToString();
    }
    f.close();
    platform::RestrictToOwner(path);
    Notice("History exported", path, false);
    return ok("{\"path\":" + JsonEscape(path) + "}");
  }
  // ---------------------------------------------------------------- price tracker
  if (cmd == "priceList") {
    CefRefPtr<CefDictionaryValue> r = CefDictionaryValue::Create();
    r->SetList("items", ListOf(store_.Get("prices"))->Copy());
    return ok(JsonOf(r));
  }
  if (cmd == "priceRemove") {
    const std::string url = StrOf(m, "url");
    CefRefPtr<CefListValue> l = ListOf(store_.Get("prices")), keep = CefListValue::Create();
    for (size_t i = 0; i < l->GetSize(); ++i) if (StrOf(l->GetDictionary(i), "url") != url) keep->SetDictionary(keep->GetSize(), l->GetDictionary(i)->Copy(false));
    store_.Set("prices", ListVal(keep));
    return ok("{\"ok\":true}");
  }
  if (cmd == "priceAdd") {   // reads the price of the page in front: from the chrome UI (palette) or from the tools page, which passes no address
    Tab* t = ById(from_chrome ? active_ : (tools_src_ ? tools_src_ : images_src_));
    if (!t || !t->view || t->priv || !t->internal.empty() || !WebUrl(t->url)) return ok("{\"ok\":false,\"message\":\"Open a normal (not private) shopping page first.\"}");
    const std::string url = t->url;
    Evaluate(t,
             "(function(){var p=0,c='';function num(s){s=String(s||'').replace(/[^0-9.,]/g,'');if(s.indexOf(',')>=0&&s.indexOf('.')<0&&/,\\d{2}$/.test(s))s=s.replace(',','.');else s=s.replace(/,/g,'');return parseFloat(s)||0}"
             "var ld=document.querySelectorAll('script[type=\"application/ld+json\"]');for(var i=0;i<ld.length&&!p;i++){try{(function f(o){if(!o||p)return;if(Array.isArray(o)){o.forEach(f);return}if(typeof o!=='object')return;"
             "if(o.offers){var of=Array.isArray(o.offers)?o.offers[0]:o.offers;if(of){p=num(of.price||(of.priceSpecification&&of.priceSpecification.price)||of.lowPrice);c=of.priceCurrency||''}}if(!p)for(var k in o)f(o[k])})(JSON.parse(ld[i].textContent))}catch(e){}}"
             "if(!p){var mt=document.querySelector('meta[property=\"product:price:amount\"],meta[property=\"og:price:amount\"],[itemprop=price]');if(mt){p=num(mt.content||mt.textContent);var cm=document.querySelector('meta[property$=\"price:currency\"]');c=cm?cm.content:''}}"
             "return JSON.stringify({price:p,cur:c,title:document.title})})()",
             [this, cb, url](bool good, const std::string& json) {
               CefRefPtr<CefDictionaryValue> r = good ? ParseObj(EvalString(json)) : nullptr;
               const double price = r && r->HasKey("price") ? r->GetDouble("price") : 0;
               if (price <= 0) { cb->Success("{\"ok\":false,\"message\":\"No price was found on this page. It must show a price in its product data.\"}"); return; }
               CefRefPtr<CefListValue> l = ListOf(store_.Get("prices"))->Copy(), keep = CefListValue::Create();
               for (size_t i = 0; i < l->GetSize(); ++i) if (StrOf(l->GetDictionary(i), "url") != url) keep->SetDictionary(keep->GetSize(), l->GetDictionary(i)->Copy(false));
               if (keep->GetSize() >= 100) { cb->Success("{\"ok\":false,\"message\":\"At most 100 prices can be tracked.\"}"); return; }
               CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
               e->SetString("url", url);
               e->SetString("title", StrOf(r, "title").substr(0, 200));
               e->SetString("cur", StrOf(r, "cur"));
               e->SetDouble("first", price);
               e->SetDouble("last", price);
               e->SetDouble("prev", price);
               e->SetDouble("checked", static_cast<double>(UnixNow()));
               keep->SetDictionary(keep->GetSize(), e);
               store_.Set("prices", ListVal(keep));
               Notice("Price tracked", StrOf(e, "title"), false);
               cb->Success("{\"ok\":true}");
             });
    return true;
  }
  if (cmd == "priceCheck") {   // fetches every tracked page again and compares (one request per page, nothing is sent except the page address)
    CefRefPtr<CefListValue> l = ListOf(store_.Get("prices"));
    const size_t n = l->GetSize();
    if (n == 0) return ok("{\"changed\":0,\"checked\":0}");
    auto state = std::make_shared<std::pair<int, int>>(0, 0);   // done, changed
    CefRefPtr<Shell> self(this);
    for (size_t i = 0; i < n; ++i) {
      const std::string url = StrOf(l->GetDictionary(i), "url");
      FetchText(url, 1500000, [self, cb, state, url, n](bool good, const std::string& body) {
        if (good) {
          std::string cur;
          const double p = FindPrice(body, &cur);
          CefRefPtr<CefListValue> all = ListOf(self->store_.Get("prices"))->Copy();
          for (size_t j = 0; j < all->GetSize(); ++j) {
            CefRefPtr<CefDictionaryValue> e = all->GetDictionary(j);
            if (StrOf(e, "url") != url) continue;
            if (p > 0) {
              const double last = e->HasKey("last") ? e->GetDouble("last") : p;
              if (std::abs(last - p) > 0.0001) { e->SetDouble("prev", last); e->SetDouble("last", p); ++state->second; }
              if (!cur.empty()) e->SetString("cur", cur);
            }
            e->SetDouble("checked", static_cast<double>(UnixNow()));
          }
          self->store_.Set("prices", ListVal(all));
        }
        if (++state->first == static_cast<int>(n)) {
          if (state->second) self->Notice("Prices changed", std::to_string(state->second) + " tracked price(s) changed. Open sps://tools to see them.", false);
          cb->Success("{\"changed\":" + std::to_string(state->second) + ",\"checked\":" + std::to_string(n) + "}");
        }
      });
    }
    return true;
  }
  // ---------------------------------------------------------------- media hub: tabs that have audio or video
  if (cmd == "mediaList") {
    std::vector<int> ids;
    for (auto& t : tabs_) if (t.view && !t.sleeping && t.internal.empty() && WebUrl(t.url) && ids.size() < 40) ids.push_back(t.id);
    if (ids.empty()) return ok("{\"items\":[]}");
    auto acc = std::make_shared<CefRefPtr<CefListValue>>(CefListValue::Create());
    auto left = std::make_shared<int>(static_cast<int>(ids.size()));
    CefRefPtr<Shell> self(this);
    for (int id : ids) {
      Tab* t = ById(id);
      const std::string title = t->priv ? "Private tab" : t->title;
      const bool audible = t->audible, priv = t->priv;
      Evaluate(t, "JSON.stringify((function(){var v=[].slice.call(document.querySelectorAll('video,audio')).filter(function(x){return x.readyState>0});return{n:v.length,playing:v.some(function(x){return!x.paused&&!x.ended}),muted:v.length>0&&v.every(function(x){return x.muted}),speed:v[0]?v[0].playbackRate:1}})())",
               [self, cb, acc, left, id, title, audible, priv](bool good, const std::string& json) {
                 CefRefPtr<CefDictionaryValue> r = good ? ParseObj(EvalString(json)) : nullptr;
                 if (r && (IntOf(r, "n") > 0 || audible)) {
                   CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
                   e->SetInt("id", id);
                   e->SetString("title", title);
                   e->SetBool("playing", r->HasKey("playing") && r->GetBool("playing"));
                   e->SetBool("muted", r->HasKey("muted") && r->GetBool("muted"));
                   e->SetBool("audible", audible);
                   e->SetBool("priv", priv);
                   e->SetDouble("speed", r->HasKey("speed") ? r->GetDouble("speed") : 1);
                   (*acc)->SetDictionary((*acc)->GetSize(), e);
                 }
                 if (--*left == 0) { CefRefPtr<CefDictionaryValue> out = CefDictionaryValue::Create(); out->SetList("items", *acc); cb->Success(JsonOf(out)); }
               });
    }
    return true;
  }
  if (cmd == "mediaControl") {
    Tab* t = ById(IntOf(m, "id"));
    const std::string a = StrOf(m, "action");
    if (!t || !t->view || !WebUrl(t->url)) return ok("{\"ok\":false}");
    if (a == "go") { ActivateTab(t->id); return ok("{\"ok\":true}"); }
    std::string body;
    if (a == "play") body = "x.play()"; else if (a == "pause") body = "x.pause()";
    else if (a == "mute") body = "x.muted=true"; else if (a == "unmute") body = "x.muted=false";
    else if (a == "back10") body = "x.currentTime=Math.max(0,x.currentTime-10)"; else if (a == "fwd10") body = "x.currentTime=Math.min(x.duration||1e9,x.currentTime+10)";
    else if (a == "speed") { const double sp = std::max(0.25, std::min(4.0, std::atof(StrOf(m, "value").c_str()))); body = "x.playbackRate=" + std::to_string(sp); }
    else if (a == "loop") body = "x.loop=!x.loop";
    else return ok("{\"ok\":false}");
    Evaluate(t, "[].slice.call(document.querySelectorAll('video,audio')).forEach(function(x){try{" + body + "}catch(e){}});1", [](bool, const std::string&) {});
    return ok("{\"ok\":true}");
  }
  // ---------------------------------------------------------------- backup and restore of the profile data (never the vault: it has its own encrypted export)
  static const char* kBackupKeys[] = {"settings", "bookmarks", "history", "notes", "workspaces", "groups", "site_rules", "perms", "zoom", "profiles", "my_filters", "pw_never", "prices", "adblock_off_sites"};
  if (cmd == "backupExport") {
    CefRefPtr<CefDictionaryValue> root = CefDictionaryValue::Create();
    root->SetString("format", "sps-backup-1");
    root->SetDouble("created", static_cast<double>(UnixNow()));
    for (const char* k : kBackupKeys) { CefRefPtr<CefValue> v = store_.Get(k); if (v) root->SetValue(k, v->Copy()); }
    const std::string dir = DownloadsDir() + "/SPS Browser";
    fs::create_directories(dir, ec);
    const std::string path = dir + "/sps-backup-" + Stamp() + ".json";
    std::ofstream(path, std::ios::binary) << CefWriteJSON(([&] { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(root); return v; })(), JSON_WRITER_PRETTY_PRINT).ToString();
    platform::RestrictToOwner(path);
    Notice("Backup saved", path + " (bookmarks, history, notes, settings, site rules; not passwords)", false);
    return ok("{\"path\":" + JsonEscape(path) + "}");
  }
  if (cmd == "backupImport") {
    const std::string data = StrOf(m, "data");
    if (data.empty() || data.size() > 30u * 1024 * 1024) return ok("{\"ok\":false,\"message\":\"Choose a backup file of at most 30 MB.\"}");
    CefRefPtr<CefDictionaryValue> root = ParseObj(data);
    if (!root || StrOf(root, "format") != "sps-backup-1") return ok("{\"ok\":false,\"message\":\"This is not an SPS Browser backup file.\"}");
    int n = 0;
    for (const char* k : kBackupKeys) {
      if (!root->HasKey(k)) continue;
      CefRefPtr<CefValue> v = root->GetValue(k);
      const cef_value_type_t want = std::string(k) == "settings" || std::string(k) == "workspaces" || std::string(k) == "groups" || std::string(k) == "site_rules" || std::string(k) == "perms" || std::string(k) == "zoom" ? VTYPE_DICTIONARY : VTYPE_LIST;
      if (v->GetType() != want) continue;
      store_.Set(k, v->Copy());
      ++n;
    }
    store_.Save();
    PushState();
    Notice("Backup restored", std::to_string(n) + " parts were restored. Restart the browser to apply everything.", false);
    return ok("{\"ok\":true,\"restored\":" + std::to_string(n) + "}");
  }
  // ---------------------------------------------------------------- import bookmarks from other browsers on this computer
  if (cmd == "browserImportList") {
    CefRefPtr<CefListValue> out = CefListValue::Create();
    for (const BrowserSrc& b : BrowserSources()) {
      if (!fs::is_regular_file(b.path, ec)) continue;
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("name", b.name);
      e->SetString("path", b.path);
      out->SetDictionary(out->GetSize(), e);
    }
    CefRefPtr<CefDictionaryValue> r = CefDictionaryValue::Create();
    r->SetList("browsers", out);
    return ok(JsonOf(r));
  }
  if (cmd == "browserImport") {
    const std::string want = StrOf(m, "path");
    std::string found;
    for (const BrowserSrc& b : BrowserSources()) if (b.path == want && fs::is_regular_file(b.path, ec)) found = b.path;   // only the paths this browser itself lists
    if (found.empty()) return ok("{\"ok\":false,\"message\":\"That browser was not found.\"}");
    CefRefPtr<CefDictionaryValue> root = ParseObj(ReadFile(found, 20u * 1024 * 1024));
    if (!root || !root->HasKey("roots") || root->GetType("roots") != VTYPE_DICTIONARY) return ok("{\"ok\":false,\"message\":\"The bookmark file could not be read.\"}");
    CefRefPtr<CefListValue> l = ListOf(store_.Get("bookmarks"))->Copy();
    std::set<std::string> have;
    for (size_t i = 0; i < l->GetSize(); ++i) have.insert(StrOf(l->GetDictionary(i), "url"));
    int added = 0;
    CefRefPtr<CefDictionaryValue> roots = root->GetDictionary("roots");
    CefDictionaryValue::KeyList keys;
    roots->GetKeys(keys);
    for (const CefString& k : keys) if (roots->GetType(k) == VTYPE_DICTIONARY) WalkBookmarks(roots->GetDictionary(k), "", &have, l, &added);
    store_.Set("bookmarks", ListVal(l));
    PushState();
    return ok("{\"ok\":true,\"added\":" + std::to_string(added) + "}");
  }
  // ---------------------------------------------------------------- internals: components, network, sync, memory, policy
  if (cmd == "internalsInfo") {
    CefRefPtr<CefDictionaryValue> r = CefDictionaryValue::Create();
    r->SetString("cef", CEF_VERSION);
    r->SetString("chromium", std::to_string(CHROME_VERSION_MAJOR) + "." + std::to_string(CHROME_VERSION_MINOR) + "." + std::to_string(CHROME_VERSION_BUILD) + "." + std::to_string(CHROME_VERSION_PATCH));
    r->SetString("app", app_version_);
    r->SetString("dataDir", data_dir_);
    r->SetInt("memoryMb", platform::ProcessMemoryMb());
    r->SetInt("tabs", static_cast<int>(tabs_.size()));
    int sleeping = 0;
    for (auto& t : tabs_) if (t.sleeping) ++sleeping;
    r->SetInt("sleeping", sleeping);
    r->SetInt("frozen", static_cast<int>(frozen_.size()));
    r->SetInt("hsts", static_cast<int>(store_.Dict("hsts")->GetSize()));
    r->SetInt("bookmarks", static_cast<int>(ListOf(store_.Get("bookmarks"))->GetSize()));
    r->SetInt("history", static_cast<int>(ListOf(store_.Get("history"))->GetSize()));
    r->SetInt("extensions", static_cast<int>(ListOf(store_.Get("extensions"))->GetSize()));
    r->SetInt("siteRules", static_cast<int>(store_.Dict("site_rules")->GetSize()));
    r->SetBool("portable", fs::exists(exe_dir_ + "/portable.flag", ec) || fs::exists(exe_dir_ + "/portable", ec));
    r->SetBool("crashedLastRun", crashed_last_run_);
    CefRefPtr<CefDictionaryValue> net = CefDictionaryValue::Create(), sync = CefDictionaryValue::Create(), pol = CefDictionaryValue::Create();
    CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
    CefDictionaryValue::KeyList keys;
    st->GetKeys(keys);
    static const char* netWords[] = {"dns", "doh", "proxy", "vpn", "webrtc", "https", "hsts", "tls", "referrer", "dnt", "tracking", "ipv6", "quic"};
    static const char* polWords[] = {"block_", "warn_", "lockdown", "sandbox", "https", "tracking", "fingerprint", "harden", "confirm_", "safe_", "deny_", "disable_", "force_"};
    for (const CefString& ck : keys) {
      const std::string k = ck.ToString();
      const cef_value_type_t ty = st->GetType(ck);
      if (ty != VTYPE_BOOL && ty != VTYPE_INT && ty != VTYPE_STRING && ty != VTYPE_DOUBLE) continue;
      auto put = [&](CefRefPtr<CefDictionaryValue> d) { d->SetValue(ck, st->GetValue(ck)->Copy()); };
      for (const char* w : netWords) if (k.find(w) != std::string::npos) { put(net); break; }
      for (const char* w : polWords) if (k.find(w) != std::string::npos) { put(pol); break; }
      if (k.find("sync") != std::string::npos) put(sync);
    }
    r->SetDictionary("net", net);
    r->SetDictionary("sync", sync);
    r->SetDictionary("policy", pol);
    // an enterprise policy file, shown read-only (same idea as the Python browser's ADMX-style viewer)
    for (const std::string& pf : {exe_dir_ + "/policies.json", data_dir_ + "/policies.json"}) {
      if (!fs::is_regular_file(pf, ec)) continue;
      CefRefPtr<CefDictionaryValue> d = ParseObj(ReadFile(pf, 1 << 20));
      if (d) { r->SetDictionary("policyFile", d); r->SetString("policyPath", pf); break; }
    }
    return ok(JsonOf(r));
  }
  // ---------------------------------------------------------------- small tab tools (browser UI only)
  if (cmd == "closeBlank") {
    if (!from_chrome) return false;
    std::vector<int> blank;
    for (auto& t : tabs_) if (!t.pinned && (t.internal == "newtab" || t.url.empty() || t.url == "about:blank")) blank.push_back(t.id);
    const size_t keep = blank.size() == tabs_.size() ? 1 : 0;   // never close the last tab
    int n = 0;
    for (size_t i = keep; i < blank.size(); ++i) { RequestCloseTab(blank[i]); ++n; }
    Notice(n ? "Closed " + std::to_string(n) + " blank tab(s)" : "No blank tabs", "", false);
    return ok("{\"closed\":" + std::to_string(n) + "}");
  }
  if (cmd == "clearSiteData") {
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    if (!t || !t->view || !t->internal.empty() || !WebUrl(t->url)) { Notice("Open a web page first", "", true); return ok("{}"); }
    const std::string origin = OriginOf(t->url);
    if (auto b = t->view->GetBrowser()) {
      if (CefRefPtr<CefRequestContext> rc = b->GetHost()->GetRequestContext()) if (CefRefPtr<CefCookieManager> cm = rc->GetCookieManager(nullptr)) cm->DeleteCookies(origin + "/", "", nullptr);
      CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
      p->SetString("origin", origin);
      p->SetString("storageTypes", "all");
      const int id = t->id;
      DevCall(t, "Storage.clearDataForOrigin", p, [this, id, origin](bool, const std::string&) {
        Notice("Data of " + HostPart(origin) + " cleared", "Cookies, local storage, caches and databases of this site were removed.", false);
        if (Tab* x = ById(id)) if (x->view) if (auto br = x->view->GetBrowser()) br->ReloadIgnoreCache();
      });
    }
    return ok("{}");
  }
  if (cmd == "openExternal") {
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    if (!t || !t->internal.empty() || !WebUrl(t->url)) { Notice("Open a web page first", "", true); return ok("{}"); }
    if (!platform::OpenInOtherBrowser(t->url)) { platform::OpenPath(t->url); }   // no other browser found: the system default decides
    return ok("{}");
  }
  // ---------------------------------------------------------------- help, about, welcome tour
  if (cmd == "openInTab") {   // "Open in a tab" of a drop-down page
    force_tab_ = true;
    OpenInternal(StrOf(m, "url"));
    force_tab_ = false;
    return ok("{\"ok\":true}");
  }
  if (cmd == "newtabWallpaper") {   // the new tab page picks its background: one of our pictures ("wp:planets/3.svg", "wp:photos/birds/2.jpg"), the saved own picture, a https address, or empty
    const std::string v = StrOf(m, "value");
    static const std::regex kBundled("^wp:(photos/)?[a-z]{3,12}/[0-9]{1,2}\\.(svg|jpg)$");
    const bool mine = v.rfind("file:///", 0) == 0 && v.find("/wallpapers/bg_") != std::string::npos && v.find("..") == std::string::npos && v.size() < 600;
    const bool web = v.rfind("https://", 0) == 0 && v.size() < 1000 && v.find_first_of(" \"')") == std::string::npos;
    if (!(v.empty() || std::regex_match(v, kBundled) || mine || web)) return ok("{\"ok\":false}");
    store_.Dict("settings")->SetString("new_tab_wallpaper", v);
    store_.Save();
    return ok("{\"ok\":true}");
  }
  if (cmd == "wallpaperSave") {   // a picture chosen on this computer for the new tab page: decoded here and kept in the profile folder
    std::string data = StrOf(m, "data");
    const size_t comma = data.find(',');
    if (data.rfind("data:image/", 0) != 0 || comma == std::string::npos) return ok("{\"ok\":false,\"message\":\"That is not a picture.\"}");
    CefRefPtr<CefBinaryValue> bin = CefBase64Decode(data.substr(comma + 1));
    if (!bin || bin->GetSize() < 16 || bin->GetSize() > (12u << 20)) return ok("{\"ok\":false,\"message\":\"The picture is empty or too large.\"}");
    std::vector<unsigned char> buf(bin->GetSize());
    bin->GetData(buf.data(), buf.size(), 0);
    const bool jpg = buf[0] == 0xFF && buf[1] == 0xD8, png = buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G';
    if (!jpg && !png) return ok("{\"ok\":false,\"message\":\"Only JPG and PNG pictures can be used.\"}");
    const std::string dir = ProfileDataDir() + "/wallpapers";
    std::error_code w_ec;
    fs::create_directories(fs::path(dir), w_ec);
    for (const auto& e : fs::directory_iterator(fs::path(dir), w_ec)) { std::error_code e2; if (e.path().filename().string().rfind("bg_", 0) == 0) fs::remove(e.path(), e2); }
    const std::string name = "bg_" + std::to_string(static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())) + (png ? ".png" : ".jpg");
    std::ofstream f(fs::path(dir) / fs::path(std::u8string(name.begin(), name.end())), std::ios::binary | std::ios::trunc);
    if (!f) return ok("{\"ok\":false,\"message\":\"The picture could not be saved.\"}");
    f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    f.close();
    return ok("{\"ok\":true,\"url\":" + JsonEscape(platform::FileUrl(dir + "/" + name)) + "}");
  }
  if (cmd == "openPage") {   // a page of ours opens another one ("sps://support", "sps://legal#terms")
    std::string name = StrOf(m, "name");
    internal::Route r;
    if (name.empty() || !internal::Parse("sps://" + name, &r)) return ok("{\"ok\":false}");
    Tab* cur = ById(active_);
    if (chrome_view_ && SettingBool("pages_in_dropdown") && !(cur && cur->priv) && r.entry->kind == internal::Kind::kPage) {   // shown as a drop-down under the toolbar
      EmitTo(chrome_view_, "dropPage", "{\"url\":" + JsonEscape(internal::PageFileUrl(ui_prefix_, *r.entry, r.fragment)) + ",\"title\":" + JsonEscape(r.entry->title) + ",\"tab\":" + JsonEscape("sps://" + name) + "}");
      return ok("{\"ok\":true}");
    }
    OpenTab("sps://" + name, true, cur && cur->priv);
    return ok("{\"ok\":true}");
  }
  if (cmd == "tourDone") {
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetBool(true);
    store_.Set("tour_done", v);
    store_.Save();
    return ok("{}");
  }
  if (cmd == "updateCheckNow") {
    CefRefPtr<CefDictionaryValue> c = CefDictionaryValue::Create(); c->SetString("state", "checking");
    CefRefPtr<CefValue> cv = CefValue::Create(); cv->SetDictionary(c); store_.Set("update_check", cv);
    CheckUpdates(true);
    return ok("{\"ok\":true}");
  }
  // ---------------------------------------------------------------- default browser and system registration
  if (cmd == "defaultBrowserOpen") {   // menu / palette / help: the page sps://default-browser
    if (!from_chrome) return false;
    Tab* cur = ById(active_);
    OpenTab("sps://default-browser", true, cur && cur->priv);
    DefaultBrowserSeen();
    return ok("{}");
  }
  if (cmd == "defaultBrowserCheck") {
    const bool on = m && m->GetType("on") == VTYPE_BOOL && m->GetBool("on");
    store_.Dict("settings")->SetBool("default_browser_check", on);
    store_.Save();
    return ok("{}");
  }
  if (cmd == "defaultBrowserSeen") { DefaultBrowserSeen(); return ok("{}"); }
  if (cmd == "defaultBrowserInfo" || cmd == "defaultBrowserSet" || cmd == "defaultBrowserRegister" || cmd == "defaultBrowserUnregister") {
    const bool check = SettingBool("default_browser_check");
    const bool seen = DefaultBrowserWasSeen();
    if (cmd == "defaultBrowserSet") DefaultBrowserSeen();
    // the OS calls (registry, xdg-settings, LaunchServices) may take a moment: not on the UI thread
    CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<CefMessageRouterBrowserSide::Callback> callback, std::string which, bool check_on, bool seen_before) {
      CefRefPtr<CefDictionaryValue> r = CefDictionaryValue::Create();
      std::string message;
      bool done = true, user_step = false;
      if (which == "defaultBrowserSet") done = platform::SetAsDefaultBrowser(&message, &user_step);
      else if (which == "defaultBrowserRegister") done = platform::RegisterAsBrowser(&message);
      else if (which == "defaultBrowserUnregister") done = platform::UnregisterAsBrowser(&message);
      const platform::DefaultBrowserInfo i = platform::QueryDefaultBrowser();
      r->SetBool("ok", done);
      r->SetString("message", message);
      r->SetBool("needsUserStep", user_step);
      r->SetBool("supported", i.supported);
      r->SetBool("isDefault", i.is_default);
      r->SetBool("registered", i.registered);
      r->SetString("os", i.os);
      r->SetString("current", i.current);
      r->SetString("how", i.how);
      r->SetBool("check", check_on);
      r->SetBool("seen", seen_before);
      callback->Success(JsonOf(r));
    }, cb, cmd, check, seen));
    return true;
  }
  // ---------------------------------------------------------------- site apps, floating window, graphics mode
  if (cmd == "appInstall" || cmd == "appList" || cmd == "appRemove" || cmd == "appOpen") {
    CefRefPtr<CefListValue> list = ListOf(store_.Get("installed_apps"));
    auto reply_list = [&](const std::string& message, bool good) {
      CefRefPtr<CefValue> v = CefValue::Create(); v->SetList(list);
      return ok("{\"ok\":" + std::string(good ? "true" : "false") + ",\"message\":" + JsonEscape(message) + ",\"apps\":" + CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString() + "}");
    };
    if (cmd == "appList") return reply_list("", true);
    const std::string url = StrOf(m, "url");
    if (cmd == "appInstall") {
      if (!from_chrome) return false;
      std::string name = StrOf(m, "name");
      if (name.size() > 40) name.resize(40);
      const std::string u = NormalizeOsTarget(url);
      if (u.rfind("http://", 0) != 0 && u.rfind("https://", 0) != 0) return reply_list("Only web pages (http or https) can be installed as an app.", false);
      if (name.empty()) name = u.substr(u.find("://") + 3, u.find('/', u.find("://") + 3) - u.find("://") - 3);
      std::string err;
      const bool shortcut = platform::CreateAppShortcut(name, u, &err);
      CefRefPtr<CefListValue> nl = CefListValue::Create();
      for (size_t i = 0; i < list->GetSize(); ++i) if (list->GetDictionary(i)->GetString("url") != u) nl->SetDictionary(nl->GetSize(), list->GetDictionary(i)->Copy(false));
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("name", name); e->SetString("url", u); e->SetDouble("installed", static_cast<double>(UnixNow()));
      nl->SetDictionary(nl->GetSize(), e);
      list = nl;
      store_.Set("installed_apps", ListVal(list));
      store_.Save();
      NewAppWindow(u, name, false);
      return reply_list(name + " is installed as an app." + (shortcut ? " A shortcut was put on the Desktop." : " The Desktop shortcut could not be made: " + err), true);
    }
    if (cmd == "appRemove") {
      CefRefPtr<CefListValue> nl = CefListValue::Create();
      for (size_t i = 0; i < list->GetSize(); ++i) {
        CefRefPtr<CefDictionaryValue> d = list->GetDictionary(i);
        if (d->GetString("url") == url) platform::RemoveAppShortcut(d->GetString("name"), url);
        else nl->SetDictionary(nl->GetSize(), d->Copy(false));
      }
      list = nl;
      store_.Set("installed_apps", ListVal(list));
      store_.Save();
      return reply_list("The app was removed.", true);
    }
    for (size_t i = 0; i < list->GetSize(); ++i) {   // appOpen
      CefRefPtr<CefDictionaryValue> d = list->GetDictionary(i);
      if (d->GetString("url") == url) { NewAppWindow(url, d->GetString("name"), false); return reply_list("", true); }
    }
    return reply_list("That app is not installed.", false);
  }
  if (cmd == "docPip") {   // the page in front in a small always-on-top window
    if (!from_chrome) return false;
    Tab* cur = ById(active_);
    if (!cur || !cur->internal.empty() || !WebUrl(cur->url)) return ok("{\"ok\":false,\"message\":\"Open a web page first.\"}");
    NewAppWindow(cur->url, "\xF0\x9F\x93\x8C " + (cur->title.empty() ? cur->url : cur->title), true);
    return ok("{\"ok\":true}");
  }
  if (cmd == "safeGraphicsToggle" || cmd == "safeGraphicsState") {
    CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
    bool on = st->HasKey("safe_graphics") && st->GetType("safe_graphics") == VTYPE_BOOL && st->GetBool("safe_graphics");
    if (cmd == "safeGraphicsToggle") { if (!from_chrome) return false; on = !on; st->SetBool("safe_graphics", on); store_.Save(); }
    return ok("{\"on\":" + std::string(on ? "true" : "false") + ",\"message\":" + JsonEscape(on ? "Safe graphics is on: the browser draws with the processor, not the graphics card. Restart SPS Browser to apply." : "Safe graphics is off: the graphics card is used again. Restart SPS Browser to apply.") + "}");
  }
  if (cmd == "nameWindow") {
    if (!from_chrome) return false;
    std::string n = StrOf(m, "name");
    n.erase(std::remove_if(n.begin(), n.end(), [](unsigned char c) { return c < 32; }), n.end());
    window_name_ = n.substr(0, 40);
    UpdateWindowTitle();
    return ok("{\"ok\":true}");
  }
  if (cmd == "shopSearch") {   // the shopping helper: coupon and price-history searches for the page in front, opened as normal web searches
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    if (!t || !t->internal.empty() || !WebUrl(t->url)) { Notice("Open a shopping page first", "", true); return ok("{}"); }
    std::string q = HostPart(t->url);
    if (q.rfind("www.", 0) == 0) q = q.substr(4);
    const std::string kind = StrOf(m, "kind");
    const std::string terms = kind == "history" ? (t->priv ? q : t->title) + " price history" : q + " coupon codes";
    OpenTab("https://www.google.com/search?q=" + CefURIEncode(terms, false).ToString(), true, t->priv);
    return ok("{}");
  }
  if (cmd == "openTools") {   // sps://tools opened at a section (media, prices, journeys, backup, import, internals)
    if (!from_chrome) return false;
    const std::string sec = StrOf(m, "section");
    static const std::set<std::string> ok_sec = {"media", "prices", "journeys", "backup", "import", "internals"};
    Tab* cur = ById(active_);
    if (cur && cur->internal.empty() && WebUrl(cur->url) && !cur->priv) tools_src_ = cur->id;
    OpenTab("sps://tools" + (ok_sec.count(sec) ? "#" + sec : ""), true, cur && cur->priv);
    return ok("{}");
  }
  if (cmd == "profileDelete") {
    const std::string name = StrOf(m, "name");
    if (name.empty() || name == "Default") return ok("{\"ok\":false,\"message\":\"The Default profile cannot be removed.\"}");
    Store& gs = GlobalStore();
    CefRefPtr<CefListValue> l = ListOf(gs.Get("profiles")), keep = CefListValue::Create();
    for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_STRING && l->GetString(i).ToString() != name) keep->SetString(keep->GetSize(), l->GetString(i));
    gs.Set("profiles", ListVal(keep));
    CefRefPtr<CefValue> ev = gs.Get("profile_emails");
    if (ev && ev->GetType() == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> ed = ev->GetDictionary()->Copy(false);
      ed->Remove(name);
      CefRefPtr<CefValue> nev = CefValue::Create();
      nev->SetDictionary(ed);
      gs.Set("profile_emails", nev);
    }
    gs.Save();
    auto open = Shell::OpenProfiles();
    if (std::find(open.begin(), open.end(), name) == open.end()) GlobalProfileStores().erase(name);
    return ok("{\"ok\":true}");
  }
  return false;
}

bool Shell::DefaultBrowserWasSeen() {
  CefRefPtr<CefValue> v = store_.Get("default_browser_seen");
  return v && v->GetType() == VTYPE_BOOL && v->GetBool();
}
void Shell::DefaultBrowserSeen() {
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetBool(true);
  store_.Set("default_browser_seen", v);
  store_.Save();
}
// Like the Python browser: once, a few seconds after the first start, if SPS Browser is not the default yet.  The bar hides itself after 20 s.
void Shell::DefaultBrowserPrompt() {
  if (!SettingBool("default_browser_check") || DefaultBrowserWasSeen()) return;
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<Shell> shell) {
    const platform::DefaultBrowserInfo i = platform::QueryDefaultBrowser();
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> sh, bool supported, bool is_default) {
      if (is_default) { sh->DefaultBrowserSeen(); return; }
      if (!supported) return;
      sh->EmitBar("defbrowser", "perm", "SPS Browser is not your default browser.", {"Set as default", "Not now"});
      CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s2) { s2->EmitTo(s2->chrome_view_, "barHide", "{\"id\":\"defbrowser\"}"); }, sh), 20000);
    }, shell, i.supported, i.is_default));
  }, CefRefPtr<Shell>(this)));
}

std::string NormalizeOsTarget(const std::string& raw) {
  std::string a = raw;
  while (!a.empty() && (a.back() == ' ' || a.back() == '\r' || a.back() == '\n')) a.pop_back();
  size_t b = 0;
  while (b < a.size() && a[b] == ' ') ++b;
  a = a.substr(b);
  if (a.empty() || a[0] == '-' || a.size() > 8192) return "";
  std::string low = a;
  for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const char* sch : {"http://", "https://", "ftp://", "sps://"}) if (low.rfind(sch, 0) == 0) return a;
  static const std::set<std::string> kTypes = {"html", "htm", "xhtml", "xht", "mhtml", "mht", "pdf", "txt", "json", "xml", "svg", "png", "jpg", "jpeg", "jfif", "gif", "webp",
                                               "avif", "bmp", "ico", "mp3", "m4a", "aac", "ogg", "oga", "opus", "wav", "flac", "mp4", "m4v", "webm", "mkv", "mov", "ogv"};
  std::string path = a;
  if (low.rfind("file://", 0) == 0) {   // file:///C:/dir/a.pdf  or  file:///home/u/a.pdf  (percent-decoded)
    path = a.substr(7);
    if (!path.empty() && path[0] == '/' && path.size() > 2 && path[2] == ':') path = path.substr(1);
    path = CefURIDecode(path, false, UU_NORMAL).ToString();
  }
  for (char& c : path) if (c == '\\') c = '/';
  const size_t dot = path.rfind('.'), slash = path.rfind('/');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
    // not a file name: "example.com" typed or dropped as text -> a web address
    if (path.find('/') == std::string::npos && path.find(' ') == std::string::npos && path.find('.') != std::string::npos) return "https://" + path;
    return "";
  }
  std::string ext = path.substr(dot + 1);
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (!kTypes.count(ext)) return "";
  if (!platform::FileExists(path)) return "";
  return platform::FileUrl(path);
}

void Shell::OpenFromOs(const std::string& target) {
  auto to_front = [this]() {
    if (!window_) return;
    if (window_->IsMinimized()) window_->Restore();
    window_->Show();
    window_->Activate();
    window_->BringToTop();
  };
  if (target.empty()) { to_front(); return; }   // a plain second start: only bring the window forward
  const std::string url = NormalizeOsTarget(target);
  if (url.empty()) { Notice("SPS Browser cannot open this", "Only web links, web pages, PDF, images, audio and video are opened from other programs.", true); to_front(); return; }
  OpenTab(url, true, false);
  to_front();
}
}  // namespace sps
