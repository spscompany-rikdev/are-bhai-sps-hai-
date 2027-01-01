// Feature implementations that hang off Shell: downloads, password vault, permissions, cookies, clear data, filter lists, profiles, tab tools.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_request_context_handler.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "pages.h"
#include "platform.h"
#include "shell.h"
#include "notify.h"
#include "update_check.h"

namespace sps {
namespace { void WipeStr(std::string& s); }   // defined below, used by the breach check

namespace {
namespace fs = std::filesystem;

bool IsWebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string HostFrom(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.find(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  for (auto& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return h;
}
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string Json(CefRefPtr<CefValue> v) { return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
[[maybe_unused]] std::string SafeName(std::string n) {
  for (char& c : n) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) c = '_';
  if (n.empty() || n == "." || n == "..") n = "download";
  return n.substr(0, 150);
}
bool SafeProfile(const std::string& n) {
  if (n.empty() || n.size() > 24) return false;
  return std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c == ' '; });
}

// Replies when the last reference goes away, i.e. after CEF finished calling Visit().
class CookieList : public CefCookieVisitor {
 public:
  explicit CookieList(CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) : cb_(cb) {}
  ~CookieList() override {
    std::ostringstream o;
    o << "{\"domains\":[";
    bool first = true;
    for (auto& kv : counts_) { o << (first ? "" : ",") << "{\"domain\":" << JsonEscape(kv.first) << ",\"count\":" << kv.second << "}"; first = false; }
    o << "],\"total\":" << total_ << "}";
    cb_->Success(o.str());
  }
  bool Visit(const CefCookie& c, int, int, bool&) override { counts_[CefString(&c.domain).ToString()]++; ++total_; return true; }
 private:
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb_;
  std::map<std::string, int> counts_;
  int total_ = 0;
  IMPLEMENT_REFCOUNTING(CookieList);
};
class CookieDeleter : public CefCookieVisitor {
 public:
  CookieDeleter(std::string domain, long long cutoff_win_us, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) : domain_(std::move(domain)), cutoff_(cutoff_win_us), cb_(cb) {}
  ~CookieDeleter() override { if (cb_) cb_->Success("{\"deleted\":" + std::to_string(n_) + "}"); }
  bool Visit(const CefCookie& c, int, int, bool& del) override {
    const std::string d = CefString(&c.domain).ToString();
    if ((domain_.empty() || d == domain_) && c.creation.val >= cutoff_) { del = true; ++n_; }
    return true;
  }
 private:
  std::string domain_;
  long long cutoff_;
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb_;
  int n_ = 0;
  IMPLEMENT_REFCOUNTING(CookieDeleter);
};

std::string PermLabels(uint32_t mask, bool media) {
  std::string o;
  auto add = [&](bool on, const char* n) { if (on) { if (!o.empty()) o += ", "; o += n; } };
  if (media) {
    add(mask & CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE, "microphone");
    add(mask & CEF_MEDIA_PERMISSION_DEVICE_VIDEO_CAPTURE, "camera");
    add(mask & (CEF_MEDIA_PERMISSION_DESKTOP_AUDIO_CAPTURE | CEF_MEDIA_PERMISSION_DESKTOP_VIDEO_CAPTURE), "screen sharing");
  } else {
    add(mask & CEF_PERMISSION_TYPE_GEOLOCATION, "location");
    add(mask & CEF_PERMISSION_TYPE_NOTIFICATIONS, "notifications");
    add(mask & CEF_PERMISSION_TYPE_CAMERA_STREAM, "camera");
    add(mask & CEF_PERMISSION_TYPE_MIC_STREAM, "microphone");
    add(mask & CEF_PERMISSION_TYPE_CLIPBOARD, "clipboard");
    add(mask & CEF_PERMISSION_TYPE_MIDI_SYSEX, "MIDI devices");
    add(mask & CEF_PERMISSION_TYPE_FILE_SYSTEM_ACCESS, "file access");
    add(mask & CEF_PERMISSION_TYPE_SENSORS, "motion sensors");
    add(mask & CEF_PERMISSION_TYPE_WINDOW_MANAGEMENT, "window management");
    add(mask & CEF_PERMISSION_TYPE_LOCAL_FONTS, "local fonts");
    add(mask & CEF_PERMISSION_TYPE_IDLE_DETECTION, "idle detection");
    add(mask & CEF_PERMISSION_TYPE_KEYBOARD_LOCK, "keyboard lock");
    add(mask & CEF_PERMISSION_TYPE_MULTIPLE_DOWNLOADS, "multiple downloads");
  }
  return o.empty() ? "a browser permission" : o;
}

const char* kYoutubeShield = R"JS((function(){if(window.__spsYt)return;window.__spsYt=1;
var css=document.createElement('style');css.textContent='.ytp-ad-overlay-container,.ytp-ad-message-container,ytd-ad-slot-renderer,ytd-in-feed-ad-layout-renderer,#masthead-ad,ytd-banner-promo-renderer,ytd-statement-banner-renderer,.ytd-display-ad-renderer,ytd-promoted-sparkles-web-renderer{display:none!important}';document.documentElement.appendChild(css);
setInterval(function(){var p=document.querySelector('.html5-video-player');if(!p)return;var v=p.querySelector('video');
var s=document.querySelector('.ytp-skip-ad-button,.ytp-ad-skip-button,.ytp-ad-skip-button-modern');if(s)s.click();
if(p.classList.contains('ad-showing')&&v){v.muted=true;if(isFinite(v.duration)&&v.duration>0)v.currentTime=v.duration-0.05;v.playbackRate=16}},400)})();)JS";

const char* kFillJs = R"JS((function(U,P){var pw=document.querySelector('input[type=password]');if(!pw)return;
var ins=[].slice.call(document.querySelectorAll('input')),i=ins.indexOf(pw),user=null;
for(var j=i-1;j>=0;j--){var t=(ins[j].type||'text').toLowerCase();if(['text','email','tel'].indexOf(t)>=0){user=ins[j];break}}
function set(el,v){var d=Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value');d.set.call(el,v);el.dispatchEvent(new Event('input',{bubbles:true}));el.dispatchEvent(new Event('change',{bubbles:true}))}
if(user&&!user.value)set(user,U);if(!pw.value)set(pw,P)})()JS";
}  // namespace

// ───────────────────────── contexts / profiles ─────────────────────────
std::map<std::string, CefRefPtr<CefRequestContext>>& Shell::GlobalContexts() {
  static std::map<std::string, CefRefPtr<CefRequestContext>> m;
  return m;
}
CefRefPtr<CefRequestContext> Shell::ContextFor(bool priv, const std::string& profile) {
  if (!priv && (profile.empty() || profile == "Default")) return nullptr;  // global (Default profile)
  const std::string key = priv ? "private" : "p:" + profile;
  auto it = contexts_.find(key);
  if (it != contexts_.end()) return it->second;
  CefRequestContextSettings rs;
  if (!priv) {
    std::error_code ec;
    fs::create_directories(data_dir_ + "/profiles/" + profile, ec);
    CefString(&rs.cache_path) = data_dir_ + "/profiles/" + profile;
    rs.persist_session_cookies = true;
  }  // private: empty cache_path = in-memory, gone when the browser exits
  auto ctx = CefRequestContext::CreateContext(rs, nullptr);
  contexts_[key] = ctx;
  ApplyPreferences();
  return ctx;
}

// ───────────────────────── ad blocker ─────────────────────────
bool Shell::AdBlockEnabledFor(const std::string& top_host) {
  const std::string tp_preset = SettingStr("tracking_prevention_preset");
  const bool tp_on = Setting("tracking_protection", true);
  const bool ab_on = Setting("adblock", true);
  if (tp_preset == "basic" && !ab_on) return false;
  if (tp_preset != "strict" && !ab_on && !tp_on) return false;   // tracking protection uses the same engine
  CefRefPtr<CefValue> v = store_.Get("adblock_off_sites");
  if (v && v->GetType() == VTYPE_LIST)
    for (size_t i = 0; i < v->GetList()->GetSize(); ++i) if (v->GetList()->GetString(i) == top_host) return false;
  return true;
}
// the kind of a blocked request, told by its address: 0 ads, 1 trackers, 2 crypto miners, 3 social trackers, 4 other
static int BlockKind(const std::string& url) {
  std::string u;
  for (char c : url) u.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  auto has = [&](std::initializer_list<const char*> l) { for (const char* x : l) if (u.find(x) != std::string::npos) return true; return false; };
  if (u.empty()) return 4;
  if (has({"coinhive", "coin-hive", "cryptoloot", "minero", "webminer", "jsecoin", "coinimp", "authedmine", "crypto-loot", "miner.js", "cpu-miner"})) return 2;
  if (has({"facebook.net", "connect.facebook", "facebook.com/tr", "platform.twitter", "twitter.com/i/", "platform.linkedin", "linkedin.com/px", "pinterest.com/ct", "snap.licdn", "tiktok.com/api/v", "analytics.tiktok", "addthis", "sharethis", "disqus", "instagram.com/logging"})) return 3;
  if (has({"analytics", "tracking", "tracker", "metrics", "telemetry", "pixel", "beacon", "collect?", "/collect", "stats.", "hotjar", "mixpanel", "segment.", "amplitude", "scorecardresearch", "quantserve", "fullstory", "clarity.ms", "matomo", "piwik"})) return 1;
  return 0;
}
void Shell::CountBlocked(CefRefPtr<CefBrowser> b, const std::string& url) {
  ++blocked_by_kind_[BlockKind(url)];
  if (Tab* t = ByBrowser(b)) {
    t->blocked++;
    if (t->blocked == 1 && !t->block_notified && SettingBool("notify_blocked") && t->id == active_) { t->block_notified = true; Notice("Blocked trackers and ads on this page", "Click the shield in the address bar to see how many.", false); }
  }
  ++blocked_total_;
  static int tick = 0;
  if (++tick % 25 == 0) PushState();  // do not flood the UI
}
bool Shell::ThreatCheck(const std::string& url) { return Setting("threat_protection", true) && IsThreatUrl(url); }

