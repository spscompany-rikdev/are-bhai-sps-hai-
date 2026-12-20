// Settings engine: every setting in settings_gen.h is read/validated/stored here, then applied (preferences, lockdown, guard config, per-site rules,
// request filtering).  Which setting is enforced where is listed in docs/SETTINGS.md (tags live / restart / guard / ui / saved).
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "include/cef_parser.h"
#include "app.h"
#include "include/cef_task.h"
#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "platform.h"
#include "settings_gen.h"
#include "shell.h"

namespace sps {
namespace {
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

const SettingDef* FindDef(const std::string& key) {
  for (int i = 0; i < kSettingDefCount; ++i) if (key == kSettingDefs[i].key) return &kSettingDefs[i];
  return nullptr;
}
bool ChoiceOk(const SettingDef& d, const std::string& v) {
  const std::string ch = d.choices;
  if (ch.empty()) return true;
  size_t a = 0;
  while (a <= ch.size()) {
    size_t e = ch.find('|', a);
    if (e == std::string::npos) e = ch.size();
    if (ch.substr(a, e - a) == v) return true;
    a = e + 1;
  }
  return false;
}
// Keys whose string value is a free list/URL/path (the catalog "choices" are only suggestions for them).
bool FreeText(const std::string& k) { return k == "search_engine" || k == "user_agent" || k == "homepage" || k == "dns_over_https_url" || k == "custom_theme" || k == "accent_color"; }

std::string HostOfUrl(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return Lower(h);
}
bool SiteHostOk(const std::string& h) {
  if (h.empty() || h.size() > 253) return false;
  return std::all_of(h.begin(), h.end(), [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-' || c == '_' || c == ':' || c == '[' || c == ']'; });
}
bool HostIsOrUnder(const std::string& host, const std::string& rule) {
  return host == rule || (host.size() > rule.size() && host.compare(host.size() - rule.size(), rule.size(), rule) == 0 && host[host.size() - rule.size() - 1] == '.');
}
const char* kSiteKeys[] = {"js", "images", "popups", "notifications", "camera", "mic", "geolocation", "cookies", "autoplay", "adblock", "css", "zoom", "fingerprint", "sound", "midi", "sensors", "clipboard", "screen", "fonts", "downloads", "filesystem", "protocol", "insecure", "usb", "serial", "hid", "bluetooth", "bt_scan", "bgsync", "payment", "ads", "idle", "windows", "wake", "storage_access", "jit", "vr", "ar", "ptz", "autodark", "federated", "persistent"};
bool SiteKeyOk(const std::string& k) { return std::any_of(std::begin(kSiteKeys), std::end(kSiteKeys), [&](const char* s) { return k == s; }); }

// Preference helpers: only set what this CEF build allows.
void SetPref(CefRefPtr<CefRequestContext> ctx, const char* name, CefRefPtr<CefValue> v) {
  CefString err;
  if (ctx->CanSetPreference(name)) ctx->SetPreference(name, v, err);
}
void PrefBool(CefRefPtr<CefRequestContext> c, const char* n, bool b) { auto v = CefValue::Create(); v->SetBool(b); SetPref(c, n, v); }
void PrefInt(CefRefPtr<CefRequestContext> c, const char* n, int i) { auto v = CefValue::Create(); v->SetInt(i); SetPref(c, n, v); }
void PrefStr(CefRefPtr<CefRequestContext> c, const char* n, const std::string& s) { auto v = CefValue::Create(); v->SetString(s); SetPref(c, n, v); }

// SetContentSetting exists only in newer CEF builds: pick it up when present, otherwise the request-level fallback in FilterRequest() does the job.
template <class C>
auto SetContentRule(C& c, const std::string& url, int type, int value, int) -> decltype(c.SetContentSetting(url, url, static_cast<cef_content_setting_types_t>(type), static_cast<cef_content_setting_values_t>(value)), void()) {
  c.SetContentSetting(url, url, static_cast<cef_content_setting_types_t>(type), static_cast<cef_content_setting_values_t>(value));
}
template <class C>
void SetContentRule(C&, const std::string&, int, int, long) {}
}  // namespace

// ---------------------------------------------------------------- reading
bool Shell::SettingBool(const std::string& key) {
  std::lock_guard<std::recursive_mutex> lk(store_.Mutex());
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  if (s && s->IsValid() && s->HasKey(key) && s->GetType(key) == VTYPE_BOOL) return s->GetBool(key);
  const SettingDef* d = FindDef(key);
  return d ? d->defb : false;
}
double Shell::SettingNum(const std::string& key) {
  std::lock_guard<std::recursive_mutex> lk(store_.Mutex());
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  if (s && s->IsValid() && s->HasKey(key)) {
    if (s->GetType(key) == VTYPE_INT) return s->GetInt(key);
    if (s->GetType(key) == VTYPE_DOUBLE) return s->GetDouble(key);
  }
  const SettingDef* d = FindDef(key);
  return d ? d->defn : 0;
}
std::string Shell::SettingStr(const std::string& key) {
  std::lock_guard<std::recursive_mutex> lk(store_.Mutex());
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  if (s && s->IsValid() && s->HasKey(key) && s->GetType(key) == VTYPE_STRING) return s->GetString(key).ToString();
  const SettingDef* d = FindDef(key);
  return d ? d->defs : "";
}

CefRefPtr<CefDictionaryValue> Shell::AllSettings() {
  CefRefPtr<CefDictionaryValue> out = CefDictionaryValue::Create();
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  for (int i = 0; i < kSettingDefCount; ++i) {
    const SettingDef& d = kSettingDefs[i];
    switch (d.type) {
      case kBool: out->SetBool(d.key, SettingBool(d.key)); break;
      case kInt: out->SetInt(d.key, static_cast<int>(SettingNum(d.key))); break;
      case kNum: out->SetDouble(d.key, SettingNum(d.key)); break;
      case kStr: out->SetString(d.key, SettingStr(d.key)); break;
      case kJson: {
        CefRefPtr<CefValue> v = st->HasKey(d.key) ? st->GetValue(d.key)->Copy() : CefParseJSON(d.defs[0] ? d.defs : "{}", JSON_PARSER_RFC);
        out->SetValue(d.key, v ? v : CefValue::Create());
        break;
      }
    }
  }
  // keys outside the catalog that the shell keeps in the same dictionary (agent, proxy, tab sleep ...)
  for (const char* k : {"agent_enabled", "ai_url", "ai_model", "proxy_mode", "proxy_server", "tab_sleep_minutes"}) {
    if (st->HasKey(k)) out->SetValue(k, st->GetValue(k)->Copy());
  }
  if (!out->HasKey("proxy_mode")) out->SetString("proxy_mode", "system");
  if (!out->HasKey("proxy_server")) out->SetString("proxy_server", "");
  if (!out->HasKey("tab_sleep_minutes")) out->SetInt("tab_sleep_minutes", 0);
  if (!out->HasKey("agent_enabled")) out->SetBool("agent_enabled", false);
  return out;
}

// ---------------------------------------------------------------- lockdown
void Shell::SyncLockdown() {
  LockdownSet(SettingBool("lockdown_mode"), SettingBool("lockdown_whitelist_only"), SettingBool("emergency_force_https"), SettingStr("lockdown_whitelist"),
              SettingStr("emergency_block_domains"));
}

// ---------------------------------------------------------------- per-site rules
CefRefPtr<CefDictionaryValue> Shell::SiteRuleFor(const std::string& host) {
  CefRefPtr<CefDictionaryValue> all = store_.Dict("site_rules");
  CefRefPtr<CefDictionaryValue> merged = CefDictionaryValue::Create();
  // the most specific rule wins: exact host first, then parents (a.b.com -> b.com)
  std::string h = host;
  std::vector<std::string> chain;
  while (!h.empty()) {
    chain.push_back(h);
    const size_t dot = h.find('.');
    if (dot == std::string::npos || h.find('.', dot + 1) == std::string::npos) break;
    h = h.substr(dot + 1);
  }
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    if (!all->HasKey(*it) || all->GetType(*it) != VTYPE_DICTIONARY) continue;
    CefRefPtr<CefDictionaryValue> r = all->GetDictionary(*it);
    CefDictionaryValue::KeyList keys;
    r->GetKeys(keys);
    for (auto& k : keys) merged->SetValue(k, r->GetValue(k)->Copy());
  }
  return merged;
}

std::string Shell::SiteMode(const std::string& host, const char* key) {
  CefRefPtr<CefDictionaryValue> r = SiteRuleFor(host);
  return Str(r, key);
}

void Shell::ApplySiteRules(const std::string& host) {
  if (host.empty()) return;
  CefRefPtr<CefDictionaryValue> rule = SiteRuleFor(host);
  auto val = [&](const char* k) { const std::string v = Str(rule, k); return v == "allow" ? 1 : v == "block" ? 2 : 0; };  // 0 = default
  const std::string url = "https://" + host + "/";
  std::vector<CefRefPtr<CefRequestContext>> all = {CefRequestContext::GetGlobalContext()};
  for (auto& kv : contexts_) all.push_back(kv.second);
  struct M { const char* key; int type; };
  const M map[] = {{"js", CEF_CONTENT_SETTING_TYPE_JAVASCRIPT}, {"images", CEF_CONTENT_SETTING_TYPE_IMAGES}, {"popups", CEF_CONTENT_SETTING_TYPE_POPUPS},
                   {"notifications", CEF_CONTENT_SETTING_TYPE_NOTIFICATIONS}, {"camera", CEF_CONTENT_SETTING_TYPE_MEDIASTREAM_CAMERA},
                   {"mic", CEF_CONTENT_SETTING_TYPE_MEDIASTREAM_MIC}, {"geolocation", CEF_CONTENT_SETTING_TYPE_GEOLOCATION},
                   {"cookies", CEF_CONTENT_SETTING_TYPE_COOKIES}, {"autoplay", CEF_CONTENT_SETTING_TYPE_AUTOPLAY}, {"sound", CEF_CONTENT_SETTING_TYPE_SOUND}, {"midi", CEF_CONTENT_SETTING_TYPE_MIDI_SYSEX}, {"sensors", CEF_CONTENT_SETTING_TYPE_SENSORS}, {"clipboard", CEF_CONTENT_SETTING_TYPE_CLIPBOARD_READ_WRITE}, {"screen", CEF_CONTENT_SETTING_TYPE_DISPLAY_CAPTURE}, {"fonts", CEF_CONTENT_SETTING_TYPE_LOCAL_FONTS}, {"downloads", CEF_CONTENT_SETTING_TYPE_AUTOMATIC_DOWNLOADS}, {"filesystem", CEF_CONTENT_SETTING_TYPE_FILE_SYSTEM_WRITE_GUARD}, {"protocol", CEF_CONTENT_SETTING_TYPE_PROTOCOL_HANDLERS}, {"insecure", CEF_CONTENT_SETTING_TYPE_MIXEDSCRIPT}, {"usb", CEF_CONTENT_SETTING_TYPE_USB_GUARD}, {"serial", CEF_CONTENT_SETTING_TYPE_SERIAL_GUARD}, {"hid", CEF_CONTENT_SETTING_TYPE_HID_GUARD}, {"bluetooth", CEF_CONTENT_SETTING_TYPE_BLUETOOTH_GUARD}, {"bt_scan", CEF_CONTENT_SETTING_TYPE_BLUETOOTH_SCANNING}, {"bgsync", CEF_CONTENT_SETTING_TYPE_BACKGROUND_SYNC}, {"payment", CEF_CONTENT_SETTING_TYPE_PAYMENT_HANDLER}, {"ads", CEF_CONTENT_SETTING_TYPE_ADS}, {"idle", CEF_CONTENT_SETTING_TYPE_IDLE_DETECTION}, {"windows", CEF_CONTENT_SETTING_TYPE_WINDOW_MANAGEMENT}, {"wake", CEF_CONTENT_SETTING_TYPE_WAKE_LOCK_SCREEN}, {"storage_access", CEF_CONTENT_SETTING_TYPE_STORAGE_ACCESS}, {"jit", CEF_CONTENT_SETTING_TYPE_JAVASCRIPT_JIT}, {"vr", CEF_CONTENT_SETTING_TYPE_VR}, {"ar", CEF_CONTENT_SETTING_TYPE_AR}, {"ptz", CEF_CONTENT_SETTING_TYPE_CAMERA_PAN_TILT_ZOOM}, {"autodark", CEF_CONTENT_SETTING_TYPE_AUTO_DARK_WEB_CONTENT}, {"federated", CEF_CONTENT_SETTING_TYPE_FEDERATED_IDENTITY_API}, {"persistent", CEF_CONTENT_SETTING_TYPE_PERSISTENT_STORAGE}};
  for (auto& ctx : all) {
    for (const M& m : map) {
      const int v = val(m.key);
      // CEF_CONTENT_SETTING_VALUE_DEFAULT = 0, ALLOW = 1, BLOCK = 2
      SetContentRule(*ctx.get(), url, m.type, v, 0);
    }
  }
}

// ---------------------------------------------------------------- request-level decision (called for every sub-resource and navigation)
Shell::RequestVerdict Shell::FilterRequest(const std::string& url, const std::string& top_host, int resource_type, bool main_frame, bool priv, std::string* reason) {
  const bool web = url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 || url.rfind("ws://", 0) == 0 || url.rfind("wss://", 0) == 0;
  if (!web) return RequestVerdict::kAllow;
  // 1. emergency lockdown / emergency block list (applies to everything incl. the page itself)
  if (url.rfind("http", 0) == 0) {
    switch (LockdownCheck(url, main_frame)) {
      case LockAction::kBlock: if (reason) *reason = LockdownJson(url, main_frame); return RequestVerdict::kBlock;
      case LockAction::kUpgrade: return RequestVerdict::kUpgrade;
      default: break;
    }
  }
  if (main_frame) return RequestVerdict::kAllow;  // the page itself is never ad-blocked
  const std::string host = HostOfUrl(url);
  // 2. per-site switches for the top-level site
  unsigned type = kTOther;
  switch (resource_type) {
    case RT_SUB_FRAME: type = kTSubdoc; break;
    case RT_STYLESHEET: type = kTStylesheet; break;
    case RT_SCRIPT: case RT_WORKER: case RT_SHARED_WORKER: case RT_SERVICE_WORKER: type = kTScript; break;
    case RT_IMAGE: case RT_FAVICON: type = kTImage; break;
    case RT_FONT_RESOURCE: type = kTFont; break;
    case RT_OBJECT: case RT_PLUGIN_RESOURCE: type = kTObject; break;
    case RT_MEDIA: type = kTMedia; break;
    case RT_XHR: type = kTXhr; break;
    case RT_PING: case RT_CSP_REPORT: type = kTPing; break;
    default: type = kTOther; break;
  }
  CefRefPtr<CefDictionaryValue> rule = SiteRuleFor(top_host);
  const std::string js = Str(rule, "js"), img = Str(rule, "images");
  if (type == kTScript && (js == "block" || (js.empty() && !SettingBool("javascript")))) return RequestVerdict::kBlock;
  if (type == kTImage && (img == "block" || (img.empty() && !SettingBool("load_images")))) return RequestVerdict::kBlock;
  if (SettingBool("lockdown_mode") && SettingBool("lockdown_disable_js") && type == kTScript) return RequestVerdict::kBlock;
  // 3. strict filter engine (ABP syntax, token index in Rust)
  const std::string ab = Str(rule, "adblock");
  const bool blocker = ab == "off" ? false : (ab == "on" ? true : (SettingBool("adblock") || SettingBool("tracking_protection")));
  if (!blocker) return RequestVerdict::kAllow;
  int third = -1;
  if (!top_host.empty() && !host.empty()) {
    const bool same = HostIsOrUnder(host, top_host) || HostIsOrUnder(top_host, host) || [&] {
      // same registrable domain ("a.example.com" vs "b.example.com") counts as first party
      auto last2 = [](const std::string& h) { size_t d = h.rfind('.'); if (d == std::string::npos) return h; d = h.rfind('.', d - 1); return d == std::string::npos ? h : h.substr(d + 1); };
      return last2(host) == last2(top_host);
    }();
    third = same ? 0 : 1;
  }
  if (FilterShouldBlock(url, top_host, type, third)) return RequestVerdict::kBlock;
  (void)priv;
  return RequestVerdict::kAllow;
}

// ---------------------------------------------------------------- guard config (document-start script)
std::string Shell::GuardConfigJson(const std::string& host) {
  CefRefPtr<CefDictionaryValue> all = AllSettings();
  CefRefPtr<CefDictionaryValue> cfg = CefDictionaryValue::Create();
  CefDictionaryValue::KeyList keys;
  all->GetKeys(keys);
  for (auto& k : keys) {
    if (k == "vpn_conf" || k == "sync_folder" || k == "ai_url" || k == "ai_model" || k == "proxy_server" || k == "lockdown_whitelist" || k == "emergency_block_domains" || k == "safe_player_pin") continue;  // never to pages
    cfg->SetValue(k, all->GetValue(k)->Copy());
  }
  cfg->SetInt("__seed", static_cast<int>(session_seed_));
  if (SettingBool("form_autofill")) { CefRefPtr<CefValue> fv = CefParseJSON(FormsFor(host), JSON_PARSER_RFC); if (fv && fv->GetType() == VTYPE_DICTIONARY) cfg->SetDictionary("__forms", fv->GetDictionary()); }
  CefRefPtr<CefDictionaryValue> rule = SiteRuleFor(host);
  const std::string css = Str(rule, "css");
  if (!css.empty()) cfg->SetString("__site_css", css);
  if (Str(rule, "fingerprint") == "on") cfg->SetBool("block_fingerprinting", true);
  if (Str(rule, "fingerprint") == "off") cfg->SetBool("block_fingerprinting", false);
  if (Str(rule, "popups") == "allow") cfg->SetBool("js_popups", true);
  if (Str(rule, "notifications") == "block") cfg->SetBool("web_notifications", false);
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(cfg);
  return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
}

CefRefPtr<CefDictionaryValue> Shell::ExtraInfoFor(const std::string& url, bool priv) {
  CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
  d->SetString("guard_cfg", GuardConfigJson(HostOfUrl(url)));
  d->SetBool("priv", priv);
  return d;
}

// Sent to every renderer after a setting changes so the next navigation uses the new guard config.
void Shell::PushGuardConfig() {
  for (auto& t : tabs_) {
    auto b = BrowserOf(&t);
    if (!b || !t.internal.empty()) continue;
    CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("sps_cfg");
    m->GetArgumentList()->SetString(0, GuardConfigJson(HostOfUrl(t.url)));
    b->GetMainFrame()->SendProcessMessage(PID_RENDERER, m);
  }
}

// ---------------------------------------------------------------- preferences that need no restart
void Shell::ApplyExtraPreferences(CefRefPtr<CefRequestContext> ctx) {
  // content defaults
  PrefInt(ctx, "profile.default_content_setting_values.javascript", SettingBool("javascript") && !(SettingBool("lockdown_mode") && SettingBool("lockdown_disable_js")) ? 1 : 2);
  PrefInt(ctx, "profile.default_content_setting_values.images", SettingBool("load_images") ? 1 : 2);
  PrefInt(ctx, "profile.default_content_setting_values.popups", SettingBool("block_popups") ? 2 : 1);
  PrefBool(ctx, "plugins.always_open_pdf_externally", !SettingBool("open_pdf_in_browser"));
  PrefInt(ctx, "profile.default_content_setting_values.plugins", SettingBool("plugins_enabled") ? 1 : 2);
  PrefInt(ctx, "profile.default_content_setting_values.notifications", SettingBool("block_notification_prompts") || !SettingBool("web_notifications") ? 2 : 0);
  PrefInt(ctx, "profile.default_content_setting_values.geolocation", SettingBool("block_geolocation_prompts") || SettingBool("block_geolocation") ? 2 : 0);
  PrefInt(ctx, "profile.default_content_setting_values.media_stream_camera", SettingBool("block_camera_prompts") ? 2 : 0);
  PrefInt(ctx, "profile.default_content_setting_values.media_stream_mic", SettingBool("block_mic_prompts") ? 2 : 0);
  PrefInt(ctx, "profile.default_content_setting_values.automatic_downloads", SettingBool("lockdown_block_all_downloads") ? 2 : 0);
  PrefBool(ctx, "enable_do_not_track", SettingBool("do_not_track"));
  PrefBool(ctx, "enable_referrers", !SettingBool("block_referrer_header"));
  PrefInt(ctx, "net.network_prediction_options", SettingBool("dns_prefetch") ? 0 : 2);   // may be tightened below by the VPN leak protection
  PrefBool(ctx, "safebrowsing.enabled", false);  // we do our own threat check (Rust); Google Safe Browsing would phone home
  PrefBool(ctx, "browser.enable_spellchecking", SettingBool("spell_check"));
  PrefBool(ctx, "webkit.webprefs.javascript_can_open_windows_automatically", !SettingBool("block_popups"));
  PrefBool(ctx, "webkit.webprefs.loads_images_automatically", SettingBool("load_images"));
  PrefBool(ctx, "webkit.webprefs.javascript_enabled", SettingBool("javascript"));
  PrefBool(ctx, "webkit.webprefs.local_storage_enabled", SettingBool("storage_enabled"));
  PrefBool(ctx, "webkit.webprefs.plugins_enabled", SettingBool("plugins_enabled"));
  PrefBool(ctx, "webkit.webprefs.allow_running_insecure_content", SettingBool("insecure_content"));
  PrefBool(ctx, "webkit.webprefs.allow_file_access_from_file_urls", false);
  PrefBool(ctx, "webkit.webprefs.allow_universal_access_from_file_urls", false);
  PrefBool(ctx, "webrtc.multiple_routes_enabled", false);
  PrefBool(ctx, "webrtc.nonproxied_udp_enabled", false);
  // With the browser VPN on, WebRTC may not send UDP around the proxy (it would reveal the real address).
  const bool vpn_browser = SettingStr("vpn_mode") == "browser";
  PrefStr(ctx, "webrtc.ip_handling_policy", SettingBool("emergency_disable_webrtc") || vpn_browser ? "disable_non_proxied_udp" : "default_public_interface_only");
  if (vpn_browser && SettingBool("vpn_dns_leak_protection")) {
    // names are resolved by the VPN server (socks5:// sends host names), so the browser must not ask a DNS server by itself or pre-resolve
    PrefStr(ctx, "dns_over_https.mode", "off");
    PrefInt(ctx, "net.network_prediction_options", 2);
  }
  const int fs = static_cast<int>(SettingNum("default_font_size"));
  if (fs >= 6 && fs <= 72) PrefInt(ctx, "webkit.webprefs.default_font_size", fs);
  const int mf = static_cast<int>(SettingNum("min_font_size"));
  if (mf >= 0 && mf <= 40) PrefInt(ctx, "webkit.webprefs.minimum_font_size", mf);
  const std::string stdf = SettingStr("standard_font"), serif = SettingStr("serif_font"), sans = SettingStr("sans_serif_font"), fixed = SettingStr("fixed_font");
  if (!stdf.empty()) PrefStr(ctx, "webkit.webprefs.fonts.standard.Zyyy", stdf);
  if (!serif.empty()) PrefStr(ctx, "webkit.webprefs.fonts.serif.Zyyy", serif);
  if (!sans.empty()) PrefStr(ctx, "webkit.webprefs.fonts.sansserif.Zyyy", sans);
  if (!fixed.empty()) PrefStr(ctx, "webkit.webprefs.fonts.fixed.Zyyy", fixed);
  const std::string lang = SettingStr("language");
  if (!lang.empty() && lang != "auto") PrefStr(ctx, "intl.accept_languages", lang);
  const std::string doh = SettingStr("dns_over_https_url");
  if (!doh.empty() && doh.rfind("https://", 0) == 0) PrefStr(ctx, "dns_over_https.templates", doh);
}

// ---------------------------------------------------------------- bridge commands
bool Shell::HandleSettingsCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto json = [](CefRefPtr<CefDictionaryValue> d) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); };
  if (cmd == "getSettings") { cb->Success(json(AllSettings())); return true; }

  if (cmd == "setSetting") {
    const std::string key = Str(m, "key");
    if (key == "safe_player_pin") { cb->Failure(403, "the PIN is changed only with the PIN dialog"); return true; }  // it holds a hash, never plain text
    CefRefPtr<CefValue> val = m->GetValue("value");
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    if (!val) { cb->Failure(400, "missing value"); return true; }
    // Safe video player: with a PIN set, switching it off needs the PIN (checked here, not only in the page)
    if (key == "safe_player_on" && val->GetType() == VTYPE_BOOL && !val->GetBool() && SafePlayerLocked()) {
      int wait = 0;
      std::string pin = Str(m, "pin");
      const bool good = SafePinOk(pin, &wait);
      std::fill(pin.begin(), pin.end(), '\0');
      if (!good) { cb->Failure(403, wait ? ("Too many wrong PINs. Try again in " + std::to_string(wait) + " seconds.").c_str() : "PIN required to switch the Safe video player off"); return true; }
    }
    const SettingDef* d = FindDef(key);
    if (!d) {  // keys the shell keeps outside the catalog
      static const char* legacy[] = {"agent_enabled", "ai_url", "ai_model", "proxy_mode", "proxy_server", "tab_sleep_minutes"};
      if (std::none_of(std::begin(legacy), std::end(legacy), [&](const char* k) { return key == k; })) { cb->Failure(400, "unknown setting"); return true; }
      if (key == "proxy_mode") { const std::string v = val->GetType() == VTYPE_STRING ? val->GetString().ToString() : ""; if (v != "system" && v != "direct" && v != "manual" && v != "tor") { cb->Failure(400, "bad value"); return true; } s->SetString(key, v); }
      else if (key == "tab_sleep_minutes") s->SetInt(key, std::max(0, std::min(100000, val->GetType() == VTYPE_INT ? val->GetInt() : 0)));
      else if (key == "agent_enabled") s->SetBool(key, val->GetType() == VTYPE_BOOL && val->GetBool());
      else if (val->GetType() == VTYPE_STRING && val->GetString().size() < 300) s->SetString(key, val->GetString());
      else { cb->Failure(400, "bad value"); return true; }
    } else {
      switch (d->type) {
        case kBool:
          if (val->GetType() != VTYPE_BOOL) { cb->Failure(400, "bad value"); return true; }
          s->SetBool(key, val->GetBool());
          break;
        case kInt: case kNum: {
          double x;
          if (val->GetType() == VTYPE_INT) x = val->GetInt();
          else if (val->GetType() == VTYPE_DOUBLE) x = val->GetDouble();
          else { cb->Failure(400, "bad value"); return true; }
          x = std::max(d->lo, std::min(d->hi, x));
          if (d->type == kInt) s->SetInt(key, static_cast<int>(x)); else s->SetDouble(key, x);
          break;
        }
        case kStr: {
          if (val->GetType() != VTYPE_STRING) { cb->Failure(400, "bad value"); return true; }
          const std::string v = val->GetString();
          if (v.size() > 60000) { cb->Failure(400, "too long"); return true; }
          if (!FreeText(key) && d->choices[0] != 0 && !ChoiceOk(*d, v) && !v.empty()) { cb->Failure(400, "bad value"); return true; }
          if (key == "vpn_conf" && !v.empty()) {
            const std::string chk = WgCheckJson(v);
            if (chk.find("\"ok\":true") == std::string::npos) { cb->Failure(400, "vpn config refused: " + chk); return true; }
          }
          if (key == "sync_folder" && v.find("..") != std::string::npos) { cb->Failure(400, "bad path"); return true; }
          s->SetString(key, v);
          break;
        }
        case kJson: {
          if (val->GetType() != VTYPE_DICTIONARY && val->GetType() != VTYPE_LIST) { cb->Failure(400, "bad value"); return true; }
          if (CefWriteJSON(val, JSON_WRITER_DEFAULT).size() > 200000) { cb->Failure(400, "too large"); return true; }
          s->SetValue(key, val->Copy());
          break;
        }
      }
    }
    store_.Save();
    OnSettingChanged(key);
    cb->Success("{\"ok\":true,\"needs_restart\":" + std::string(NeedsRestart(key) ? "true" : "false") + "}");
    return true;
  }

  if (cmd == "resetSetting") {
    const std::string key = Str(m, "key");
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    // With a PIN-protected Safe video player, "reset" must not be a way around the PIN: the two keys are kept unless the PIN is given.
    bool keep_safe = false;
    if (SafePlayerLocked() && (key.empty() || key == "safe_player_on" || key == "safe_player_pin")) {
      int wait = 0;
      std::string pin = Str(m, "pin");
      const bool good = SafePinOk(pin, &wait);
      std::fill(pin.begin(), pin.end(), '\0');
      if (!good) {
        if (!key.empty()) { cb->Failure(403, "PIN required (Safe video player)"); return true; }
        keep_safe = true;
      }
    }
    if (key.empty()) {  // reset everything except the vault-ish/legacy keys
      CefDictionaryValue::KeyList keys;
      s->GetKeys(keys);
      for (auto& k : keys) { if (keep_safe && (k == "safe_player_on" || k == "safe_player_pin")) continue; s->Remove(k); }
    } else s->Remove(key);
    store_.Save();
    OnSettingChanged(key);
    cb->Success(keep_safe ? "{\"ok\":true,\"kept\":\"safe_player\"}" : "{\"ok\":true}");
    return true;
  }

  if (cmd == "exportSettings") {
    CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
    d->SetString("format", "sps-settings-1");
    d->SetDictionary("settings", store_.Dict("settings")->Copy(false));
    d->SetDictionary("site_rules", store_.Dict("site_rules")->Copy(false));
    cb->Success(json(d));
    return true;
  }
  if (cmd == "importSettings") {
    CefRefPtr<CefValue> v = CefParseJSON(Str(m, "text"), JSON_PARSER_RFC);
    if (!v || v->GetType() != VTYPE_DICTIONARY || Str(v->GetDictionary(), "format") != "sps-settings-1") { cb->Failure(400, "not an SPS settings file"); return true; }
    CefRefPtr<CefDictionaryValue> in = v->GetDictionary();
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    int n = 0;
    if (in->HasKey("settings") && in->GetType("settings") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> src = in->GetDictionary("settings");
      CefDictionaryValue::KeyList keys;
      src->GetKeys(keys);
      for (auto& k : keys) {
        const SettingDef* d = FindDef(k);
        if (!d) continue;                                   // unknown keys are dropped, never stored
        CefRefPtr<CefValue> x = src->GetValue(k);
        const bool okType = (d->type == kBool && x->GetType() == VTYPE_BOOL) || ((d->type == kInt || d->type == kNum) && (x->GetType() == VTYPE_INT || x->GetType() == VTYPE_DOUBLE)) ||
                            (d->type == kStr && x->GetType() == VTYPE_STRING) || (d->type == kJson && (x->GetType() == VTYPE_DICTIONARY || x->GetType() == VTYPE_LIST));
        if (!okType || k == "vpn_conf" || k == "sync_folder" || k == "safe_player_pin") continue;
        s->SetValue(k, x->Copy());
        ++n;
      }
    }
    store_.Save();
    OnSettingChanged("");
    cb->Success("{\"imported\":" + std::to_string(n) + "}");
    return true;
  }

  // ---- per-site rules ----
  if (cmd == "siteRuleGet") {
    const std::string host = Lower(Str(m, "host"));
    if (!SiteHostOk(host)) { cb->Failure(400, "bad host"); return true; }
    CefRefPtr<CefDictionaryValue> all = store_.Dict("site_rules");
    CefRefPtr<CefDictionaryValue> own = all->HasKey(host) && all->GetType(host) == VTYPE_DICTIONARY ? all->GetDictionary(host)->Copy(false) : CefDictionaryValue::Create();
    CefRefPtr<CefDictionaryValue> out = CefDictionaryValue::Create();
    out->SetString("host", host);
    out->SetDictionary("own", own);
    out->SetDictionary("effective", SiteRuleFor(host));
    cb->Success(json(out));
    return true;
  }
  if (cmd == "siteRuleSet") {
    const std::string host = Lower(Str(m, "host")), k = Str(m, "key"), v = Str(m, "value");
    if (!SiteHostOk(host) || !SiteKeyOk(k)) { cb->Failure(400, "bad rule"); return true; }
    static const char* modes[] = {"", "allow", "block", "on", "off", "default"};
    if (k != "css" && k != "zoom" && std::none_of(std::begin(modes), std::end(modes), [&](const char* x) { return v == x; })) { cb->Failure(400, "bad value"); return true; }
    if (k == "css" && v.size() > 20000) { cb->Failure(400, "css too long"); return true; }
    if (k == "zoom" && !v.empty() && (std::atof(v.c_str()) < -8 || std::atof(v.c_str()) > 9)) { cb->Failure(400, "bad zoom"); return true; }
    CefRefPtr<CefDictionaryValue> all = store_.Dict("site_rules");
    CefRefPtr<CefDictionaryValue> r = all->HasKey(host) && all->GetType(host) == VTYPE_DICTIONARY ? all->GetDictionary(host)->Copy(false) : CefDictionaryValue::Create();
    const bool fresh = !all->HasKey(host);
    if (v.empty() || v == "default") r->Remove(k); else r->SetString(k, v);
    if (fresh && !v.empty() && v != "default") {   // a new rule starts from the per-site defaults (per_site_defaults_js / per_site_defaults_images)
      if (k != "js" && !r->HasKey("js") && !SettingBool("per_site_defaults_js")) r->SetString("js", "block");
      if (k != "images" && !r->HasKey("images") && !SettingBool("per_site_defaults_images")) r->SetString("images", "block");
    }
    if (r->GetSize() == 0) all->Remove(host); else all->SetDictionary(host, r);
    store_.Save();
    ApplySiteRules(host);
    PushGuardConfig();
    PushState();
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "siteRuleReset") {
    const std::string host = Lower(Str(m, "host"));
    if (!SiteHostOk(host)) { cb->Failure(400, "bad host"); return true; }
    store_.Dict("site_rules")->Remove(host);
    store_.Save();
    ApplySiteRules(host);
    PushGuardConfig();
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "siteRuleList") { cb->Success(json(store_.Dict("site_rules")->Copy(false))); return true; }

  // ---- lockdown ----
  if (cmd == "lockdownOn" || cmd == "lockdownOff") {
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    s->SetBool("lockdown_mode", cmd == "lockdownOn");
    if (cmd == "lockdownOn" && m->HasKey("reason")) s->SetString("lockdown_reason", Str(m, "reason").substr(0, 300));
    store_.Save();
    OnSettingChanged("lockdown_mode");
    PushState();
    cb->Success("{\"ok\":true}");
    return true;
  }
  if (cmd == "lockdownCheck") { cb->Success(LockdownJson(Str(m, "url"), true)); return true; }
  if (cmd == "sandboxStatus") { cb->Success(SandboxStatus()); return true; }
  if (cmd == "filterStats") {
    cb->Success("{\"rules\":" + std::to_string(FilterCount()) + ",\"blocked_total\":" + std::to_string(blocked_total_) + "}");
    return true;
  }
  return false;
}

