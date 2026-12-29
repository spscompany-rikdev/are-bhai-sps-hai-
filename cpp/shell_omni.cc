// Address bar helpers in the browser process: keyword searches (search_shortcuts + custom_search_engines), several searches at once
// (multi_search) and web suggestions (search_suggestions).  The drop-down itself is in ui/assets/omnibox.js.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cctype>
#include <map>
#include <set>
#include <vector>

#include "include/cef_parser.h"
#include "pages.h"
#include "shell.h"
#include "update_check.h"

namespace sps {
namespace {
std::string HostOfUrl(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  const size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  for (auto& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return h;
}
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string Fill(const std::string& tmpl, const std::string& q) {   // %s or {q} inside the template, otherwise the query is appended
  const std::string enc = PctEncode(q);
  for (const char* tag : {"%s", "{q}", "{searchTerms}"}) {
    const size_t p = tmpl.find(tag);
    if (p != std::string::npos) return tmpl.substr(0, p) + enc + tmpl.substr(p + std::string(tag).size());
  }
  return tmpl + enc;
}
bool WebTemplate(const std::string& t) { return t.size() < 400 && (t.rfind("https://", 0) == 0 || t.rfind("http://", 0) == 0); }
}  // namespace

// "wiki cats" → the address of the engine whose keyword is "wiki"; empty when the first word is not a keyword.
std::string Shell::ResolveKeyword(const std::string& text) {
  const size_t sp = text.find(' ');
  if (sp == std::string::npos || sp == 0) return "";
  const std::string word = Lower(text.substr(0, sp));
  std::string rest = text.substr(sp + 1);
  while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
  if (rest.empty()) return "";
  CefRefPtr<CefDictionaryValue> engines = store_.Dict("settings")->HasKey("custom_search_engines") && store_.Dict("settings")->GetType("custom_search_engines") == VTYPE_DICTIONARY
                                              ? store_.Dict("settings")->GetDictionary("custom_search_engines") : CefDictionaryValue::Create();
  CefRefPtr<CefDictionaryValue> short_ = store_.Dict("settings")->HasKey("search_shortcuts") && store_.Dict("settings")->GetType("search_shortcuts") == VTYPE_DICTIONARY
                                             ? store_.Dict("settings")->GetDictionary("search_shortcuts") : CefDictionaryValue::Create();
  CefDictionaryValue::KeyList keys;
  short_->GetKeys(keys);
  for (const auto& name : keys) {   // shortcut: engine name -> keyword
    if (short_->GetType(name) != VTYPE_STRING || Lower(short_->GetString(name).ToString()) != word) continue;
    if (engines->HasKey(name) && engines->GetType(name) == VTYPE_STRING && WebTemplate(engines->GetString(name).ToString())) return Fill(engines->GetString(name).ToString(), rest);
  }
  engines->GetKeys(keys);
  for (const auto& name : keys)      // or the engine's own name
    if (Lower(name) == word && engines->GetType(name) == VTYPE_STRING && WebTemplate(engines->GetString(name).ToString())) return Fill(engines->GetString(name).ToString(), rest);
  return "";
}

// Typed text that holds several searches separated by " | ": the first stays here, the others open in new tabs.
std::vector<std::string> Shell::SplitMultiSearch(const std::string& text) {
  std::vector<std::string> out;
  if (!SettingBool("multi_search") || text.find(" | ") == std::string::npos) return out;
  size_t p = 0;
  while (p <= text.size()) {
    size_t e = text.find(" | ", p);
    std::string part = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
    while (!part.empty() && part.front() == ' ') part.erase(part.begin());
    while (!part.empty() && part.back() == ' ') part.pop_back();
    if (!part.empty()) out.push_back(part);
    if (e == std::string::npos) break;
    p = e + 3;
  }
  if (out.size() > 6) out.resize(6);
  if (out.size() < 2) out.clear();
  return out;
}

// Web suggestions from the search engine you chose (only the first word list is read).  Sends what you type to that engine: the setting
// search_suggestions controls it.  Private tabs never ask.
bool Shell::OmniSuggest(const std::string& q, bool priv, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  std::string tq = q;
  while (!tq.empty() && std::isspace(static_cast<unsigned char>(tq.front()))) tq.erase(tq.begin());
  while (!tq.empty() && std::isspace(static_cast<unsigned char>(tq.back()))) tq.pop_back();
  if (!SettingBool("search_suggestions") || priv || tq.empty() || tq.size() > 120 || tq.find("://") != std::string::npos) { cb->Success("{\"s\":[]}"); return true; }
  std::string eng = Lower(SettingStr("search_engine"));
  if (eng.empty()) eng = "https://www.google.com/search?q=";
  std::string url;
  if (eng.find("duckduckgo") != std::string::npos) url = "https://duckduckgo.com/ac/?type=list&q=";
  else if (eng.find("google.") != std::string::npos) url = "https://suggestqueries.google.com/complete/search?client=firefox&q=";
  else if (eng.find("bing.") != std::string::npos) url = "https://api.bing.com/osjson.aspx?query=";
  else if (eng.find("brave.") != std::string::npos) url = "https://search.brave.com/api/suggest?q=";
  else if (eng.find("ecosia.") != std::string::npos) url = "https://ac.ecosia.org/autocomplete?type=list&q=";
  if (url.empty()) { cb->Success("{\"s\":[]}"); return true; }
  FetchText(url + PctEncode(tq), 64 * 1024, [cb](bool good, const std::string& body) {
    std::string out = "[";
    if (good) {
      std::string clean = body;
      if (clean.size() >= 3 && static_cast<unsigned char>(clean[0]) == 0xEF && static_cast<unsigned char>(clean[1]) == 0xBB && static_cast<unsigned char>(clean[2]) == 0xBF) clean.erase(0, 3);
      CefRefPtr<CefValue> v = CefParseJSON(clean, JSON_PARSER_RFC);   // OpenSearch: ["query",["a","b",...]]
      if (v && v->GetType() == VTYPE_LIST && v->GetList()->GetSize() >= 2 && v->GetList()->GetType(1) == VTYPE_LIST) {
        auto l = v->GetList()->GetList(1);
        int n = 0;
        for (size_t i = 0; i < l->GetSize() && n < 8; ++i)
          if (l->GetType(i) == VTYPE_STRING && l->GetString(i).size() < 200) { out += std::string(n ? "," : "") + JsonEscape(l->GetString(i).ToString()); ++n; }
      }
    }
    cb->Success("{\"s\":" + out + "]}");
  });
  return true;
}

// ----- new-tab page helpers -----
// The custom page (setting custom_new_tab_html): either HTML text typed into the setting or the path of a local .html file.  Shown in a sandboxed frame.
std::string Shell::CustomNewTabHtml() {
  std::string v = SettingStr("custom_new_tab_html");
  while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin());
  if (v.empty()) return "";
  if (v[0] == '<') return v.size() > 512 * 1024 ? "" : v;
  while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.pop_back();
  const std::string low = Lower(v);
  if (low.size() < 6 || (low.compare(low.size() - 5, 5, ".html") != 0 && low.compare(low.size() - 4, 4, ".htm") != 0)) return "";
  std::ifstream f(v, std::ios::binary);
  if (!f) return "";
  std::string body((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return body.size() > 512 * 1024 ? "" : body;
}

// Weather for the new-tab widget (open-meteo.com, no key).  Only the city you typed is sent.  Answers are kept for 30 minutes.
bool Shell::WeatherLookup(const std::string& city, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  if (city.empty() || city.size() > 80) { cb->Success("{\"ok\":false}"); return true; }
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (weather_city_ == city && now - weather_at_ < 1800 && !weather_json_.empty()) { cb->Success(weather_json_); return true; }
  CefRefPtr<Shell> self(this);
  FetchText("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" + PctEncode(city), 64 * 1024, [self, cb, city, now](bool good, const std::string& body) {
    CefRefPtr<CefValue> v = good ? CefParseJSON(body, JSON_PARSER_RFC) : nullptr;
    if (!v || v->GetType() != VTYPE_DICTIONARY || !v->GetDictionary()->HasKey("results") || v->GetDictionary()->GetType("results") != VTYPE_LIST || v->GetDictionary()->GetList("results")->GetSize() == 0) { cb->Success("{\"ok\":false}"); return; }
    auto r = v->GetDictionary()->GetList("results")->GetDictionary(0);
    const double lat = r->GetDouble("latitude"), lon = r->GetDouble("longitude");
    const std::string name = r->GetType("name") == VTYPE_STRING ? r->GetString("name").ToString() : city;
    char q[96];
    std::snprintf(q, sizeof q, "latitude=%.3f&longitude=%.3f", lat, lon);
    FetchText(std::string("https://api.open-meteo.com/v1/forecast?current=temperature_2m,weather_code,apparent_temperature,relative_humidity_2m,wind_speed_10m&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto&") + q, 64 * 1024, [self, cb, city, name, now](bool good2, const std::string& body2) {
      CefRefPtr<CefValue> w = good2 ? CefParseJSON(body2, JSON_PARSER_RFC) : nullptr;
      if (!w || w->GetType() != VTYPE_DICTIONARY || !w->GetDictionary()->HasKey("current") || w->GetDictionary()->GetType("current") != VTYPE_DICTIONARY) { cb->Success("{\"ok\":false}"); return; }
      auto cur = w->GetDictionary()->GetDictionary("current");
      const int code = cur->GetInt("weather_code");
      const char* text = code == 0 ? "Clear" : code <= 3 ? "Partly cloudy" : code <= 48 ? "Fog" : code <= 57 ? "Drizzle" : code <= 67 ? "Rain" : code <= 77 ? "Snow" : code <= 82 ? "Showers" : code <= 86 ? "Snow showers" : "Thunderstorm";
      char t[32];
      std::snprintf(t, sizeof t, "%.1f", cur->GetDouble("temperature_2m"));
      char extra[200];
      double hi = 0, lo = 0;
      if (w->GetDictionary()->HasKey("daily") && w->GetDictionary()->GetType("daily") == VTYPE_DICTIONARY) {
        auto dd = w->GetDictionary()->GetDictionary("daily");
        if (dd->HasKey("temperature_2m_max") && dd->GetType("temperature_2m_max") == VTYPE_LIST && dd->GetList("temperature_2m_max")->GetSize()) hi = dd->GetList("temperature_2m_max")->GetDouble(0);
        if (dd->HasKey("temperature_2m_min") && dd->GetType("temperature_2m_min") == VTYPE_LIST && dd->GetList("temperature_2m_min")->GetSize()) lo = dd->GetList("temperature_2m_min")->GetDouble(0);
      }
      std::snprintf(extra, sizeof extra, ",\"feels\":%.0f,\"humidity\":%d,\"wind\":%.0f,\"hi\":%.0f,\"lo\":%.0f,\"code\":%d", cur->GetDouble("apparent_temperature"), cur->GetInt("relative_humidity_2m"), cur->GetDouble("wind_speed_10m"), hi, lo, code);
      self->weather_json_ = std::string("{\"ok\":true,\"temp\":") + t + extra + ",\"text\":" + JsonEscape(text) + ",\"city\":" + JsonEscape(name) + "}";
      self->weather_city_ = city;
      self->weather_at_ = now;
      cb->Success(self->weather_json_);
    });
  });
  return true;
}

// ----- saved form entries (save_form_data, form_autofill, address_autofill_enabled) -----
namespace {
bool SensitiveKey(const std::string& k) {
  static const char* bad[] = {"pass", "pwd", "pin", "otp", "cvv", "cvc", "card", "cc-", "ssn", "secret", "token", "captcha", "code", "security", "iban", "account", "csrf", "nonce"};
  for (const char* b : bad) if (k.find(b) != std::string::npos) return true;
  return false;
}
bool AddressKey(const std::string& k) {
  static const char* addr[] = {"name", "email", "mail", "phone", "tel", "mobile", "address", "addr", "street", "city", "state", "zip", "postal", "country", "org", "company"};
  for (const char* a : addr) if (k.find(a) != std::string::npos) return true;
  return false;
}
bool KeyChars(const std::string& k) {
  if (k.empty() || k.size() > 40) return false;
  for (unsigned char c : k) if (!(std::islower(c) || std::isdigit(c) || c == '_' || c == '-' || c == '.')) return false;
  return true;
}
}  // namespace

// Called with the JSON the guard script sends on form submit: {"f":[["key","value"],...]}.  Not saved from private tabs.
void Shell::FormSeen(Tab* t, const std::string& json) {
  if (!SettingBool("save_form_data") || t->priv || json.size() > 6000 || !t->internal.empty()) return;
  const std::string host = HostOfUrl(t->url);
  if (host.empty()) return;
  CefRefPtr<CefValue> v = CefParseJSON(json, JSON_PARSER_RFC);
  if (!v || v->GetType() != VTYPE_DICTIONARY || !v->GetDictionary()->HasKey("f") || v->GetDictionary()->GetType("f") != VTYPE_LIST) return;
  auto rows = v->GetDictionary()->GetList("f");
  CefRefPtr<CefDictionaryValue> all = store_.Dict("forms");
  CefRefPtr<CefDictionaryValue> site = all->HasKey(host) && all->GetType(host) == VTYPE_DICTIONARY ? all->GetDictionary(host)->Copy(false) : CefDictionaryValue::Create();
  for (size_t i = 0; i < rows->GetSize() && i < 24; ++i) {
    if (rows->GetType(i) != VTYPE_LIST) continue;
    auto row = rows->GetList(i);
    if (row->GetSize() != 2 || row->GetType(0) != VTYPE_STRING || row->GetType(1) != VTYPE_STRING) continue;
    const std::string key = row->GetString(0).ToString(), val = row->GetString(1).ToString();
    if (!KeyChars(key) || SensitiveKey(key) || val.empty() || val.size() > 200 || val.find('\n') != std::string::npos) continue;
    if (AddressKey(key) && !SettingBool("address_autofill_enabled")) continue;
    CefRefPtr<CefListValue> old = site->HasKey(key) && site->GetType(key) == VTYPE_LIST ? site->GetList(key) : CefListValue::Create();
    CefRefPtr<CefListValue> out = CefListValue::Create();
    out->SetString(0, val);
    for (size_t j = 0; j < old->GetSize() && out->GetSize() < 8; ++j) if (old->GetType(j) == VTYPE_STRING && old->GetString(j).ToString() != val) out->SetString(out->GetSize(), old->GetString(j));
    site->SetList(key, out);
  }
  if (!all->HasKey(host) && all->GetSize() >= 300) { CefDictionaryValue::KeyList ks; all->GetKeys(ks); if (!ks.empty()) all->Remove(ks.front()); }
  all->SetDictionary(host, site);
  store_.Save();
}

// The saved entries of one host as JSON {"key":["v1","v2"]} for the guard script (datalist suggestions).
std::string Shell::FormsFor(const std::string& host) {
  CefRefPtr<CefDictionaryValue> all = store_.Dict("forms");
  if (!all->HasKey(host) || all->GetType(host) != VTYPE_DICTIONARY) return "{}";
  CefRefPtr<CefDictionaryValue> site = all->GetDictionary(host)->Copy(false);
  CefDictionaryValue::KeyList ks;
  site->GetKeys(ks);
  if (!SettingBool("address_autofill_enabled")) for (const auto& k : ks) if (AddressKey(k)) site->Remove(k);
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(site);
  return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
}

// "lang:<page language>|<your language>" from the guard script: offer a translation when they differ.
void Shell::LangSeen(Tab* t, const std::string& arg) {
  if (!SettingBool("auto_translate_offer")) return;
  const size_t bar = arg.find('|');
  if (bar == std::string::npos || arg.size() > 40) return;
  auto primary = [](std::string s) { std::string o; for (char c : s) { if (c == '-' || c == '_') break; if (std::isalpha(static_cast<unsigned char>(c))) o.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c)))); } return o; };
  const std::string page = primary(arg.substr(0, bar)), mine = primary(arg.substr(bar + 1));
  const std::string host = HostOfUrl(t->url);
  if (page.size() < 2 || page.size() > 3 || mine.size() < 2 || mine.size() > 3 || page == mine || page == "und" || page == "zxx" || host.empty() || translate_offered_.count(host + "|" + page)) return;
  translate_offered_.insert(host + "|" + page);
  pending_translate_ = "https://translate.google.com/translate?sl=" + page + "&tl=" + mine + "&u=" + PctEncode(t->url);
  EmitBar("translate", "translate", "This page looks like it is in " + page + ". Translate it to " + mine + "? (the address goes to Google Translate)", {"Translate", "Not now"});
}