void Shell::RefreshLists(bool force) {
  struct L { const char* id; const char* kind; const char* url; };
  static const L lists[] = {
      {"hosts-unified", "ads", "https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts"},
      {"urlhaus", "threat", "https://urlhaus.abuse.ch/downloads/hostfile/"},
      {"adult-hosts", "adult", "https://raw.githubusercontent.com/StevenBlack/hosts/master/alternates/porn-only/hosts"},
      {"filters-easylist", "filters", "https://easylist.to/easylist/easylist.txt"},
      {"filters-easyprivacy", "filters", "https://easylist.to/easylist/easyprivacy.txt"},
      {"filters-ublock", "filters", "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/filters.txt"},
      {"filters-ublock-privacy", "filters", "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/privacy.txt"},
      {"filters-ublock-unbreak", "filters", "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/unbreak.txt"},
      {"filters-ublock-quick-fixes", "filters", "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/quick-fixes.txt"},
      {"filters-ublock-badware", "filters", "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/badware.txt"},
      {"filters-annoyances-cookies", "filters", "https://secure.fanboy.co.nz/fanboy-cookiemonster.txt"}};
  const int kListCount = static_cast<int>(sizeof(lists) / sizeof(lists[0]));
  std::error_code ec;
  fs::create_directories(data_dir_ + "/lists", ec);
  for (const L& l : lists) {  // cached copies first (works offline)
    std::ifstream f(data_dir_ + "/lists/" + l.id + ".txt", std::ios::binary);
    if (f && std::string(l.kind) != "filters") { std::stringstream ss; ss << f.rdbuf(); BlockerLoad(l.kind, ss.str()); }
  }
  CefRefPtr<CefValue> ts = store_.Get("lists_ts");
  const double last = ts && ts->GetType() == VTYPE_DOUBLE ? ts->GetDouble() : 0.0;
  const double now = static_cast<double>(NowMs()) / 1000.0;
  if (!force && (!Setting("filter_auto_update", true) || now - last < 12 * 3600)) return;   // automatic refresh every 12 hours so YouTube quick-fixes stay fresh
  if (lists_loading_) return;
  lists_loading_ = true;
  auto pending = std::make_shared<int>(kListCount);
  for (const L& l : lists) {
    const std::string id = l.id, kind = l.kind, dir = data_dir_ + "/lists/";
    FetchText(l.url, 16 * 1024 * 1024, [this, id, kind, dir, pending, now](bool ok, const std::string& body) {
      if (ok && body.size() > 1000) {
        std::ofstream(dir + id + ".txt", std::ios::binary | std::ios::trunc) << body;
        if (kind != "filters") BlockerLoad(kind, body);
      }
      if (--*pending == 0) {
        lists_loading_ = false;
        ReloadFilters();
        CefRefPtr<CefValue> v = CefValue::Create();
        v->SetDouble(now);
        store_.Set("lists_ts", v);
        PushState();
      }
    });
  }
}

// ───────────────────────── password vault ─────────────────────────
void Shell::OnPasswordSeen(CefRefPtr<CefBrowser> b, const std::string& url, const std::string& user, const std::string& pass) {
  Tab* t = ByBrowser(b);
  if (!t || t->priv || pass.empty() || pass.size() > 256 || user.size() > 256 || !Setting("save_passwords", true)) return;
  const std::string host = HostFrom(url);
  if (host.empty() || pw_pending_) return;
  CefRefPtr<CefValue> never = store_.Get("pw_never");
  if (never && never->GetType() == VTYPE_LIST)
    for (size_t i = 0; i < never->GetList()->GetSize(); ++i) if (never->GetList()->GetString(i) == host) return;
  if (!vault_ && !VaultOpen()) return;  // locked or unreadable: do not prompt, do not keep the password anywhere
  bool update = false;
  for (size_t i = 0; i < vault_->GetSize(); ++i) {
    auto e = vault_->GetDictionary(i);
    if (e->GetString("host") == host && e->GetString("user") == user) { if (e->GetString("pass") == pass) return; update = true; }
  }
  pw_pending_ = true;
  pending_pw_ = {host, user, pass, update};
  EmitBar("pw", "savepw", std::string(update ? "Update" : "Save") + " password for " + host + (user.empty() ? "" : " (" + user + ")") + "?", {update ? "Update" : "Save", "Never", "Not now"});
  if (Setting("breach_check", true)) {   // is this password known from data leaks? only the first 5 characters of its SHA-1 are sent
    CefRefPtr<Shell> self(this);
    std::string pw = pass;
    FetchText("https://api.pwnedpasswords.com/range/" + PwRangePrefix(pass), 512 * 1024, [self, pw, host](bool good, const std::string& body) mutable {
      if (good) {
        const long long n = PwRangeCount(body, pw);
        if (n > 0) { self->Notice("This password is known from data leaks", "It appeared in " + std::to_string(n) + " leaks. Use the password generator for " + host + " instead.", true); self->LogEvent("breach", host, "password found in " + std::to_string(n) + " leaks"); }
      }
      WipeStr(pw);
    });
  }
}

// ───────────────────────── password vault ─────────────────────────
// Same model as the Python browser: the saved passwords are sealed (ChaCha20-Poly1305, Rust) with a random key kept in vault.key
// (wrapped by Windows DPAPI; an owner-only file elsewhere). The optional password LOCK (Rust: vaultlock.rs) is a gate in front of them:
// while it is locked nothing is decrypted. Store keys: "vault2" (sealed list), "vault_lock" (lock record), "vault" (old master-password vault).
namespace {
uint64_t MonoSeconds() { return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
void WipeStr(std::string& s) {
  volatile char* p = s.empty() ? nullptr : &s[0];
  for (size_t i = 0; i < s.size(); ++i) p[i] = 0;
  s.clear();
}
CefRefPtr<CefDictionaryValue> ParseObj(const std::string& j) {
  CefRefPtr<CefValue> v = CefParseJSON(j, JSON_PARSER_RFC);
  return v && v->GetType() == VTYPE_DICTIONARY ? v->GetDictionary() : nullptr;
}
std::string B64(const std::string& raw) { return CefBase64Encode(raw.data(), raw.size()).ToString(); }
bool B64Dec(const std::string& s, std::string* raw) {
  CefRefPtr<CefBinaryValue> b = CefBase64Decode(s);
  if (!b) return false;
  raw->assign(b->GetSize(), '\0');
  if (b->GetSize() && b->GetData(&(*raw)[0], b->GetSize(), 0) != b->GetSize()) return false;
  return true;
}
std::string StoredString(Store& st, const char* key) {
  CefRefPtr<CefValue> v = st.Get(key);
  return v && v->GetType() == VTYPE_STRING ? v->GetString().ToString() : "";
}
}  // namespace

void Shell::VaultStartup() {
  const std::string rec = StoredString(store_, "vault_lock");
  CefRefPtr<CefDictionaryValue> st = ParseObj(VLockLoad(rec, MonoSeconds()));
  vault_lock_damaged_ = st && st->GetBool("damaged");
  VaultClose();
  VaultOpen();  // no lock: the passwords are available at once (like the Python browser)
}

// allow_create=false when sealed data already exists: a missing key file must never be replaced by a new key (that would orphan the data).
bool Shell::VaultKeyLoad(std::string* key_b64, bool allow_create) { return KeyFileLoad(data_dir_ + "/vault.key", key_b64, allow_create); }

// One data key per key file: "DPAPI1" (bound to the Windows user) or "RAW1" (owner-only file elsewhere). Used by the vault and by the VPN server list.
bool Shell::KeyFileLoad(const std::string& path, std::string* key_b64, bool allow_create) {
  std::string text;
  {
    std::ifstream f(path, std::ios::binary);
    if (f) { std::ostringstream ss; ss << f.rdbuf(); text = ss.str(); }
  }
  if (!text.empty()) {
    CefRefPtr<CefDictionaryValue> d = ParseObj(VKeyFileParse(text));
    if (!d) return false;  // damaged: never overwritten
    const std::string kind = Str(d, "kind"), payload = Str(d, "payload");
    if (kind == "RAW1") { *key_b64 = payload; return true; }
    std::string wrapped, plain;
    if (!B64Dec(payload, &wrapped) || !platform::OsUnprotect(wrapped, &plain)) return false;  // e.g. made for another Windows user
    const bool good = plain.size() == 32;
    if (good) *key_b64 = B64(plain);
    WipeStr(plain);
    return good;
  }
  if (!allow_create) return false;
  std::string key = VKeyNew(), raw, wrapped, kind = "RAW1", payload;
  if (key.empty() || !B64Dec(key, &raw)) return false;
  payload = key;
  if (platform::OsProtect(raw, &wrapped)) { kind = "DPAPI1"; payload = B64(wrapped); }
  WipeStr(raw);
  const std::string file = VKeyFileMake(kind, payload);
  if (file.empty()) return false;
  const std::string tmp = path + ".tmp";
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    if (!o) return false;
    o << file;
    if (!o.good()) return false;
  }
  platform::RestrictToOwner(tmp);
  std::error_code ec;
  std::filesystem::rename(tmp, path, ec);
  if (ec) return false;
  *key_b64 = key;
  return true;
}

// True when the entries are loaded. `reload` re-reads the store (another window may have saved). Locked, or key/data unreadable: false.
bool Shell::VaultOpen(bool reload) {
  if (vault_ && !reload) return true;
  CefRefPtr<CefDictionaryValue> st = ParseObj(VLockStatus(MonoSeconds()));
  if (!st || (st->GetBool("set") && !st->GetBool("unlocked"))) { vault_ = nullptr; return false; }
  const std::string token = StoredString(store_, "vault2");
  if (vault_key_.empty()) {
    std::string key;
    if (!VaultKeyLoad(&key, token.empty())) { vault_problem_ = true; vault_ = nullptr; return false; }
    vault_key_ = key;
    WipeStr(key);
  }
  if (token.empty()) { vault_problem_ = false; vault_ = CefListValue::Create(); return true; }
  std::string plain;
  if (!VOpen(vault_key_, token, &plain)) { vault_problem_ = true; vault_ = nullptr; return false; }
  CefRefPtr<CefValue> v = CefParseJSON(plain, JSON_PARSER_RFC);
  WipeStr(plain);
  if (!v || v->GetType() != VTYPE_LIST) { vault_problem_ = true; vault_ = nullptr; return false; }
  vault_problem_ = false;
  vault_ = v->GetList()->Copy();
  return true;
}

void Shell::VaultClose() {
  WipeStr(vault_key_);
  vault_ = nullptr;
}

bool Shell::VaultSave() {
  if (!vault_ || vault_key_.empty()) return false;
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetList(vault_->Copy());
  std::string json = Json(v);
  const std::string token = VSeal(vault_key_, json);
  WipeStr(json);
  if (token.empty()) return false;
  CefRefPtr<CefValue> bv = CefValue::Create();
  bv->SetString(token);
  return store_.Set("vault2", bv);
}