bool Shell::NeedsRestart(const std::string& key) {
  static const char* restart[] = {"hardware_accel", "sandbox_level", "sandbox_file_monitor", "sandbox_ask_new_programs", "sandbox_scrub_env", "sandbox_temp_jail", "sandbox_job_limits",
                                  "sandbox_block_child_processes", "sandbox_linux_bwrap", "sandbox_net_isolation", "isolate_origins", "block_port_scanning", "run_on_startup",
                                  "background_mode", "extensions_enabled", "flags_gpu_rasterization", "flags_zero_copy", "flags_quic_protocol", "flags_smooth_scrolling", "flags_force_dark_mode", "flags_back_forward_cache", "flags_lazy_image_loading", "flags_network_quality_estimator", "block_local_network_access", "language", "dns_prefetch", "spell_check", "profile_isolation_strict"};
  return std::any_of(std::begin(restart), std::end(restart), [&](const char* k) { return key == k; });
}

// Everything that can change while the browser runs is re-applied here.
void Shell::OnSettingChangedLocal(const std::string& key) {
  SyncLockdown();
  if (key.empty() || key.rfind("vpn_", 0) == 0) VpnSync(false);   // push gateway/killswitch state before ApplyPreferences
  ApplyPreferences();  // update proxy & WebRTC preferences on every context before stopping any tunnel
  if (key.empty() || key.rfind("vpn_", 0) == 0) VpnSettingChanged(key);
  if (key == "agent_enabled" && !Setting("agent_enabled", false)) agent_.Stop();
  PushGuardConfig();
  if (window_ && (key == "always_on_top" || key.empty())) window_->SetAlwaysOnTop(SettingBool("always_on_top"));
  if (key.rfind("sandbox_", 0) == 0 || key.empty()) StartSandboxMonitor();
  if (key == "adblock_cosmetic" || key == "adblock" || key.empty()) ReloadFilters();
  if (key.empty() || key == "vertical_tabs" || key == "sidebar_visible" || key == "show_status_bar" || key == "focus_mode" || key == "immersive_fullscreen" || key == "sidebar_width" || key == "split_view_enabled" || key == "custom_titlebar") {
    ApplyLayout();
  } else {
    PushState();
  }
  if (ui_ready_ && !gone_) {   // the toolbar, side bar, overlay and panel re-read the look (theme, accent, density, animations) without a restart
    CefRefPtr<CefValue> sv = CefValue::Create();
    sv->SetDictionary(AllSettings());
    const std::string sj = CefWriteJSON(sv, JSON_WRITER_DEFAULT).ToString();
    EmitTo(chrome_view_, "settings", sj);
    if (overlay_ready_) EmitTo(overlay_view_, "settings", sj);
    EmitTo(side_view_, "settings", sj);
    if (side_fly_view_) EmitTo(side_fly_view_, "settings", sj);
    EmitTo(status_view_, "settings", sj);
    if (panel_open_ && panel_ready_) EmitTo(panel_view_, "settings", sj);
  }
}