// ----- new-tab page: data feed, tiles and keyword list -----
namespace {
bool PlainWebUrl(const std::string& u) {
  if (u.size() < 10 || u.size() > 2000) return false;
  if (u.rfind("https://", 0) != 0 && u.rfind("http://", 0) != 0) return false;
  for (unsigned char c : u) if (c <= 32 || c == 127) return false;
  return true;
}
std::string OriginRoot(const std::string& u) {   // "https://host[:port]/" of a web address, lower case; empty when it is not one
  if (!PlainWebUrl(u)) return "";
  const size_t a = u.find("://") + 3;
  const size_t e = u.find_first_of("/?#", a);
  return Lower(u.substr(0, e == std::string::npos ? std::string::npos : e)) + "/";
}
std::string PlainText(const std::string& s, size_t max) {   // no control characters, trimmed, cut to max bytes (never inside a UTF-8 sequence)
  std::string o;
  for (unsigned char c : s) if (c >= 32 && c != 127) o.push_back(static_cast<char>(c));
  while (!o.empty() && o.front() == ' ') o.erase(o.begin());
  while (!o.empty() && o.back() == ' ') o.pop_back();
  if (o.size() > max) {
    size_t n = max;
    while (n > 0 && (static_cast<unsigned char>(o[n]) & 0xC0) == 0x80) --n;
    o.resize(n);
  }
  return o;
}
}  // namespace