void Shell::AfterLoad(Tab* t) {
  auto b = BrowserOf(t);
  if (!b || !IsWebUrl(t->url) || !t->internal.empty()) return;
  AutoGroup(t);
  const std::string host = HostFrom(t->url);
  { const double z = ZoomFor(host, t->priv); if (std::fabs(z - t->zoom) > 0.001) { t->zoom = z; b->GetHost()->SetZoomLevel(z); } }
  if (host.size() > 11 && host.compare(host.size() - 11, 11, "youtube.com") == 0 && Setting("youtube_shield", true)) b->GetMainFrame()->ExecuteJavaScript(kYoutubeShield, "", 0);
  if (t->dark) b->GetMainFrame()->ExecuteJavaScript("document.documentElement.style.filter='invert(1) hue-rotate(180deg)'", "", 0);
  if (vault_ && !t->priv && t->url.rfind("https://", 0) == 0 && Setting("autofill", true)) {
    std::string h2 = host.rfind("www.", 0) == 0 ? host.substr(4) : host;
    CefRefPtr<CefDictionaryValue> best;
    for (size_t i = 0; i < vault_->GetSize(); ++i) {
      auto e = vault_->GetDictionary(i);
      std::string eh = e->GetString("host");
      if (eh.rfind("www.", 0) == 0) eh = eh.substr(4);
      if (eh == h2 && (!best || e->GetDouble("ts") > best->GetDouble("ts"))) best = e;
    }
    if (best) {
      b->GetMainFrame()->ExecuteJavaScript(std::string(kFillJs) + "(" + JsonEscape(best->GetString("user")) + "," + JsonEscape(best->GetString("pass")) + ")", "", 0);
      // auto_signin: only when this site has exactly one saved login, and never twice within a minute (a wrong password must not loop)
      int count = 0;
      for (size_t i = 0; i < vault_->GetSize(); ++i) { std::string eh = vault_->GetDictionary(i)->GetString("host"); if (eh.rfind("www.", 0) == 0) eh = eh.substr(4); if (eh == h2) ++count; }
      if (SettingBool("auto_signin") && count == 1 && !(autosignin_host_ == h2 && NowMs() - autosignin_at_ < 60000)) {
        autosignin_host_ = h2; autosignin_at_ = NowMs();
        b->GetMainFrame()->ExecuteJavaScript("setTimeout(function(){try{var p=document.querySelector('input[type=password]');if(!p||!p.value||!p.form)return;if(p.form.querySelectorAll('input[type=password]').length>1)return;if(p.form.requestSubmit)p.form.requestSubmit();else p.form.submit()}catch(e){}},400)", "", 0);
      }
    }
  }
}

// ───────────────────────── permissions ─────────────────────────
bool Shell::OnPermission(CefRefPtr<CefBrowser> b, const std::string& origin, uint32_t mask, bool media, std::function<void(bool)> decide) {
  Tab* t = ByBrowser(b);
  const bool priv = t && t->priv;
  if (t && t->untrusted) { decide(false); return true; }   // untrusted-site sandbox: nothing may use the camera, location, notifications ...
  const std::string label = PermLabels(mask, media);
  // SPS Browser's own pages (toolbar, menu, new tab) live under file:// and use the clipboard (copy link, paste): never ask about those.
  // A normal tab that opens some local .html file is still asked.
  const bool sps_internal_file = IsTrusted(b) || (origin.rfind("file://", 0) == 0 && (!t || !t->internal.empty()));
  if (sps_internal_file && ((!media && label == "clipboard") || label == "microphone")) { decide(true); return true; }
  CefRefPtr<CefDictionaryValue> site = store_.Dict("perms")->HasKey(origin) ? store_.Dict("perms")->GetDictionary(origin) : nullptr;
  if (site && site->HasKey(label)) { decide(site->GetBool(label)); return true; }
  if (!media && label == "notifications" && Setting("quiet_notification_ui", false)) {   // quiet mode: no prompt, the request is refused and a small notice is shown
    Notice("Notifications blocked quietly", origin + " asked to send notifications. Allow it in the site panel if you want them.", false);
    LogEvent("notification", origin, "quiet: not allowed");
    decide(false);
    return true;
  }
  if (perm_pending_) {
    if (pending_perm_.origin == origin && pending_perm_.label == label) {
      auto prev = pending_perm_.decide;
      pending_perm_.decide = [prev, decide](bool a) { prev(a); decide(a); };
      return true;
    }
    decide(false);
    return true;
  }
  perm_pending_ = true;
  pending_perm_ = {origin, label, media, priv, decide};
  EmitBar("perm", "perm", origin + " wants to use your " + label, {"Allow", "Allow once", "Block"});
  return true;
}

void Shell::OnFind(int count, int active) { EmitTo(chrome_view_, "find", "{\"count\":" + std::to_string(count) + ",\"active\":" + std::to_string(active) + "}"); }

void Shell::EmitBar(const std::string& id, const std::string& kind, const std::string& text, const std::vector<std::string>& buttons) {
  std::string bs = "[";
  for (size_t i = 0; i < buttons.size(); ++i) bs += (i ? "," : "") + JsonEscape(buttons[i]);
  EmitTo(chrome_view_, "bar", "{\"id\":" + JsonEscape(id) + ",\"kind\":" + JsonEscape(kind) + ",\"text\":" + JsonEscape(text) + ",\"buttons\":" + bs + "]}");
}

void Shell::SetChromeHeight(int h) {
  h = std::max(44, std::min(220, h));
  if (h == chrome_h_ || !chrome_view_) return;
  chrome_h_ = h;
  chrome_view_->InvalidateLayout();
  if (root_) root_->Layout();
}

int Shell::Sleepers() {
  int n = 0;
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  int mins = st->HasKey("tab_sleep_minutes") && st->GetType("tab_sleep_minutes") == VTYPE_INT ? st->GetInt("tab_sleep_minutes") : 0;
  if (mins <= 0 && (SettingBool("memory_saver") || SettingBool("tab_sleep_enabled"))) {
    const std::string mode = SettingStr("memory_saver_mode");
    mins = mode == "moderate" ? 240 : (mode == "maximum" ? 10 : (mode == "balanced" ? 60 : std::max(1, static_cast<int>(SettingNum("tab_memory_limit")))));
  }
  const int archive_hours = static_cast<int>(SettingNum("auto_archive_tabs_hours"));
  if (archive_hours > 0) {
    const int arch_mins = archive_hours * 60;
    mins = mins > 0 ? std::min(mins, arch_mins) : arch_mins;
  }
  if (mins > 0 && SettingStr("efficiency_mode") == "maximum") mins = std::max(1, mins / 2);
  if (mins > 0) {
    for (auto& t : tabs_) {
      if (t.id == active_ || t.pinned || t.sleeping || t.loading || !t.internal.empty() || !IsWebUrl(t.url) || !t.view) continue;
      if (NowMs() - t.last_active < static_cast<long long>(mins) * 60000) continue;
      DetachAndClose(t.view);
      t.view = nullptr;
      t.sleeping = true;
      ++n;
    }
    if (n) PushState();
  }
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->Sleepers(); }, CefRefPtr<Shell>(this)), 60000);
  return n;
}

void Shell::Quit_Cleanup() {
  PerfShutdown();
  CefRefPtr<CefListValue> sess = CefListValue::Create();
  for (auto& t : tabs_) if (!t.priv && IsWebUrl(t.url)) sess->SetString(sess->GetSize(), t.url);
  CefRefPtr<CefValue> sv = CefValue::Create();
  sv->SetList(sess);
  store_.Set("session", sv);
  if (SettingBool("save_last_workspace") && sess->GetSize() > 0) {   // keep the open pages as a workspace called "Last session"
    CefRefPtr<CefListValue> keep = sess->Copy();
    while (keep->GetSize() > 60) keep->Remove(keep->GetSize() - 1);
    store_.Dict("workspaces")->SetList("Last session", keep);
  }
  CefRefPtr<CefValue> wdv = store_.Get("watchdog_restart");
  const bool wd_restart = wdv && wdv->GetType() == VTYPE_BOOL && wdv->GetBool();   // a restart by the memory watchdog is not an exit: nothing is cleared
  if ((Setting("clear_on_exit", false) || SettingBool("forgetful_browsing")) && !wd_restart) {
    store_.Dict("workspaces")->Remove("Last session");
    CefRefPtr<CefValue> empty = CefValue::Create();
    empty->SetList(CefListValue::Create());
    store_.Set("history", empty);
    store_.Set("session", empty);
    if (auto cm = CefCookieManager::GetGlobalManager(nullptr)) cm->DeleteCookies("", "", nullptr);
    for (auto& kv : contexts_) if (auto cm = kv.second->GetCookieManager(nullptr)) cm->DeleteCookies("", "", nullptr);
    if (auto cm = CefCookieManager::GetGlobalManager(nullptr)) cm->FlushStore(nullptr);
  }
  VaultClose();  // wipes the key and the entries from memory
  VpnShutdown();  // stops the tunnel, the helper programs (wireproxy / Tor) and the local gateway
}

// ───────────────────────── vault commands (all from trusted pages only) ─────────────────────────
// Rules: the one-time code goes to a notification and NEVER into an answer; the lock record (a hash) never leaves this process;
// passwords typed by the user are wiped after use.
// ───────────────────────── password checkup ─────────────────────────
// Reused and weak passwords are found locally (Rust pwcheck.rs).  The leak check sends ONLY the first 5 characters of each password's SHA-1 to the
// HaveIBeenPwned range service, one password after the other, and compares the answer here.  The copies of the passwords made for the run are wiped at the end.
struct CheckupRun {
  std::vector<std::string> pws;                  // distinct passwords
  std::vector<std::vector<size_t>> groups;       // entry indices per password
  std::vector<std::string> id, site, user;       // per entry
  std::string local;                             // JSON array: reused + weak
  std::vector<std::string> leaked;               // JSON objects
  size_t next = 0, checked = 0;
  bool offline = false, stopped = false, finished = false;
  void Finish() {
    for (auto& p : pws) WipeStr(p);
    pws.clear();
    finished = true;
  }
};

namespace {
std::string EscField(const std::string& s) {
  std::string o;
  for (char c : s) { if (c == '\\') o += "\\\\"; else if (c == '\t') o += "\\t"; else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else o += c; }
  return o;
}
void CheckupStep(std::shared_ptr<CheckupRun> run) {
  if (run->finished) return;
  if (run->stopped || run->next >= run->pws.size()) { run->Finish(); return; }
  const size_t i = run->next++;
  const std::string url = "https://api.pwnedpasswords.com/range/" + PwRangePrefix(run->pws[i]);
  FetchText(url, 512 * 1024, [run, i](bool good, const std::string& body) {
    if (run->finished) return;
    if (!good) { run->offline = true; run->Finish(); return; }
    const long long n = PwRangeCount(body, run->pws[i]);
    if (n > 0) for (size_t e : run->groups[i]) run->leaked.push_back(PwLeakedIssue(run->id[e], run->site[e], run->user[e], n));
    ++run->checked;
    CheckupStep(run);
  });
}
}  // namespace