// ---------------------------------------------------------------- filters / frame start / page commands
void Shell::ReloadFilters() {
  FilterClear();
  FilterLoadBuiltin();
  std::error_code ec;
  const std::filesystem::path dir = std::filesystem::path(data_dir_) / "lists";
  if (std::filesystem::is_directory(dir, ec)) {
    for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
      const std::string name = e.path().filename().string();
      if (name.rfind("filters-", 0) != 0 || e.path().extension() != ".txt") continue;
      std::ifstream f(e.path(), std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      FilterLoad(ss.str());
    }
  }
  // user's own rules (Settings > Ad blocking > My filters), same syntax
  CefRefPtr<CefValue> mine = store_.Get("my_filters");
  if (mine && mine->GetType() == VTYPE_STRING) FilterLoad(mine->GetString().ToString());
}

void Shell::OnFrameLoadStart(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f) {
  Tab* t = ByBrowser(b);
  if (!t || !t->internal.empty()) return;
  const std::string url = f->GetURL();
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return;
  if (f->IsMain()) { t->blocked = 0; t->block_notified = false; }   // the counter and the notice are per page
  const std::string host = HostOfUrl(url);
  CefRefPtr<CefDictionaryValue> rule = SiteRuleFor(host);
  const std::string ab = Str(rule, "adblock");
  if ((ab == "off" ? false : (ab == "on" ? true : SettingBool("adblock"))) && SettingBool("adblock_cosmetic")) {
    const std::string css = CosmeticCss(host);
    if (!css.empty()) {
      // the style element is created as early as the document exists and re-created if a page removes it
      const std::string js = "(function(){var c=" + JsonEscape(css) + ";function a(){try{var p=document.documentElement||document.head;if(!p)return false;" +
                             "var s=document.getElementById('__sps_cosmetic');if(s)return true;s=document.createElement('style');s.id='__sps_cosmetic';s.textContent=c;p.appendChild(s);return true}catch(e){return false}}" +
                             "if(!a()){var n=0,i=setInterval(function(){if(a()||++n>200)clearInterval(i)},5)}" +
                             "document.addEventListener('DOMContentLoaded',a,{once:true});})();";
      f->ExecuteJavaScript(js, "", 0);
    }
  }
  if (f->IsMain() && SettingBool("youtube_shield") && (host == "youtube.com" || HostIsOrUnder(host, "youtube.com") || HostIsOrUnder(host, "youtube-nocookie.com")))
    {
    if (!shield_js_loaded_) { std::ifstream f2(exe_dir_ + "/ui/assets/yt_shield.js", std::ios::binary); std::stringstream ss; ss << f2.rdbuf(); shield_js_ = ss.str(); shield_js_loaded_ = true; }
    if (!shield_js_.empty()) f->ExecuteJavaScript(shield_js_, "sps://yt_shield.js", 0);
  }
  InjectExtensions(t, f, true);
}