// Keyword shortcuts for the address bar and the new-tab search box: [{"k":"wiki","n":"Wikipedia"}].
std::string Shell::OmniKeywordsJson() {
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  CefRefPtr<CefDictionaryValue> engines = st->HasKey("custom_search_engines") && st->GetType("custom_search_engines") == VTYPE_DICTIONARY ? st->GetDictionary("custom_search_engines") : CefDictionaryValue::Create();
  CefRefPtr<CefDictionaryValue> short_ = st->HasKey("search_shortcuts") && st->GetType("search_shortcuts") == VTYPE_DICTIONARY ? st->GetDictionary("search_shortcuts") : CefDictionaryValue::Create();
  CefRefPtr<CefListValue> out = CefListValue::Create();
  CefDictionaryValue::KeyList keys;
  short_->GetKeys(keys);
  for (const auto& name : keys) {
    if (short_->GetType(name) != VTYPE_STRING || !engines->HasKey(name) || engines->GetType(name) != VTYPE_STRING || !WebTemplate(engines->GetString(name).ToString())) continue;
    const std::string kw = Lower(short_->GetString(name).ToString());
    if (kw.empty() || kw.size() > 20 || kw.find(' ') != std::string::npos || out->GetSize() >= 40) continue;
    CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
    e->SetString("k", kw);
    e->SetString("n", PlainText(name.ToString(), 40));
    out->SetDictionary(out->GetSize(), e);
  }
  engines->GetKeys(keys);
  for (const auto& name : keys) {
    if (engines->GetType(name) != VTYPE_STRING || !WebTemplate(engines->GetString(name).ToString())) continue;
    const std::string kw = Lower(name.ToString());
    if (kw.empty() || kw.size() > 20 || kw.find(' ') != std::string::npos || out->GetSize() >= 40) continue;
    CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
    e->SetString("k", kw);
    e->SetString("n", PlainText(name.ToString(), 40));
    out->SetDictionary(out->GetSize(), e);
  }
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetList(out);
  return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
}