bool Shell::HandleVaultCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  auto fail = [&](int c, const char* why) { cb->Failure(c, why); return true; };
  const uint64_t now = MonoSeconds();
  if (!vault_ && !vault_problem_) VaultOpen();  // another window may have opened it already
  CefRefPtr<CefDictionaryValue> lock = ParseObj(VLockStatus(now));
  if (!lock) return fail(500, "vault lock unavailable");

  if (cmd == "vaultStatus") {
    lock->SetBool("damaged", vault_lock_damaged_);
    lock->SetBool("open", vault_ != nullptr);
    lock->SetBool("problem", vault_problem_);
    lock->SetInt("count", vault_ ? static_cast<int>(vault_->GetSize()) : 0);
    lock->SetBool("legacy", !StoredString(store_, "vault").empty());
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetDictionary(lock);
    return ok(Json(v));
  }
  if (cmd == "vaultUnlock") {
    std::string pw = Str(m, "password");
    const std::string raw = VLockVerify(pw, now);
    WipeStr(pw);
    CefRefPtr<CefDictionaryValue> r = ParseObj(raw);
    if (!r) return fail(500, "verify failed");
    if (!r->GetBool("ok")) return ok(raw);  // {"ok":false,"result":"wrong|wait","wait":N}
    VaultOpen(true);
    return ok(std::string("{\"ok\":true,\"count\":") + std::to_string(vault_ ? vault_->GetSize() : 0) + ",\"problem\":" + (vault_problem_ ? "true" : "false") + "}");
  }
  if (cmd == "vaultLock") {
    VLockLock();
    VaultClose();
    return ok();
  }
  if (cmd == "vaultCodeSend") {
    CefRefPtr<CefDictionaryValue> d = ParseObj(VLockCodeNew(now));
    if (!d) return fail(500, "code failed");
    if (!d->GetBool("ok")) return ok("{\"ok\":false,\"wait\":" + std::to_string(d->GetInt("wait")) + "}");
    std::string code = Str(d, "code");
    const bool shown = notify::Show("SPS Browser - your code", "Your code is " + code + "\nIt works for 5 minutes. Do not share it.");
    WipeStr(code);
    if (!shown) {
      VLockCodeCancel();  // the code was shown nowhere, so it must not be valid anywhere
      return ok("{\"ok\":false,\"error\":\"no_notifier\"}");
    }
    return ok("{\"ok\":true}");
  }
  if (cmd == "vaultCodeCheck") {
    std::string c = Str(m, "code");
    const std::string raw = VLockCodeCheck(c, now);
    WipeStr(c);
    return ok(raw.empty() ? "{\"ok\":false,\"result\":\"expired\"}" : raw);
  }
  if (cmd == "vaultSetPassword") {  // set or change; needs a verified code (enforced in Rust)
    const std::string previous = StoredString(store_, "vault_lock");
    std::string pw = Str(m, "password");
    const std::string raw = VLockSet(pw, now);
    WipeStr(pw);
    CefRefPtr<CefDictionaryValue> d = ParseObj(raw);
    if (!d) return fail(500, "set failed");
    if (!d->GetBool("ok")) return ok(raw);  // {"ok":false,"error":"too_short|too_long|locked|needs_code|internal"}
    CefRefPtr<CefValue> rv = CefValue::Create();
    rv->SetString(Str(d, "record"));
    if (!store_.Set("vault_lock", rv)) {
      VLockLoad(previous, now);  // could not save: go back to what is stored
      VaultStartup();
      return fail(500, "could not save the lock");
    }
    vault_lock_damaged_ = false;
    VaultOpen(true);
    return ok("{\"ok\":true}");
  }
  if (cmd == "vaultRemoveLock") {  // "forgot password" (after a verified code) or with the current password while open
    const std::string previous = StoredString(store_, "vault_lock");
    std::string pw = Str(m, "password");
    const std::string raw = VLockRemove(pw, now);
    WipeStr(pw);
    CefRefPtr<CefDictionaryValue> d = ParseObj(raw);
    if (!d) return fail(500, "remove failed");
    if (!d->GetBool("ok")) return ok(raw);  // {"ok":false,"error":"not_allowed|wrong|wait","wait":N}
    if (!store_.Set("vault_lock", CefValue::Create())) {
      VLockLoad(previous, now);
      VaultStartup();
      return fail(500, "could not save the change");
    }
    vault_lock_damaged_ = false;
    VaultOpen(true);  // the saved passwords are kept
    return ok("{\"ok\":true}");
  }
  if (cmd == "vaultUpgrade") {  // passwords of the earlier version (protected by a master password) move into the new vault
    const std::string blob = StoredString(store_, "vault");
    if (blob.empty()) return fail(404, "nothing to upgrade");
    if (!VaultOpen(true)) return fail(403, vault_problem_ ? "unreadable" : "locked");
    std::string master = Str(m, "master"), plain;
    const bool good = VaultDecrypt(master, blob, &plain);
    WipeStr(master);
    if (!good) return ok("{\"ok\":false}");
    CefRefPtr<CefValue> old = CefParseJSON(plain, JSON_PARSER_RFC);
    WipeStr(plain);
    if (!old || old->GetType() != VTYPE_LIST) return fail(500, "damaged vault");
    CefRefPtr<CefListValue> ol = old->GetList();
    int added = 0;
    for (size_t i = 0; i < ol->GetSize(); ++i) {
      if (ol->GetType(i) != VTYPE_DICTIONARY) continue;
      CefRefPtr<CefDictionaryValue> e = ol->GetDictionary(i);
      bool had = false;
      for (size_t j = 0; j < vault_->GetSize() && !had; ++j) { auto x = vault_->GetDictionary(j); had = x->GetString("host") == e->GetString("host") && x->GetString("user") == e->GetString("user"); }
      if (!had) { vault_->SetDictionary(vault_->GetSize(), e->Copy(false)); ++added; }
    }
    if (!VaultSave()) return fail(500, "could not save");
    store_.Set("vault", CefValue::Create());  // only after the new copy was saved
    return ok("{\"ok\":true,\"added\":" + std::to_string(added) + "}");
  }

  if (cmd == "vaultCheckupStatus" || cmd == "vaultCheckupStop") {
    auto r = checkup_;
    if (!r) return ok("{\"started\":false}");
    if (cmd == "vaultCheckupStop") { r->stopped = true; if (r->next >= r->pws.size() || r->finished) r->Finish(); }
    std::string issues = r->local;
    if (!r->leaked.empty()) {
      issues.pop_back();                                             // the closing ]
      for (size_t i = 0; i < r->leaked.size(); ++i) issues += (issues.size() > 1 ? "," : "") + r->leaked[i];
      issues += "]";
    }
    return ok(std::string("{\"started\":true,\"finished\":") + (r->finished ? "true" : "false") + ",\"offline\":" + (r->offline ? "true" : "false") + ",\"stopped\":" + (r->stopped ? "true" : "false") +
              ",\"checked\":" + std::to_string(r->checked) + ",\"total\":" + std::to_string(r->groups.size()) + ",\"entries\":" + std::to_string(r->id.size()) + ",\"issues\":" + issues + "}");
  }

  if (!VaultOpen()) return fail(403, vault_problem_ ? "unreadable" : "locked");
  if (cmd == "vaultCheckup") {   // reused / weak right away, leaked one password after the other (only when the person pressed the button: "leaks":true)
    if (checkup_ && !checkup_->finished) return ok("{\"ok\":false,\"error\":\"A checkup is already running.\"}");
    auto run = std::make_shared<CheckupRun>();
    std::string text;
    std::map<std::string, size_t> index;
    for (size_t i = 0; i < vault_->GetSize(); ++i) {
      auto e = vault_->GetDictionary(i);
      const std::string pw = e->GetString("pass");
      run->id.push_back(std::to_string(i)); run->site.push_back(e->GetString("host")); run->user.push_back(e->GetString("user"));
      text += std::to_string(i) + "\t" + EscField(e->GetString("host")) + "\t" + EscField(e->GetString("user")) + "\t" + EscField(pw) + "\n";
      if (pw.empty()) continue;
      auto it = index.find(pw);
      if (it == index.end()) { index[pw] = run->pws.size(); run->pws.push_back(pw); run->groups.push_back({i}); }
      else run->groups[it->second].push_back(i);
    }
    run->local = PwLocalIssues(text);
    WipeStr(text);
    checkup_ = run;
    if (m->GetBool("leaks") && !run->pws.empty()) CheckupStep(run);
    else run->Finish();
    return ok("{\"ok\":true}");
  }
  if (cmd == "vaultExport") {   // csv (NOT encrypted, the page warns) or an encrypted backup (Argon2 + ChaCha20-Poly1305, passphrase chosen here); the lock password is asked again when one is set
    if (lock->GetBool("set")) {
      std::string pw = Str(m, "password");
      const std::string raw = VLockVerify(pw, now);
      WipeStr(pw);
      CefRefPtr<CefDictionaryValue> r = ParseObj(raw);
      if (!r) return fail(500, "verify failed");
      if (!r->GetBool("ok")) return ok(raw);
    }
    const std::string fmt = Str(m, "format");
    std::string text;
    if (fmt == "csv") {
      auto q = [](const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"') o += "\"\""; else o += c; } return o + "\""; };
      text = "name,url,username,password\r\n";
      for (size_t i = 0; i < vault_->GetSize(); ++i) {
        auto e = vault_->GetDictionary(i);
        text += q(e->GetString("host")) + "," + q(std::string("https://") + e->GetString("host").ToString()) + "," + q(e->GetString("user")) + "," + q(e->GetString("pass")) + "\r\n";
      }
    } else if (fmt == "encrypted") {
      std::string pass = Str(m, "passphrase");
      if (pass.size() < 8) { WipeStr(pass); return ok("{\"ok\":false,\"error\":\"short\"}"); }
      std::ostringstream o;
      o << "{\"app\":\"SPS Browser passwords\",\"version\":1,\"items\":[";
      for (size_t i = 0; i < vault_->GetSize(); ++i) {
        auto e = vault_->GetDictionary(i);
        o << (i ? "," : "") << "{\"host\":" << JsonEscape(e->GetString("host")) << ",\"user\":" << JsonEscape(e->GetString("user")) << ",\"pass\":" << JsonEscape(e->GetString("pass")) << "}";
      }
      o << "]}";
      std::string plain = o.str(), blob;
      const bool good = VaultEncrypt(pass, plain, &blob);
      WipeStr(plain); WipeStr(pass);
      if (!good) return fail(500, "encryption failed");
      text = "SPSPW1\n" + blob + "\n";
    } else return fail(400, "unknown format");
    const std::string name = fmt == "csv" ? "sps_passwords.csv" : "sps_passwords.spspw";
    const std::string out = "{\"ok\":true,\"filename\":" + JsonEscape(name) + ",\"text\":" + JsonEscape(text) + ",\"count\":" + std::to_string(vault_->GetSize()) + "}";
    WipeStr(text);
    return ok(out);
  }
  if (cmd == "vaultImportBackup") {   // the file made by vaultExport "encrypted"; exact duplicates (site + user + password) are skipped
    std::string text = Str(m, "text"), pass = Str(m, "passphrase");
    if (text.rfind("SPSPW1", 0) != 0) { WipeStr(pass); return ok("{\"ok\":false,\"error\":\"format\"}"); }
    std::string blob = text.substr(6);
    while (!blob.empty() && (blob.front() == '\n' || blob.front() == '\r' || blob.front() == ' ')) blob.erase(blob.begin());
    while (!blob.empty() && (blob.back() == '\n' || blob.back() == '\r' || blob.back() == ' ')) blob.pop_back();
    std::string plain;
    const bool good = VaultDecrypt(pass, blob, &plain);
    WipeStr(pass);
    if (!good) return ok("{\"ok\":false,\"error\":\"wrong\"}");
    CefRefPtr<CefDictionaryValue> d = ParseObj(plain);
    WipeStr(plain);
    if (!d || !d->HasKey("items") || d->GetType("items") != VTYPE_LIST) return ok("{\"ok\":false,\"error\":\"format\"}");
    VaultOpen(true);
    if (!vault_) return fail(403, "locked");
    auto items = d->GetList("items");
    int added = 0, skipped = 0;
    for (size_t i = 0; i < items->GetSize() && i < 20000; ++i) {
      if (items->GetType(i) != VTYPE_DICTIONARY) continue;
      auto it = items->GetDictionary(i);
      const std::string host = it->GetString("host"), user = it->GetString("user"), pw = it->GetString("pass");
      if (host.empty() || pw.empty()) continue;
      bool dup = false;
      for (size_t k = 0; k < vault_->GetSize() && !dup; ++k) { auto e = vault_->GetDictionary(k); dup = e->GetString("host") == host && e->GetString("user") == user && e->GetString("pass") == pw; }
      if (dup) { ++skipped; continue; }
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("host", host); e->SetString("user", user); e->SetString("pass", pw); e->SetDouble("ts", static_cast<double>(NowMs()));
      vault_->SetDictionary(vault_->GetSize(), e);
      ++added;
    }
    if (added && !VaultSave()) return fail(500, "could not save");
    return ok("{\"ok\":true,\"added\":" + std::to_string(added) + ",\"skipped\":" + std::to_string(skipped) + "}");
  }
  if (cmd == "vaultUpdate") {   // change a saved login: host, user and/or password (empty password = keep)
    VaultOpen(true);
    if (!vault_) return fail(403, "locked");
    const size_t i = static_cast<size_t>(m->GetInt("id"));
    if (i >= vault_->GetSize()) return fail(404, "no such entry");
    auto e = vault_->GetDictionary(i)->Copy(false);
    std::string pw = Str(m, "pass");
    const std::string hostIn = Str(m, "host");
    if (!hostIn.empty()) {
      const std::string host = HostFrom(hostIn.find("://") == std::string::npos ? "https://" + hostIn : hostIn);
      if (host.empty()) { WipeStr(pw); return fail(400, "bad site"); }
      e->SetString("host", host);
    }
    if (m->HasKey("user")) e->SetString("user", Str(m, "user"));
    if (!pw.empty()) e->SetString("pass", pw);
    WipeStr(pw);
    e->SetDouble("ts", static_cast<double>(NowMs()));
    vault_->SetDictionary(i, e);
    if (!VaultSave()) return fail(500, "could not save");
    return ok("{\"ok\":true}");
  }
  if (cmd == "vaultList") {
    std::ostringstream o;
    o << "[";
    for (size_t i = 0; i < vault_->GetSize(); ++i) {
      auto e = vault_->GetDictionary(i);
      o << (i ? "," : "") << "{\"id\":" << i << ",\"host\":" << JsonEscape(e->GetString("host")) << ",\"user\":" << JsonEscape(e->GetString("user")) << ",\"ts\":" << static_cast<long long>(e->GetDouble("ts")) << "}";
    }
    return ok(o.str() + "]");
  }
  if (cmd == "vaultReveal") {
    const size_t i = static_cast<size_t>(m->GetInt("id"));
    if (i >= vault_->GetSize()) return fail(404, "no such entry");
    return ok("{\"pass\":" + JsonEscape(vault_->GetDictionary(i)->GetString("pass")) + "}");
  }
  if (cmd == "vaultAdd" || cmd == "vaultImport") {
    VaultOpen(true);  // another window may have saved meanwhile
    if (!vault_) return fail(403, "locked");
    std::vector<CefRefPtr<CefDictionaryValue>> items;
    if (cmd == "vaultAdd") items.push_back(m);
    else if (m->HasKey("items") && m->GetType("items") == VTYPE_LIST) { auto l = m->GetList("items"); for (size_t i = 0; i < l->GetSize() && i < 5000; ++i) if (l->GetType(i) == VTYPE_DICTIONARY) items.push_back(l->GetDictionary(i)); }
    int added = 0;
    for (auto& it : items) {
      std::string host = HostFrom(Str(it, "host").find("://") == std::string::npos ? "https://" + Str(it, "host") : Str(it, "host"));
      if (host.empty() || Str(it, "pass").empty()) continue;
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("host", host); e->SetString("user", Str(it, "user")); e->SetString("pass", Str(it, "pass")); e->SetDouble("ts", static_cast<double>(NowMs()));
      vault_->SetDictionary(vault_->GetSize(), e);
      ++added;
    }
    if (added && !VaultSave()) return fail(500, "could not save");
    return ok("{\"added\":" + std::to_string(added) + "}");
  }
  if (cmd == "vaultDelete") {
    VaultOpen(true);
    if (!vault_) return fail(403, "locked");
    const size_t i = static_cast<size_t>(m->GetInt("id"));
    if (i < vault_->GetSize()) { vault_->Remove(i); if (!VaultSave()) return fail(500, "could not save"); }
    return ok();
  }
  if (cmd == "vaultDestroy") {  // deletes every saved password; the lock (if any) stays
    if (lock->GetBool("set")) {
      std::string pw = Str(m, "password");
      const std::string raw = VLockVerify(pw, now);
      WipeStr(pw);
      CefRefPtr<CefDictionaryValue> r = ParseObj(raw);
      if (!r) return fail(500, "verify failed");
      if (!r->GetBool("ok")) return ok(raw);
    }
    if (!store_.Set("vault2", CefValue::Create())) return fail(500, "could not delete");
    vault_ = CefListValue::Create();
    return ok("{\"ok\":true}");
  }
  return fail(400, "unknown vault command");
}