void Shell::ShowLockdownPage(Tab* t, const std::string& url, const std::string& why_json) {
  t->pending_url = url;
  ShowInternalPage(t, "lockdown", "Blocked", LockdownHtml(url, why_json));
}

// Commands that the guard script (mouse gestures) may ask for from a normal web page. Fixed list; nothing else is accepted.
void Shell::OnPageCommand(CefRefPtr<CefBrowser> b, const std::string& name) {
  Tab* t = ByBrowser(b);
  if (!t) return;
  if (name.rfind("csp:", 0) == 0) { CspViolation(b, name.substr(4)); return; }
  if (name == "store:toggle") { if (!t->priv) InstallFromStorePage(t->url); return; }   // the Web Store button was clicked: install or remove here; the store page itself never runs its own installer
  if (name == "store:ready") { PushStoreState(); return; }
  if (t->id != active_) return;
  if (name == "dirty:1" || name == "dirty:0") { t->dirty = name == "dirty:1"; return; }
  if (name.rfind("form:", 0) == 0) { FormSeen(t, name.substr(5)); return; }
  if (name.rfind("lang:", 0) == 0) { LangSeen(t, name.substr(5)); return; }
  if (name == "back") Command(kBack);
  else if (name == "forward") Command(kForward);
  else if (name == "reload") Command(kReload);
  else if (name == "newtab") Command(kNewTab);
  else if (name == "reopen") Command(kReopen);
  else if (name == "stop") { if (auto br = BrowserOf(t)) br->StopLoad(); }
  else if (name.rfind("area:", 0) == 0) {
    // "area:x,y,w,h" - four non-negative integers, nothing else is accepted
    const std::string nums = name.substr(5);
    int commas = 0;
    bool good = nums.size() < 40 && !nums.empty();
    for (char c : nums) { if (c == ',') ++commas; else if (!std::isdigit(static_cast<unsigned char>(c))) good = false; }
    if (good && commas == 3) {
      print_area_ = nums;
      print_area_pending_ = true;
      int print_tab_id = 0;
      for (const auto& pt : tabs_) if (pt.internal == "print") { print_tab_id = pt.id; break; }
      if (print_tab_id) {
        print_area_pending_ = false;
        ActivateTab(print_tab_id);
        if (Tab* pt = ById(print_tab_id)) EmitTo(pt->view, "printArea", JsonEscape(print_area_));
      } else {
        OpenPrintTab();
      }
    }
  }
  else if (name == "areaCancel") {
    for (const auto& pt : tabs_) if (pt.internal == "print") { ActivateTab(pt.id); break; }
  }
  else if (name == "top") { if (auto br = BrowserOf(t)) br->GetMainFrame()->ExecuteJavaScript("scrollTo({top:0,behavior:'smooth'})", "", 0); }
}