// Commands of the new-tab page (the page itself is never trusted; each command is checked here).
//   newtabData   everything the page draws: look settings, tiles, history/bookmark lists for the suggestion box, search keywords
//   newtabPin    {title,url}  add a pinned tile      newtabUnpin {url}  remove it      newtabHide {url}  hide a most-visited tile
// A private tab gets the look settings only: no history, no bookmarks, no tiles, and it cannot change anything.
bool Shell::NewTabCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, Tab* from, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  auto listSetting = [&](const char* key) {
    return st->HasKey(key) && st->GetType(key) == VTYPE_LIST ? st->GetList(key)->Copy() : CefListValue::Create();
  };
  auto strOf = [](CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : std::string(); };
  auto saveList = [&](const char* key, CefRefPtr<CefListValue> l) {
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetList(l);
    st->SetValue(key, v);
    store_.Save();
  };
  if (cmd == "newtabPin" || cmd == "newtabUnpin" || cmd == "newtabHide") {
    if (from->priv) { cb->Success("{\"ok\":false}"); return true; }
    const std::string url = strOf(m, "url");
    if (!PlainWebUrl(url)) { cb->Success("{\"ok\":false}"); return true; }
    CefRefPtr<CefListValue> pins = listSetting("newtab_pinned_sites");
    CefRefPtr<CefListValue> hidden = listSetting("newtab_hidden_sites");
    const std::string origin = OriginRoot(url);
    CefRefPtr<CefListValue> keep = CefListValue::Create();
    bool had = false;
    for (size_t i = 0; i < pins->GetSize(); ++i) {
      if (pins->GetType(i) != VTYPE_DICTIONARY) continue;
      if (strOf(pins->GetDictionary(i), "url") == url) { had = true; continue; }
      keep->SetDictionary(keep->GetSize(), pins->GetDictionary(i)->Copy(false));
    }
    if (cmd == "newtabPin") {
      if (keep->GetSize() >= 12) { cb->Success("{\"ok\":false,\"message\":\"At most 12 pinned sites.\"}"); return true; }
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("url", url);
      std::string title = PlainText(strOf(m, "title"), 60);
      if (title.empty()) title = HostOfUrl(url);
      e->SetString("title", title);
      keep->SetDictionary(keep->GetSize(), e);
      CefRefPtr<CefListValue> nh = CefListValue::Create();   // a pinned site is no longer hidden
      for (size_t i = 0; i < hidden->GetSize(); ++i) if (hidden->GetType(i) == VTYPE_STRING && hidden->GetString(i).ToString() != origin) nh->SetString(nh->GetSize(), hidden->GetString(i));
      saveList("newtab_hidden_sites", nh);
      saveList("newtab_pinned_sites", keep);
    } else if (cmd == "newtabUnpin") {
      saveList("newtab_pinned_sites", keep);
    } else {   // hide: a pinned tile is unpinned, a most-visited tile goes on the hidden list
      if (had) saveList("newtab_pinned_sites", keep);
      else {
        CefRefPtr<CefListValue> nh = CefListValue::Create();
        for (size_t i = 0; i < hidden->GetSize(); ++i) if (hidden->GetType(i) == VTYPE_STRING && hidden->GetString(i).ToString() != origin) nh->SetString(nh->GetSize(), hidden->GetString(i));
        nh->SetString(nh->GetSize(), origin);
        while (nh->GetSize() > 100) nh->Remove(0);
        saveList("newtab_hidden_sites", nh);
      }
    }
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "newtabOpen") {   // a link of the page (a headline, the weather) opens in a new tab; same privacy mode as the tab it came from
    const std::string url = strOf(m, "url");
    if (!PlainWebUrl(url)) { cb->Success("{\"ok\":false}"); return true; }
    OpenTab(url, true, from->priv);
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "newtabWeatherCity") {   // the small "add weather" prompt of the page
    const std::string city = PlainText(strOf(m, "city"), 80);
    if (from->priv || city.empty()) { cb->Success("{\"ok\":false}"); return true; }
    st->SetString("newtab_weather_city", city);
    st->SetBool("newtab_show_weather_widget", true);
    store_.Save();
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "newsFeed") return NewsFeed(from->priv, cb);
  if (cmd != "newtabData") return false;

  CefRefPtr<CefDictionaryValue> root = CefDictionaryValue::Create();
  root->SetBool("priv", from->priv);
  CefRefPtr<CefDictionaryValue> all = AllSettings();
  CefRefPtr<CefDictionaryValue> s = CefDictionaryValue::Create();
  for (const char* k : {"new_tab_page", "new_tab_show_search", "new_tab_show_shortcuts", "new_tab_show_stats", "newtab_show_greeting", "newtab_most_visited",
                        "new_tab_wallpaper", "newtab_classic_white", "newtab_nature_bg", "newtab_nature_style", "newtab_show_weather_widget", "newtab_weather_city", "newtab_show_news", "newtab_news_topic", "search_engine", "profile_display_name"})
    if (all->HasKey(k)) s->SetValue(k, all->GetValue(k)->Copy());
  root->SetDictionary("s", s);
  CefRefPtr<CefValue> ui = CefParseJSON(UiSettingsJson(), JSON_PARSER_RFC);
  if (ui && ui->GetType() == VTYPE_DICTIONARY) root->SetDictionary("ui", ui->GetDictionary());
  root->SetInt("blocked", static_cast<int>(blocked_total_));
  // the engine's name for the placeholder of the search box
  std::string eng = SettingStr("search_engine");
  if (eng.empty()) eng = "https://www.google.com/search?q=";
  const char* engine_name = eng.find("duckduckgo") != std::string::npos ? "DuckDuckGo" : eng.find("google.") != std::string::npos ? "Google" : eng.find("bing.") != std::string::npos ? "Bing" :
                            eng.find("brave.") != std::string::npos ? "Brave Search" : eng.find("startpage.") != std::string::npos ? "Startpage" : eng.find("ecosia.") != std::string::npos ? "Ecosia" : "the web";
  root->SetString("engine", engine_name);
  if (!from->priv) {
    CefRefPtr<CefListValue> tiles = CefListValue::Create();
    CefRefPtr<CefListValue> hist = CefListValue::Create();
    CefRefPtr<CefListValue> bms = CefListValue::Create();
    std::set<std::string> seen, hidden;
    CefRefPtr<CefListValue> hl = listSetting("newtab_hidden_sites");
    for (size_t i = 0; i < hl->GetSize(); ++i) if (hl->GetType(i) == VTYPE_STRING) hidden.insert(hl->GetString(i).ToString());
    if (SettingBool("new_tab_show_shortcuts")) {
      CefRefPtr<CefListValue> pins = listSetting("newtab_pinned_sites");
      for (size_t i = 0; i < pins->GetSize() && tiles->GetSize() < 12; ++i) {
        if (pins->GetType(i) != VTYPE_DICTIONARY) continue;
        const std::string url = strOf(pins->GetDictionary(i), "url");
        if (!PlainWebUrl(url)) continue;
        seen.insert(OriginRoot(url));
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", url);
        e->SetString("title", PlainText(strOf(pins->GetDictionary(i), "title"), 60));
        e->SetBool("pin", true);
        tiles->SetDictionary(tiles->GetSize(), e);
      }
    }
    CefRefPtr<CefValue> hv = store_.Get("history");
    CefRefPtr<CefListValue> hl2 = hv && hv->GetType() == VTYPE_LIST ? hv->GetList() : CefListValue::Create();
    // most visited: count the visits of every site (origin) in the history, newest title wins
    struct Site { int n = 0; size_t last = 0; std::string title; };
    std::map<std::string, Site> sites;
    for (size_t i = 0; i < hl2->GetSize(); ++i) {
      if (hl2->GetType(i) != VTYPE_DICTIONARY) continue;
      auto d = hl2->GetDictionary(i);
      const std::string url = strOf(d, "url");
      const std::string o = OriginRoot(url);
      if (o.empty()) continue;
      Site& si = sites[o];
      si.n++;
      si.last = i;
      const std::string t = PlainText(strOf(d, "title"), 60);
      const size_t a = url.find("://") + 3, e = url.find_first_of("/?#", a);
      if (!t.empty() && (e == std::string::npos || url.size() - e <= 1 || si.title.empty())) si.title = t;
    }
    if (SettingBool("new_tab_show_shortcuts") && SettingBool("newtab_most_visited")) {
      std::vector<std::pair<std::string, Site>> v(sites.begin(), sites.end());
      std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.n != b.second.n ? a.second.n > b.second.n : a.second.last > b.second.last; });
      for (const auto& kv : v) {
        if (tiles->GetSize() >= 10) break;
        if (hidden.count(kv.first) || seen.count(kv.first)) continue;
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", kv.first);
        e->SetString("title", kv.second.title);
        e->SetBool("pin", false);
        tiles->SetDictionary(tiles->GetSize(), e);
      }
    }
    if (tiles->GetSize() == 0 && SettingBool("new_tab_show_shortcuts") && SettingBool("newtab_most_visited")) {   // a new profile has no history yet: three well-known starting points (hideable like any tile)
      static const char* start[][2] = {{"Wikipedia", "https://www.wikipedia.org/"}, {"OpenStreetMap", "https://www.openstreetmap.org/"}, {"GitHub", "https://github.com/"}};
      for (const auto& d : start) {
        if (hidden.count(OriginRoot(d[1]))) continue;
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", d[1]);
        e->SetString("title", d[0]);
        e->SetBool("pin", false);
        tiles->SetDictionary(tiles->GetSize(), e);
      }
    }
    const size_t from_i = hl2->GetSize() > 300 ? hl2->GetSize() - 300 : 0;
    for (size_t i = from_i; i < hl2->GetSize(); ++i) {
      if (hl2->GetType(i) != VTYPE_DICTIONARY) continue;
      auto d = hl2->GetDictionary(i);
      const std::string url = strOf(d, "url");
      if (!PlainWebUrl(url)) continue;
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("url", url);
      e->SetString("title", PlainText(strOf(d, "title"), 100));
      hist->SetDictionary(hist->GetSize(), e);
    }
    CefRefPtr<CefValue> bv = store_.Get("bookmarks");
    CefRefPtr<CefListValue> bl = bv && bv->GetType() == VTYPE_LIST ? bv->GetList() : CefListValue::Create();
    for (size_t i = 0; i < bl->GetSize() && bms->GetSize() < 400; ++i) {
      if (bl->GetType(i) != VTYPE_DICTIONARY) continue;
      auto d = bl->GetDictionary(i);
      const std::string url = strOf(d, "url");
      if (!PlainWebUrl(url)) continue;
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("url", url);
      e->SetString("title", PlainText(strOf(d, "title"), 100));
      bms->SetDictionary(bms->GetSize(), e);
    }
    root->SetList("tiles", tiles);
    root->SetList("hist", hist);
    root->SetList("bm", bms);
    CefRefPtr<CefValue> kw = CefParseJSON(OmniKeywordsJson(), JSON_PARSER_RFC);
    if (kw && kw->GetType() == VTYPE_LIST) root->SetList("kw", kw->GetList());
  }
  CefRefPtr<CefValue> out = CefValue::Create();
  out->SetDictionary(root);
  cb->Success(CefWriteJSON(out, JSON_WRITER_DEFAULT));
  return true;
}