// Safe-video-player PIN (Rust: pin.rs). Only the salted hash is stored, in the setting safe_player_pin.
namespace { int g_pin_fails = 0; double g_pin_until = 0; }
bool Shell::SafePlayerOn() { return SettingBool("safe_player_on"); }
bool Shell::SafePlayerLocked() { return SafePlayerOn() && !SettingStr("safe_player_pin").empty(); }
bool Shell::SafePinOk(const std::string& pin, int* wait) {
  if (wait) *wait = 0;
  const std::string stored = SettingStr("safe_player_pin");
  if (stored.empty()) return true;
  const double now = static_cast<double>(MonoSeconds());
  if (now < g_pin_until) { if (wait) *wait = static_cast<int>(g_pin_until - now) + 1; return false; }
  if (PinCheck(stored, pin)) { g_pin_fails = 0; return true; }
  if (++g_pin_fails >= 5) { g_pin_until = now + 30.0 * static_cast<double>(1 << std::min(g_pin_fails - 5, 5)); if (wait) *wait = static_cast<int>(g_pin_until - now); }
  return false;
}

bool Shell::HandlePinCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  const std::string stored = SettingStr("safe_player_pin");
  std::string cur = Str(m, "current"), nw = Str(m, "new"), pin = Str(m, "pin");
  bool handled = true;
  if (cmd == "pinCheck") {
    int wait = 0;
    const bool good = SafePinOk(pin, &wait);
    ok(std::string("{\"ok\":") + (good ? "true" : "false") + ",\"set\":" + (stored.empty() ? "false" : "true") + ",\"wait\":" + std::to_string(wait) + "}");
  } else {
    int wait = 0;
    if (!stored.empty() && !SafePinOk(cur, &wait)) {   // the same wrong-try counter as pinCheck
      ok(std::string("{\"ok\":false,\"error\":") + JsonEscape(wait ? "Too many wrong PINs. Try again in " + std::to_string(wait) + " seconds." : "Wrong PIN.") + ",\"wait\":" + std::to_string(wait) + "}");
      WipeStr(cur); WipeStr(nw); WipeStr(pin);
      return true;
    }
    const std::string raw = PinChange(stored, cur, nw);
    CefRefPtr<CefDictionaryValue> d = ParseObj(raw);
    if (!d || !d->GetBool("ok")) {
      ok(raw.empty() ? "{\"ok\":false,\"error\":\"internal\"}" : raw);
    } else {
      const std::string value = Str(d, "value");
      store_.Dict("settings")->SetString("safe_player_pin", value);
      store_.Save();
      OnSettingChanged("safe_player_pin");
      ok(std::string("{\"ok\":true,\"set\":") + (value.empty() ? "false" : "true") + "}");
    }
  }
  WipeStr(cur); WipeStr(nw); WipeStr(pin);
  return handled;
}