// ---------------------------------------------------------------- sandbox file monitor
void Shell::StartSandboxMonitor() {
  sbx_monitor_.Stop();
  if (!SettingBool("sandbox_file_monitor")) return;
  if (sandbox::CurrentStage() >= 1) return;   // reduced mode after a failed start (see sandbox.h): the folder scan is off until startup_stage.txt is deleted
  std::stringstream st;
  { std::ifstream f(data_dir_ + "/store.json", std::ios::binary); st << f.rdbuf(); }
  const char* home = std::getenv("HOME");
  if (!home) home = std::getenv("USERPROFILE");
  sandbox::Options o = sandbox::LoadOptions(st.str(), exe_dir_, data_dir_, DownloadsDir(), home ? home : "");
  o.ask_new_programs = SettingBool("sandbox_ask_new_programs");
  CefRefPtr<Shell> self(this);
  sbx_monitor_.Start(o, [self](const sandbox::FileEvent& e) {
    // runs on the monitor thread: hand over to the UI thread
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string p) { s->OnSandboxFile(p); }, self, e.path));
  });
}
void Shell::OnSandboxFile(const std::string& path) {
  sbx_pending_.push_back(path);
  const size_t sl = path.find_last_of('/');
  EmitBar("sbxfile", "perm", "A new program file appeared: " + (sl == std::string::npos ? path : path.substr(sl + 1)) + ". Did you download it on purpose?", {"Keep", "Quarantine"});
}
// Quarantine = move into <profile>/quarantine with a .blocked suffix (never deleted behind the user's back).
bool Shell::SandboxBarAction(const std::string& act) {
  if (sbx_pending_.empty()) return true;
  const std::string p = sbx_pending_.front();
  sbx_pending_.erase(sbx_pending_.begin());
  if (act == "Quarantine") {
    std::error_code ec;
    std::filesystem::create_directories(data_dir_ + "/quarantine", ec);
    const std::string name = std::filesystem::path(p).filename().string();
    std::filesystem::rename(p, data_dir_ + "/quarantine/" + name + ".blocked", ec);
    if (ec) { std::filesystem::copy_file(p, data_dir_ + "/quarantine/" + name + ".blocked", std::filesystem::copy_options::overwrite_existing, ec); if (!ec) std::filesystem::remove(p, ec); }
    Toast(ec ? "Could not move the file." : "File moved to quarantine.");
  }
  return true;
}

}  // namespace sps