// ----- Google News headlines for the new tab (RSS, no key; only on a normal tab; answers are kept for 15 minutes) -----
namespace {
std::string XmlText(std::string s) {   // CDATA and the five XML entities
  const size_t a = s.find("<![CDATA[");
  if (a != std::string::npos) { const size_t b = s.find("]]>", a); if (b != std::string::npos) s = s.substr(a + 9, b - a - 9); }
  static const std::pair<const char*, const char*> ents[] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&apos;", "'"}, {"&amp;", "&"}};
  for (const auto& e : ents) {
    size_t p = 0;
    const std::string from = e.first;
    while ((p = s.find(from, p)) != std::string::npos) { s.replace(p, from.size(), e.second); p += std::string(e.second).size(); }
  }
  return s;
}
std::string TagBody(const std::string& x, const char* tag, std::string* attrs = nullptr) {
  const std::string open = std::string("<") + tag;
  size_t a = x.find(open);
  while (a != std::string::npos && a + open.size() < x.size() && x[a + open.size()] != '>' && x[a + open.size()] != ' ') a = x.find(open, a + 1);
  if (a == std::string::npos) return "";
  const size_t gt = x.find('>', a);
  if (gt == std::string::npos) return "";
  if (attrs) *attrs = x.substr(a + open.size(), gt - a - open.size());
  const size_t e = x.find(std::string("</") + tag + ">", gt);
  return e == std::string::npos ? "" : x.substr(gt + 1, e - gt - 1);
}
long long RfcDateMs(const std::string& d) {   // "Sun, 22 Nov 2026 10:15:00 GMT" -> milliseconds since 1970; 0 when it cannot be read
  static const char* mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int day = 0, year = 0, h = 0, mi = 0, sec = 0;
  char mn[8] = {0};
  const size_t c = d.find(',');
  if (std::sscanf(d.c_str() + (c == std::string::npos ? 0 : c + 1), " %d %3s %d %d:%d:%d", &day, mn, &year, &h, &mi, &sec) < 5) return 0;
  int m = 0;
  for (int i = 0; i < 12; ++i) if (std::string(mn) == mon[i]) m = i + 1;
  if (!m || day < 1 || day > 31 || year < 1970) return 0;
  const long long y = year - (m <= 2), era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + day - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long long days = era * 146097 + doe - 719468;
  return ((days * 24 + h) * 60 + mi) * 60000LL + sec * 1000LL;
}
}  // namespace