// ───────────────────────── command dispatcher for the features ─────────────────────────
bool Shell::HandleFeatureCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* t) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  auto fail = [&](int c, const char* why) { cb->Failure(c, why); return true; };
  auto b = BrowserOf(t);

  if (cmd == "chromeHeight") { SetChromeHeight(m->GetInt("h")); return ok(); }
  if (cmd == "cmdId") { Command(m->GetInt("id")); return ok(); }
  if (cmd == "currentPage") return ok("{\"url\":" + JsonEscape(t ? t->url : "") + ",\"title\":" + JsonEscape(t ? t->title : "") + ",\"priv\":" + (t && t->priv ? "true" : "false") + "}");
  if (cmd == "barAction") {
    const std::string id = Str(m, "id"), act = Str(m, "action");
    if (id == "updready") { if (act == "Restart and update") LaunchReadyInstaller(); else if (act == "Restart now") RestartBrowser(); return ok(); }
    if (id == "threat") { if (act == "Details") OpenTab("sps://dashboard#threat", true, false); return ok(); }
    if (id == "defbrowser") { DefaultBrowserSeen(); if (act == "Set as default") OpenInternal("sps://default-browser"); return ok(); }
    if (id == "sbxfile") return SandboxBarAction(act) ? ok() : fail(500, "failed");
    if (id == "dialog") { CefRefPtr<CefDictionaryValue> d2 = CefDictionaryValue::Create(); d2->SetString("action", act); return HandleMoreCommand("dialogAnswer", d2, cb, t); }
    if (id == "pw") {
      if (pw_pending_ && VaultOpen(true) && (act == "Save" || act == "Update")) {
        bool done = false;
        for (size_t i = 0; i < vault_->GetSize() && !done; ++i) {
          auto e = vault_->GetDictionary(i);
          if (e->GetString("host") == pending_pw_.host && e->GetString("user") == pending_pw_.user) { e->SetString("pass", pending_pw_.pass); e->SetDouble("ts", static_cast<double>(NowMs())); done = true; }
        }
        if (!done) {
          CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
          e->SetString("host", pending_pw_.host); e->SetString("user", pending_pw_.user); e->SetString("pass", pending_pw_.pass); e->SetDouble("ts", static_cast<double>(NowMs()));
          vault_->SetDictionary(vault_->GetSize(), e);
        }
        VaultSave();
        Notice("Password saved", "", false);
      } else if (act == "Never") {
        CefRefPtr<CefValue> v = store_.Get("pw_never");
        CefRefPtr<CefListValue> l = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
        l->SetString(l->GetSize(), pending_pw_.host);
        CefRefPtr<CefValue> nv = CefValue::Create();
        nv->SetList(l);
        store_.Set("pw_never", nv);
      }
      pending_pw_ = {};
      pw_pending_ = false;
    } else if (id == "quit") {
      if (act == "Close") { close_confirmed_ = true; if (window_) window_->Close(); }
    } else if (id == "closeform") {
      if (act == "Close" && pending_close_id_) RequestCloseTab(pending_close_id_, true);
      pending_close_id_ = 0;
    } else if (id == "translate") {
      if (act == "Translate" && !pending_translate_.empty()) { Navigate(pending_translate_); }
      pending_translate_.clear();
    } else if (id == "bigdl") {
      DownloadBigAnswer(act);
    } else if (id == "perm" && perm_pending_) {
      const bool allow = act == "Allow" || act == "Allow once";
      if (act == "Allow" || act == "Allow once" || act == "Block") {
        if (!pending_perm_.priv && act != "Allow once") {   // "Allow once" is asked again next time; Allow and Block are remembered for the site
          CefRefPtr<CefDictionaryValue> all = store_.Dict("perms");
          CefRefPtr<CefDictionaryValue> site = all->HasKey(pending_perm_.origin) ? all->GetDictionary(pending_perm_.origin)->Copy(false) : CefDictionaryValue::Create();
          site->SetBool(pending_perm_.label, allow);
          all->SetDictionary(pending_perm_.origin, site);
          store_.Save();
        }
        pending_perm_.decide(allow);
      } else pending_perm_.decide(false);
      pending_perm_ = {};
      perm_pending_ = false;
    }
    return ok();
  }

  // ----- find / zoom -----
  if (cmd == "find") { if (b) b->GetHost()->Find(Str(m, "text"), m->GetBool("forward"), false, m->GetBool("next")); return ok(); }
  if (cmd == "findStop") { if (b) b->GetHost()->StopFinding(true); return ok(); }

  // ----- downloads -----
  if (cmd == "dlList") {
    std::ostringstream o;
    o << "[";
    for (size_t i = 0; i < downloads_.size(); ++i) {
      const Dl& d = downloads_[i];
      o << (i ? "," : "") << "{\"id\":" << d.id << ",\"name\":" << JsonEscape(d.name) << ",\"url\":" << JsonEscape(d.url) << ",\"state\":" << JsonEscape(d.state) << ",\"percent\":" << d.percent
        << ",\"bytes\":" << d.bytes << ",\"total\":" << d.total << ",\"speedBps\":" << d.speed_bps << ",\"etaSec\":" << d.eta_sec << ",\"why\":" << JsonEscape(d.why) << ",\"scan\":" << JsonEscape(d.scan) << ",\"queued\":" << (d.held ? "true" : "false") << ",\"autoOpen\":" << (d.auto_open ? "true" : "false") << "}";
    }
    return ok(o.str() + "]");
  }
  if (cmd == "dlOpenFolder") { platform::OpenPath(DownloadsDir()); return ok(); }
  if (cmd == "dlPause" || cmd == "dlResume" || cmd == "dlCancel" || cmd == "dlOpen" || cmd == "dlShow" || cmd == "dlRemove" || cmd == "dlDelete" || cmd == "dlRetry" || cmd == "dlAutoOpen") {
    const uint32_t id = static_cast<uint32_t>(m->GetInt("id"));
    auto it = std::find_if(downloads_.begin(), downloads_.end(), [&](const Dl& d) { return d.id == id; });
    if (it == downloads_.end()) return fail(404, "no such download");
    if (cmd == "dlPause" && (it->cb || IsFastDlActive(id))) {
      const long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
      it->user_paused = true; it->held = false; it->queued = false;
      it->want_state = "paused"; it->op_until_ms = now_ms + 2000;
      it->state = "paused"; it->speed_bps = 0; it->eta_sec = -1;
      if (it->cb) it->cb->Pause();
      else FastDlPause(id);
      ResumeQueued();
      EmitDownloads();
    }
    else if (cmd == "dlResume") {
      const long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
      it->user_paused = false; it->held = false; it->queued = false;
      it->prev_ms = 0; it->prev_bytes = it->bytes; it->speed_bps = 0; it->eta_sec = -1;
      if (it->cb && (it->state == "paused" || it->state == "progress")) {
        it->want_state = "progress"; it->op_until_ms = now_ms + 2000;
        it->state = "progress";
        it->cb->Resume();
      } else if (!it->url.empty()) {
        const std::string u = it->url;
        downloads_.erase(it);
        if (auto br = BrowserOf(Active())) br->GetHost()->StartDownload(u);
        else if (b) b->GetHost()->StartDownload(u);
      }
      EmitDownloads();
    }
    else if (cmd == "dlCancel") {
      const bool was_done = (it->state == "done");
      const std::string cpath = it->path, cwhy = it->why;
      it->user_paused = false; it->held = false; it->queued = false;
      it->want_state.clear(); it->op_until_ms = 0;
      it->state = "canceled"; it->speed_bps = 0; it->eta_sec = -1;
      auto ccb = it->cb; it->cb = nullptr;
      if (ccb) ccb->Cancel();
      FastDlCancel(id);
      if (!was_done) {
        RemovePartialDownloadFiles(cpath, cwhy);
        CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string p, std::string w) { if (s && !s->gone_) s->RemovePartialDownloadFiles(p, w); }, CefRefPtr<Shell>(this), cpath, cwhy), 500);
      }
      ResumeQueued();
      EmitDownloads();
    }
    else if (cmd == "dlOpen" && it->state == "done" && !it->path.empty()) {
      if (it->scan == "threat") return fail(403, "this file was flagged by the antivirus scan");
      if (it->scan == "scanning") return fail(409, "scan still running");
      platform::OpenPath(it->path);
    }
    else if (cmd == "dlShow" && !it->path.empty()) platform::ShowInFolder(it->path);
    else if (cmd == "dlRemove") { FastDlCancel(id); if (it->state != "done") RemovePartialDownloadFiles(it->path, it->why); downloads_.erase(it); ResumeQueued(); EmitDownloads(); }
    else if (cmd == "dlDelete") { FastDlCancel(id); if (!it->path.empty()) std::remove(it->path.c_str()); downloads_.erase(it); ResumeQueued(); EmitDownloads(); }
    else if (cmd == "dlAutoOpen") {
      if (it->state == "progress" || it->state == "paused") {
        it->auto_open = m->HasKey("on") ? m->GetBool("on") : !it->auto_open;
        EmitDownloads();
        return ok("{\"autoOpen\":" + std::string(it->auto_open ? "true" : "false") + "}");
      }
      return ok("{\"autoOpen\":false}");
    }
    else if (cmd == "dlRetry") { const std::string u = it->url; downloads_.erase(it); if (!u.empty()) { if (auto br = BrowserOf(Active())) br->GetHost()->StartDownload(u); else if (b) b->GetHost()->StartDownload(u); } EmitDownloads(); }
    return ok();
  }

  // ----- password vault -----
  if (cmd == "secLogGet") {   // session-only security events (sps://security-log)
    return ok("{\"events\":" + SecLogJson(m->GetType("kind") == VTYPE_STRING ? m->GetString("kind").ToString() : "") + "}");
  }
  if (cmd == "secLogClear") { seclog_.clear(); return ok(); }
  if (cmd == "notesGet") {   // the notes of this profile (sps://notes)
    CefRefPtr<CefValue> v = store_.Get("notes");
    return ok(std::string("{\"notes\":") + (v && v->GetType() == VTYPE_LIST ? CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString() : "[]") + "}");
  }
  if (cmd == "notesSave") {   // validated and capped here, not trusted from the page
    if (!m->HasKey("notes") || m->GetType("notes") != VTYPE_LIST) return ok("{\"ok\":false,\"error\":\"bad data\"}");
    auto in = m->GetList("notes");
    if (in->GetSize() > 1000) return ok("{\"ok\":false,\"error\":\"Too many notes (1000 at most).\"}");
    CefRefPtr<CefListValue> out = CefListValue::Create();
    size_t total = 0;
    for (size_t i = 0; i < in->GetSize(); ++i) {
      if (in->GetType(i) != VTYPE_DICTIONARY) continue;
      auto d = in->GetDictionary(i);
      std::string content = d->GetType("content") == VTYPE_STRING ? d->GetString("content").ToString() : "";
      std::string title = d->GetType("title") == VTYPE_STRING ? d->GetString("title").ToString() : "";
      if (content.size() > 400 * 1024) return ok("{\"ok\":false,\"error\":\"One note is too long (400 KB at most).\"}");
      if (title.size() > 800) title.resize(800);
      total += content.size() + title.size();
      if (total > 8 * 1024 * 1024) return ok("{\"ok\":false,\"error\":\"The notes are too big together (8 MB at most).\"}");
      std::string nid = d->GetType("id") == VTYPE_STRING ? d->GetString("id").ToString() : "";
      if (nid.empty() || nid.size() > 64) return ok("{\"ok\":false,\"error\":\"bad data\"}");
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetString("id", nid); e->SetString("title", title); e->SetString("content", content);
      e->SetString("created", d->GetType("created") == VTYPE_STRING ? d->GetString("created").ToString().substr(0, 40) : "");
      e->SetString("updated", d->GetType("updated") == VTYPE_STRING ? d->GetString("updated").ToString().substr(0, 40) : "");
      e->SetBool("pinned", d->GetType("pinned") == VTYPE_BOOL && d->GetBool("pinned"));
      out->SetDictionary(out->GetSize(), e);
    }
    CefRefPtr<CefValue> val = CefValue::Create();
    val->SetList(out);
    if (!store_.Set("notes", val)) return ok("{\"ok\":false,\"error\":\"Could not save the notes.\"}");
    return ok("{\"ok\":true}");
  }
  if (cmd == "pwStrength") {   // strength meter of the password dialogs and the generator (nothing is stored or sent)
    std::string pw = Str(m, "pass");
    const std::string r = PwStrength(pw);
    WipeStr(pw);
    return ok(r);
  }
  if (cmd == "pwGenerate") {   // mode 0 = characters, 1 = words
    unsigned flags = 0;
    if (m->GetBool("upper")) flags |= 1;
    if (m->GetBool("lower")) flags |= 2;
    if (m->GetBool("digits")) flags |= 4;
    if (m->GetBool("symbols")) flags |= 8;
    if (m->GetBool("noAmbiguous")) flags |= 16;
    if (m->GetBool("capitalize")) flags |= 32;
    if (m->GetBool("addNumber")) flags |= 64;
    return ok(PwGenerate(m->GetInt("mode"), m->GetInt("length"), flags, Str(m, "sep")));
  }
  if (cmd.rfind("vault", 0) == 0) return HandleVaultCommand(cmd, m, cb);
  if (cmd == "pinCheck" || cmd == "pinChange") return HandlePinCommand(cmd, m, cb);

  // ----- cookies / clear data -----
  if (cmd == "cookieList" || cmd == "cookieDelete" || cmd == "cookieClear") {
    auto ctx = ContextFor(t && t->priv, t ? t->profile : "");
    auto cm = ctx ? ctx->GetCookieManager(nullptr) : CefCookieManager::GetGlobalManager(nullptr);
    if (!cm) return fail(500, "no cookie manager");
    if (cmd == "cookieList") { cm->VisitAllCookies(new CookieList(cb)); return true; }
    if (cmd == "cookieDelete") { cm->VisitAllCookies(new CookieDeleter(Str(m, "domain"), 0, cb)); return true; }
    cm->VisitAllCookies(new CookieDeleter("", 0, cb));
    return true;
  }
  if (cmd == "clearData") {
    const std::string range = Str(m, "range");
    long long ms = range == "hour" ? 3600000LL : range == "day" ? 86400000LL : range == "week" ? 7 * 86400000LL : range == "month" ? 30 * 86400000LL : -1;
    const long long cutoff_unix_ms = ms < 0 ? 0 : NowMs() - ms;
    const long long cutoff_win_us = ms < 0 ? 0 : (cutoff_unix_ms + 11644473600000LL) * 1000;
    if (m->GetBool("history")) {
      CefRefPtr<CefValue> v = store_.Get("history");
      CefRefPtr<CefListValue> keep = CefListValue::Create();
      if (ms >= 0 && v && v->GetType() == VTYPE_LIST)
        for (size_t i = 0; i < v->GetList()->GetSize(); ++i) { auto e = v->GetList()->GetDictionary(i); if (e->GetDouble("ts") * 1000.0 < static_cast<double>(cutoff_unix_ms)) keep->SetDictionary(keep->GetSize(), e->Copy(false)); }
      CefRefPtr<CefValue> nv = CefValue::Create();
      nv->SetList(keep);
      store_.Set("history", nv);
    }
    if (m->GetBool("downloads")) downloads_.clear();
    if (m->GetBool("forms")) { store_.Dict("forms")->Clear(); store_.Save(); }
    if (m->GetBool("cookies")) {
      if (auto cm = CefCookieManager::GetGlobalManager(nullptr)) cm->VisitAllCookies(new CookieDeleter("", cutoff_win_us, nullptr));
      for (auto& kv : contexts_) if (auto cm = kv.second->GetCookieManager(nullptr)) cm->VisitAllCookies(new CookieDeleter("", cutoff_win_us, nullptr));
    }
    if (m->GetBool("cache"))
      for (auto& tab : tabs_) if (tab.view && tab.view->GetBrowser()) { DevCall(&tab, "Network.clearBrowserCache", CefDictionaryValue::Create(), [](bool, const std::string&) {}); break; }
    return ok();
  }

  // ----- permissions list / revoke -----
  if (cmd == "permList") { return ok(Json([&] { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(store_.Dict("perms")->Copy(false)); return v; }())); }
  if (cmd == "permRevoke") {
    CefRefPtr<CefDictionaryValue> all = store_.Dict("perms");
    const std::string origin = Str(m, "origin"), label = Str(m, "label");
    if (all->HasKey(origin)) {
      auto site = all->GetDictionary(origin)->Copy(false);
      if (label.empty()) all->Remove(origin); else { site->Remove(label); if (site->GetSize() == 0) all->Remove(origin); else all->SetDictionary(origin, site); }
      store_.Save();
    }
    return ok();
  }

  // ----- profiles -----
  if (cmd == "profileList") {
    Store& gs = GlobalStore();
    CefRefPtr<CefValue> v = gs.Get("profiles");
    std::string o = "[\"Default\"";
    if (v && v->GetType() == VTYPE_LIST) for (size_t i = 0; i < v->GetList()->GetSize(); ++i) o += "," + JsonEscape(v->GetList()->GetString(i));
    std::string em = "{";
    CefRefPtr<CefValue> ev = gs.Get("profile_emails");
    if (ev && ev->GetType() == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> ed = ev->GetDictionary();
      CefDictionaryValue::KeyList keys;
      ed->GetKeys(keys);
      bool first = true;
      for (const auto& k : keys) {
        if (ed->GetType(k) == VTYPE_STRING) {
          em += (first ? "" : ",") + JsonEscape(k.ToString()) + ":" + JsonEscape(ed->GetString(k).ToString());
          first = false;
        }
      }
    }
    em += "}";
    auto OpenList = []() { std::string r = "["; bool f = true; for (const std::string& n : Shell::OpenProfiles()) { r += (f ? "" : ",") + JsonEscape(n); f = false; } return r + "]"; };
    return ok("{\"profiles\":" + o + "],\"emails\":" + em + ",\"active\":" + JsonEscape(ProfileName()) + ",\"open\":" + OpenList() + ",\"picker\":" + (picker_ ? "true" : "false") + "}");
  }
  if (cmd == "profileCreate") {
    std::string n = Str(m, "name");
    const std::string email = Str(m, "email");
    const bool sign_in = m->GetType("signIn") == VTYPE_BOOL && m->GetBool("signIn");
    if (!email.empty()) {
      const size_t at = email.find('@');
      const size_t dot = at == std::string::npos ? std::string::npos : email.find('.', at + 1);
      bool bad_ch = false;
      for (unsigned char c : email) if (c <= 0x20 || c >= 0x7f) bad_ch = true;
      if (email.size() > 120 || at == std::string::npos || at == 0 || dot == std::string::npos || dot + 1 >= email.size() || bad_ch) {
        return fail(400, "invalid email address");
      }
    }
    Store& gs = GlobalStore();
    CefRefPtr<CefValue> v = gs.Get("profiles");
    CefRefPtr<CefListValue> l = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
    if (n.empty() && !email.empty()) {
      // Auto-derive a clean profile name from the email prefix (e.g. alice.smith@gmail.com -> alice_smith).
      std::string base = email.substr(0, email.find('@'));
      for (char& c : base) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!std::isalnum(uc) && c != '-' && c != '_' && c != ' ') c = '_';
      }
      if (base.size() > 20) base.resize(20);
      if (base.empty() || base == "Default") base = "Google";
      std::string cand = base;
      int suffix = 2;
      auto exists = [&](const std::string& x) {
        if (x == "Default") return true;
        for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetString(i) == x) return true;
        return false;
      };
      while (exists(cand) && suffix < 100) cand = base.substr(0, 20) + " " + std::to_string(suffix++);
      n = cand;
    } else if (n.empty() && sign_in) {
      n = "Google";
      int suffix = 2;
      auto exists = [&](const std::string& x) {
        for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetString(i) == x) return true;
        return false;
      };
      std::string cand = n;
      while (exists(cand) && suffix < 100) cand = "Google " + std::to_string(suffix++);
      n = cand;
    }
    if (!SafeProfile(n) || n == "Default") return fail(400, "use letters, numbers, space, - or _ (max 24)");
    for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetString(i) == n) return fail(409, "exists");
    l->SetString(l->GetSize(), n);
    CefRefPtr<CefValue> nv = CefValue::Create();
    nv->SetList(l);
    gs.Set("profiles", nv);
    if (!email.empty()) {
      CefRefPtr<CefValue> ev = gs.Get("profile_emails");
      CefRefPtr<CefDictionaryValue> ed = ev && ev->GetType() == VTYPE_DICTIONARY ? ev->GetDictionary()->Copy(false) : CefDictionaryValue::Create();
      ed->SetString(n, email);
      CefRefPtr<CefValue> nev = CefValue::Create();
      nev->SetDictionary(ed);
      gs.Set("profile_emails", nev);
    }
    gs.Save();
    if (sign_in) {
      std::string login_url = "https://accounts.google.com/ServiceLogin";
      if (!email.empty()) {
        login_url += "?Email=" + CefURIEncode(email, true).ToString();
      }
      if (picker_) {
        gs.Dict("settings")->SetString("profile", n);
        gs.Save();
      }
      OpenProfileWindow(n, false, login_url);
    }
    return ok("{\"ok\":true,\"name\":" + JsonEscape(n) + ",\"email\":" + JsonEscape(email) + "}");
  }
  if (cmd == "winCtl") return ok(WindowCtl(Str(m, "op")));
  if (cmd == "openProfilePicker") { OpenProfilePicker(); return ok(); }
  if (cmd == "profileSwitch") {
    const std::string n = Str(m, "name");
    if (n != "Default" && !SafeProfile(n)) return fail(400, "bad name");
    const bool force_new = m->GetType("forceNew") == VTYPE_BOOL && m->GetBool("forceNew");
    if (picker_) { PickerDone(n, force_new); return ok(); }   // chosen in the profile picker window
    // from a normal window: the profile opens in its own window (or comes forward when it is open already)
    OpenProfileWindow(n, force_new);
    return ok();
  }

  // ----- tab tools -----
  if (cmd == "tabPin" || cmd == "tabMute" || cmd == "tabDuplicate" || cmd == "closeOthers" || cmd == "closeRight" || cmd == "tabSleep" || cmd == "tabDark" || cmd == "reopenClosed") {
    Tab* x = ById(m->GetInt("id"));
    if (cmd == "reopenClosed") { Command(kReopen); return ok(); }
    if (!x) return fail(404, "no such tab");
    if (cmd == "tabPin") { x->pinned = !x->pinned; std::stable_partition(tabs_.begin(), tabs_.end(), [](const Tab& a) { return a.pinned; }); PushState(); }
    else if (cmd == "tabMute") { x->muted = !x->muted; if (auto xb = BrowserOf(x)) xb->GetHost()->SetAudioMuted(x->muted); PushState(); }
    else if (cmd == "tabDuplicate") { if (!x->url.empty() && x->internal.empty()) OpenTab(x->url, true, x->priv); }
    else if (cmd == "tabDark") { x->dark = !x->dark; if (auto xb = BrowserOf(x)) xb->GetMainFrame()->ExecuteJavaScript(x->dark ? "document.documentElement.style.filter='invert(1) hue-rotate(180deg)'" : "document.documentElement.style.filter=''", "", 0); }
    else if (cmd == "tabSleep") { if (x->id != active_ && x->view && IsWebUrl(x->url)) { DetachAndClose(x->view); x->view = nullptr; x->sleeping = true; PushState(); } }
    else {
      std::vector<int> kill;
      bool after = false;
      for (auto& y : tabs_) { if (y.id == x->id) { after = true; continue; } if (y.pinned) continue; if (cmd == "closeOthers" || (cmd == "closeRight" && after)) kill.push_back(y.id); }
      for (int id : kill) CloseTab(id);
    }
    return ok();
  }
  if (cmd == "newPrivate") { Command(kPrivate); return ok(); }

  // ----- page tools -----
  if (cmd == "screenshotData") {
    if (!t || !b || !IsWebUrl(t->url)) return ok("{\"error\":\"Open a web page first.\"}");
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    p->SetString("format", "jpeg");
    p->SetInt("quality", 58);
    DevCall(t, "Page.captureScreenshot", p, [cb](bool good, const std::string& json) {
      CefRefPtr<CefValue> r = CefParseJSON(json, JSON_PARSER_RFC);
      if (!good || !r || r->GetType() != VTYPE_DICTIONARY || !r->GetDictionary()->HasKey("data")) { cb->Success("{\"error\":\"Could not capture viewport.\"}"); return; }
      const std::string data = r->GetDictionary()->GetString("data");
      cb->Success("{\"dataUrl\":" + JsonEscape("data:image/jpeg;base64," + data) + "}");
    });
    return true;
  }
  if (cmd == "screenshot" || cmd == "savePage") {
    if (!t || !b || !IsWebUrl(t->url)) return ok("{\"error\":\"Open a web page first.\"}");
    const bool shot = cmd == "screenshot";
    // screenshot_tool_v2 off: the plain PNG of the visible part. On: format choice and optionally the whole page.
    const bool full_req = m && m->GetType("full") == VTYPE_BOOL && m->GetBool("full");   // "Full page screenshot" of the menu
    const bool v2 = shot && (SettingBool("screenshot_tool_v2") || full_req);
    std::string fmt = v2 ? SettingStr("screenshot_format") : "png";
    for (char& c : fmt) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (fmt == "jpg") fmt = "jpeg";
    if (fmt != "jpeg" && fmt != "webp") fmt = "png";
    const bool whole = v2 && (SettingBool("screenshot_include_scrolled") || full_req);
    auto capture = [this, t, cb, shot, fmt](CefRefPtr<CefDictionaryValue> clip) {
      CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
      p->SetString("format", shot ? fmt : "mhtml");
      if (shot && fmt != "png") p->SetInt("quality", 90);
      if (clip) { p->SetDictionary("clip", clip); p->SetBool("captureBeyondViewport", true); }
      DevCall(t, shot ? "Page.captureScreenshot" : "Page.captureSnapshot", p, [this, cb, shot, fmt](bool good, const std::string& json) {
        CefRefPtr<CefValue> r = CefParseJSON(json, JSON_PARSER_RFC);
        if (!good || !r || r->GetType() != VTYPE_DICTIONARY || !r->GetDictionary()->HasKey("data")) { cb->Success("{\"error\":\"Could not capture this page.\"}"); return; }
        std::string bytes;
        const std::string data = r->GetDictionary()->GetString("data");
        if (shot) { auto bin = CefBase64Decode(data); if (!bin) { cb->Success("{\"error\":\"decode failed\"}"); return; } bytes.resize(bin->GetSize()); bin->GetData(bytes.data(), bytes.size(), 0); }
        else bytes = data;
        std::error_code ec;
        const std::string dir = DownloadsDir() + "/SPS Browser";
        fs::create_directories(dir, ec);
        const std::string path = dir + "/" + (shot ? "screenshot-" : "page-") + std::to_string(NowMs() / 1000) + (shot ? "." + (fmt == "jpeg" ? std::string("jpg") : fmt) : ".mhtml");
        std::ofstream(path, std::ios::binary) << bytes;
        cb->Success("{\"path\":" + JsonEscape(path) + "}");
      });
    };
    if (!whole) { capture(nullptr); return true; }
    DevCall(t, "Page.getLayoutMetrics", CefDictionaryValue::Create(), [capture](bool good, const std::string& json) {
      CefRefPtr<CefValue> r = CefParseJSON(json, JSON_PARSER_RFC);
      CefRefPtr<CefDictionaryValue> clip;
      if (good && r && r->GetType() == VTYPE_DICTIONARY) {
        const char* key = r->GetDictionary()->HasKey("cssContentSize") ? "cssContentSize" : "contentSize";
        if (r->GetDictionary()->HasKey(key) && r->GetDictionary()->GetType(key) == VTYPE_DICTIONARY) {
          CefRefPtr<CefDictionaryValue> cs = r->GetDictionary()->GetDictionary(key);
          const double w = cs->GetDouble("width"), h = std::min(cs->GetDouble("height"), 16000.0);   // 16000 px cap keeps the image from exhausting memory
          if (w > 0 && h > 0) { clip = CefDictionaryValue::Create(); clip->SetDouble("x", 0); clip->SetDouble("y", 0); clip->SetDouble("width", w); clip->SetDouble("height", h); clip->SetDouble("scale", 1); }
        }
      }
      capture(clip);
    });
    return true;
  }
  if (cmd == "exportPdf") {
    if (!t || !b || !IsWebUrl(t->url)) return ok("{\"error\":\"Open a web page first.\"}");
    std::error_code ec;
    const std::string dir = DownloadsDir() + "/SPS Browser";
    fs::create_directories(dir, ec);
    const std::string path = dir + "/page-" + std::to_string(NowMs() / 1000) + ".pdf";
    class Done : public CefPdfPrintCallback {
     public:
      Done(CefRefPtr<CefMessageRouterBrowserSide::Callback> c) : c_(c) {}
      void OnPdfPrintFinished(const CefString& p, bool good) override { c_->Success(good ? "{\"path\":" + JsonEscape(p) + "}" : "{\"error\":\"PDF export failed\"}"); }
     private:
      CefRefPtr<CefMessageRouterBrowserSide::Callback> c_;
      IMPLEMENT_REFCOUNTING(Done);
    };
    CefPdfPrintSettings ps;
    b->GetHost()->PrintToPDF(path, ps, new Done(cb));
    return true;
  }
  if (cmd == "viewSource") { if (t && IsWebUrl(t->url)) OpenTab("view-source:" + t->url); return ok(); }
  if (cmd == "translate") {
    if (t && IsWebUrl(t->url)) OpenTab("https://translate.google.com/translate?sl=auto&tl=" + (Str(m, "to").empty() ? std::string("en") : PctEncode(Str(m, "to"))) + "&u=" + PctEncode(t->url));
    return ok();
  }
  if (cmd == "adblockSite") {  // toggle blocker for the current site
    if (!t) return ok();
    const std::string h = HostFrom(t->url);
    CefRefPtr<CefValue> v = store_.Get("adblock_off_sites");
    CefRefPtr<CefListValue> l = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
    CefRefPtr<CefListValue> out = CefListValue::Create();
    bool had = false;
    for (size_t i = 0; i < l->GetSize(); ++i) { if (l->GetString(i) == h) had = true; else out->SetString(out->GetSize(), l->GetString(i)); }
    if (!had && !h.empty()) out->SetString(out->GetSize(), h);
    CefRefPtr<CefValue> nv = CefValue::Create();
    nv->SetList(out);
    store_.Set("adblock_off_sites", nv);
    if (b) b->Reload();
    return ok("{\"enabledForSite\":" + std::string(had ? "true" : "false") + "}");
  }
  if (cmd == "stats") {
    return ok("{\"blockedSession\":" + std::to_string(blocked_total_) + ",\"adDomains\":" + std::to_string(BlockerCount("ads")) + ",\"threatDomains\":" + std::to_string(BlockerCount("threat")) +
              ",\"ads\":" + std::to_string(blocked_by_kind_[0]) + ",\"trackers\":" + std::to_string(blocked_by_kind_[1]) + ",\"crypto\":" + std::to_string(blocked_by_kind_[2]) + ",\"social\":" + std::to_string(blocked_by_kind_[3]) + ",\"other\":" + std::to_string(blocked_by_kind_[4]) + ",\"blockedPage\":" + std::to_string(t ? t->blocked : 0) + ",\"siteBlockerOn\":" + (t && AdBlockEnabledFor(HostFrom(t->url)) ? "true" : "false") + "}");
  }
  if (cmd == "listsRefresh") { RefreshLists(true); return ok(); }
  return HandleMoreCommand(cmd, m, cb, t);
}

}  // namespace sps