bool Shell::NewsFeed(bool priv, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  if (priv || !SettingBool("newtab_show_news")) { cb->Success("{\"ok\":false}"); return true; }
  std::string region = SettingStr("newtab_news_region"), topic = SettingStr("newtab_news_topic");
  const size_t colon = region.find(':');
  std::string gl = colon == std::string::npos ? "US" : region.substr(0, colon), lang = colon == std::string::npos ? "en" : region.substr(colon + 1);
  for (char c : gl) if (!std::isupper(static_cast<unsigned char>(c))) gl = "US";
  for (char c : lang) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-')) lang = "en";
  static const char* topics[] = {"world", "nation", "business", "technology", "entertainment", "sports", "science", "health"};
  std::string path = "/rss";
  for (const char* t : topics) if (topic == t) { std::string up = t; for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); path = "/rss/headlines/section/topic/" + up; }
  const std::string hl = lang == "pt-419" ? "pt-419" : lang;
  const std::string ceid = gl + ":" + (lang == "pt-419" ? "pt-419" : lang);
  const std::string url = "https://news.google.com" + path + "?hl=" + hl + "&gl=" + gl + "&ceid=" + ceid;
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (news_key_ == url && now - news_at_ < 900 && !news_json_.empty()) { cb->Success(news_json_); return true; }
  CefRefPtr<Shell> self(this);
  FetchText(url, 1024 * 1024, [self, cb, url, now](bool good, const std::string& body) {
    if (!good) { cb->Success("{\"ok\":false}"); return; }
    CefRefPtr<CefListValue> items = CefListValue::Create();
    size_t pos = 0;
    while (items->GetSize() < 9) {
      const size_t a = body.find("<item>", pos);
      if (a == std::string::npos) break;
      const size_t b = body.find("</item>", a);
      if (b == std::string::npos) break;
      const std::string it = body.substr(a, b - a);
      pos = b + 7;
      std::string attrs;
      std::string title = XmlText(TagBody(it, "title")), link = XmlText(TagBody(it, "link"));
      std::string source = XmlText(TagBody(it, "source", &attrs));
      if (source.empty()) { const size_t d = title.rfind(" - "); if (d != std::string::npos) source = title.substr(d + 3); }
      const size_t d = title.rfind(" - ");
      if (d != std::string::npos && !source.empty() && title.substr(d + 3) == source) title = title.substr(0, d);
      if (title.empty() || !PlainWebUrl(link)) continue;
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("t", PlainText(title, 220));
      e->SetString("u", link);
      e->SetString("s", PlainText(source, 60));
      e->SetDouble("d", static_cast<double>(RfcDateMs(XmlText(TagBody(it, "pubDate")))));
      items->SetDictionary(items->GetSize(), e);
    }
    if (!items->GetSize()) { cb->Success("{\"ok\":false}"); return; }
    CefRefPtr<CefDictionaryValue> root = CefDictionaryValue::Create();
    root->SetBool("ok", true);
    root->SetList("items", items);
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetDictionary(root);
    self->news_json_ = CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
    self->news_key_ = url;
    self->news_at_ = now;
    cb->Success(self->news_json_);
  });
  return true;
}

}  // namespace sps
