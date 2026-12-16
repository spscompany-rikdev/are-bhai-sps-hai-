// Browser-only SPS VPN, C++ side. The Rust core (rust/sps_safety/src/vpn/) validates every profile and owns the local gateway, the kill switch and the
// tunnels (SOCKS5 / HTTP CONNECT / wireproxy = WireGuard / Tor). This file only: keeps the server list on disk, answers the vpnb* bridge commands of the
// Settings page, and points every CEF request context at the gateway. Passwords and WireGuard keys are sealed on disk (data key bound to the OS user, like the vault) and never leave this process: pages see only the
// public fields (id, kind, name, host, port, user, hasPassword, endpoint, last_ms).
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

#include "include/cef_parser.h"
#include "platform.h"
#include "shell.h"

namespace sps {
namespace fs = std::filesystem;
namespace {

bool g_ready = false;  // VpnStartup() ran in this process: the Rust manager has its configuration
constexpr size_t kMaxServers = 40;

std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d && d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
int IntOf(CefRefPtr<CefDictionaryValue> d, const char* k) {
  if (!d || !d->HasKey(k)) return 0;
  if (d->GetType(k) == VTYPE_INT) return d->GetInt(k);
  if (d->GetType(k) == VTYPE_DOUBLE) return static_cast<int>(d->GetDouble(k));
  return 0;
}
// The form may send the port as a number or as text.
std::string PortText(CefRefPtr<CefDictionaryValue> d, const char* k) {
  if (!d || !d->HasKey(k)) return "";
  if (d->GetType(k) == VTYPE_STRING) return d->GetString(k).ToString();
  if (d->GetType(k) == VTYPE_INT) return std::to_string(d->GetInt(k));
  if (d->GetType(k) == VTYPE_DOUBLE) return std::to_string(static_cast<long long>(d->GetDouble(k)));
  return "";
}
std::string JsonOf(CefRefPtr<CefDictionaryValue> d) {
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(d);
  return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
}
CefRefPtr<CefDictionaryValue> ParseObj(const std::string& json) {
  if (json.empty()) return nullptr;
  CefRefPtr<CefValue> v = CefParseJSON(json, JSON_PARSER_RFC);
  return v && v->GetType() == VTYPE_DICTIONARY ? v->GetDictionary() : nullptr;
}
std::string ReadFile(const std::string& p, size_t max) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  return s.size() > max ? std::string() : s;
}
void Wipe(std::string& s) {
  volatile char* p = s.empty() ? nullptr : &s[0];
  for (size_t i = 0; i < s.size(); ++i) p[i] = 0;
  s.clear();
}
// Answers exactly once from any thread (CEF's router callback is thread-safe).
struct AsyncReply {
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb;
  void send(const std::string& j) const { if (cb) cb->Success(j); }
};
std::string Fail(const std::string& why) { return "{\"ok\":false,\"error\":" + JsonEscape(why) + "}"; }

std::string NewId() {
  std::random_device rd;
  static const char* hex = "0123456789abcdef";
  std::string id;
  for (int i = 0; i < 16; ++i) id.push_back(hex[rd() & 15]);
  return id;
}
bool ValidId(const std::string& id) {
  if (id.empty() || id.size() > 40) return false;
  return std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}
bool KnownKind(const std::string& k) { return k == "socks5" || k == "http" || k == "wireguard" || k == "tor"; }

// ---------------------------------------------------------------- the stored server list
struct Book {
  bool unreadable = false;   // the data key is missing/damaged: the list is NOT replaced by an empty one on save
  std::string path;
  CefRefPtr<CefListValue> servers = CefListValue::Create();   // dictionaries {id,kind,name,host,port,user,password,conf,endpoint,last_ms}
  std::string last;
};

// Passwords and WireGuard configs are stored sealed (AES-GCM through the Rust core) under a data key bound to the OS user, like the passwords vault,
// but WITHOUT a master password so that auto-connect works at start. Old plain entries are read and sealed on the next save.
Book LoadBook(const std::string& dir, const std::string& key) {
  Book b;
  b.path = dir + "/servers.json";
  const std::string raw = ReadFile(b.path, 4u << 20);
  CefRefPtr<CefDictionaryValue> root = ParseObj(raw);
  if (!root) { b.unreadable = !raw.empty(); return b; }
  if (root->HasKey("servers") && root->GetType("servers") == VTYPE_LIST) {
    CefRefPtr<CefListValue> in = root->GetList("servers");
    for (size_t i = 0; i < in->GetSize() && b.servers->GetSize() < kMaxServers; ++i) {
      if (in->GetType(i) != VTYPE_DICTIONARY) continue;
      CefRefPtr<CefDictionaryValue> s = in->GetDictionary(i)->Copy(false);
      if (!ValidId(Str(s, "id")) || !KnownKind(Str(s, "kind"))) continue;
      const std::string sealed = Str(s, "sealed");
      if (!sealed.empty()) {
        std::string plain;
        CefRefPtr<CefDictionaryValue> sec;
        if (!key.empty() && VOpen(key, sealed, &plain)) sec = ParseObj(plain);
        Wipe(plain);
        if (!sec) { b.unreadable = true; continue; }
        s->SetString("password", Str(sec, "password"));
        s->SetString("conf", Str(sec, "conf"));
        s->Remove("sealed");
      }
      b.servers->SetDictionary(b.servers->GetSize(), s);
    }
  }
  b.last = Str(root, "last");
  return b;
}

CefRefPtr<CefDictionaryValue> Find(const Book& b, const std::string& id) {
  for (size_t i = 0; i < b.servers->GetSize(); ++i) if (Str(b.servers->GetDictionary(i), "id") == id) return b.servers->GetDictionary(i);
  return nullptr;
}

// Atomic: the owner-only file is created first, filled, then renamed over the old list. A crash never leaves half a file.
bool SaveBook(const Book& b, const std::string& key) {
  if (b.unreadable || key.empty()) return false;   // never overwrite entries we could not read
  CefRefPtr<CefDictionaryValue> root = CefDictionaryValue::Create();
  CefRefPtr<CefListValue> out = CefListValue::Create();
  for (size_t i = 0; i < b.servers->GetSize(); ++i) {
    CefRefPtr<CefDictionaryValue> e = b.servers->GetDictionary(i)->Copy(false);
    CefRefPtr<CefDictionaryValue> sec = CefDictionaryValue::Create();
    sec->SetString("password", Str(e, "password"));
    sec->SetString("conf", Str(e, "conf"));
    std::string json = JsonOf(sec);
    const std::string token = VSeal(key, json);
    Wipe(json);
    if (token.empty()) return false;
    e->Remove("password"); e->Remove("conf");
    e->SetString("sealed", token);
    out->SetDictionary(out->GetSize(), e);
  }
  root->SetList("servers", out);
  root->SetString("last", b.last);
  const std::string tmp = b.path + ".tmp";
  std::error_code ec;
  fs::create_directories(fs::path(b.path).parent_path(), ec);
  { std::ofstream create(tmp, std::ios::binary | std::ios::trunc); if (!create) return false; }
  platform::RestrictToOwner(tmp);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << JsonOf(root);
    f.flush();
    if (!f) { fs::remove(tmp, ec); return false; }
  }
  fs::rename(tmp, b.path, ec);
  if (ec) { fs::remove(tmp, ec); return false; }
  platform::RestrictToOwner(b.path);
  return true;
}

VpnFields FieldsOf(CefRefPtr<CefDictionaryValue> s) {
  VpnFields f;
  f.kind = Str(s, "kind");
  f.name = Str(s, "name");
  f.host = Str(s, "host");
  f.port = s->HasKey("port") ? std::to_string(IntOf(s, "port")) : "";
  if (f.port == "0") f.port.clear();
  f.user = Str(s, "user");
  f.password = Str(s, "password");
  f.conf = Str(s, "conf");
  return f;
}
void WipeFields(VpnFields& f) { Wipe(f.password); Wipe(f.conf); Wipe(f.user); }

// Only these fields reach a page.
CefRefPtr<CefDictionaryValue> PublicServer(CefRefPtr<CefDictionaryValue> s) {
  CefRefPtr<CefDictionaryValue> o = CefDictionaryValue::Create();
  o->SetString("id", Str(s, "id"));
  o->SetString("kind", Str(s, "kind"));
  o->SetString("name", Str(s, "name"));
  o->SetString("host", Str(s, "host"));
  o->SetInt("port", IntOf(s, "port"));
  o->SetString("user", Str(s, "user"));
  o->SetBool("hasPassword", !Str(s, "password").empty());
  o->SetString("endpoint", Str(s, "endpoint"));
  o->SetInt("last_ms", IntOf(s, "last_ms"));
  return o;
}
CefRefPtr<CefListValue> PublicList(const Book& b) {
  CefRefPtr<CefListValue> l = CefListValue::Create();
  for (size_t i = 0; i < b.servers->GetSize(); ++i) l->SetDictionary(l->GetSize(), PublicServer(b.servers->GetDictionary(i)));
  return l;
}

// Reads one text field of a request with a size limit (the Rust side validates the content again).
bool Take(CefRefPtr<CefDictionaryValue> m, const char* key, size_t max, std::string* out, std::string* err) {
  *out = Str(m, key);
  if (out->size() > max) { *err = std::string("the field '") + key + "' is too long"; return false; }
  return true;
}
}  // namespace

// ---------------------------------------------------------------- startup, exit and settings
bool Shell::VpnStoreKey(std::string* key) {
  const std::string dir = data_dir_ + "/vpn";
  std::error_code ec;
  fs::create_directories(dir, ec);
  // a missing key file must never be replaced while sealed data exists (that would orphan the data)
  const bool sealed_exists = ReadFile(dir + "/servers.json", 4u << 20).find("\"sealed\"") != std::string::npos;
  return KeyFileLoad(dir + "/store.key", key, !sealed_exists);
}

int Shell::VpnBrowserPort() {
  if (!g_ready || SettingStr("vpn_mode") != "browser") return 0;
  return VpnGatewayPort();   // starts the local gateway when needed; 0 = it could not start
}

// Pushes the vpn_* settings into the Rust manager. `startup`: with kill switch + auto-connect + servers the gateway starts CLOSED
// (no direct traffic) until the first connection works; later changes never close it (an explicit Disconnect means direct).
void Shell::VpnSync(bool startup) {
  const bool enabled = SettingStr("vpn_mode") == "browser";
  bool block = false;
  std::string key;
  if (startup && enabled) VpnStoreKey(&key);
  if (startup && enabled && SettingBool("vpn_auto_connect")) block = LoadBook(data_dir_ + "/vpn", key).servers->GetSize() > 0;
  VpnConfigure(data_dir_ + "/vpn", {exe_dir_ + "/vpn"}, enabled, SettingBool("vpn_kill_switch"), block);
  g_ready = true;
}

void Shell::VpnStartup() {
  std::error_code ec;
  fs::create_directories(data_dir_ + "/vpn", ec);
  VpnSync(true);
  if (SettingStr("vpn_mode") == "browser") VpnGatewayPort();
}

// Everything that has to follow a change of a vpn_* setting (called from OnSettingChangedLocal, before ApplyPreferences).
void Shell::VpnSettingChanged(const std::string& key) {
  if (!key.empty() && key.rfind("vpn_", 0) != 0) return;
  VpnSync(false);
  if (SettingStr("vpn_mode") != "browser") {
    ping_pending_ = false;
    lag_strikes_ = 0;
    std::thread([] { VpnDisconnect(); }).detach();   // stop tunnel/helpers off the UI thread after proxy prefs update
  }
}

// Tries every stored server, fastest known first (Rust). Returns false and says why when nothing can be tried.
bool Shell::VpnBrowserAuto(std::string* error) {
  std::string key;
  VpnStoreKey(&key);
  Book b = LoadBook(data_dir_ + "/vpn", key);
  if (b.unreadable) { *error = "The saved servers cannot be read (the data key is missing or belongs to another computer user)."; return false; }
  if (b.servers->GetSize() == 0) { *error = "Add a server first."; return false; }
  VpnQueueClear();
  size_t queued = 0;
  for (size_t i = 0; i < b.servers->GetSize(); ++i) {
    CefRefPtr<CefDictionaryValue> s = b.servers->GetDictionary(i);
    VpnFields f = FieldsOf(s);
    const std::string r = VpnQueueAdd(Str(s, "id"), f, static_cast<uint64_t>(std::max(0, IntOf(s, "last_ms"))));
    WipeFields(f);
    if (r.find("\"ok\":true") != std::string::npos) ++queued;
  }
  if (!queued) { *error = "None of the stored servers is valid any more. Remove them and add them again."; return false; }
  const std::string r = VpnAuto();
  if (r.find("\"ok\":true") == std::string::npos) { CefRefPtr<CefDictionaryValue> d = ParseObj(r); *error = d ? Str(d, "error") : "The VPN core did not answer."; return false; }
  return true;
}

void Shell::VpnAutoConnect() {
  if (!SettingBool("vpn_auto_connect")) return;
  const std::string mode = SettingStr("vpn_mode");
  if (mode == "browser") {
    std::string err;
    if (!VpnBrowserAuto(&err)) Notice("SPS VPN: " + err, "", true);
  } else if (mode == "wireguard" && !SettingStr("vpn_conf").empty()) {
    HandleToolsCommand("vpnConnect", CefDictionaryValue::Create(), nullptr, nullptr);
  }
}

// ---------------------------------------------------------------- bridge commands (trusted pages only)
bool Shell::HandleVpnbCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  if (cmd.rfind("vpnb", 0) != 0) return false;
  auto reply = [&](const std::string& j) { if (cb) cb->Success(j); return true; };
  const std::string dir = data_dir_ + "/vpn";
  std::string key;
  VpnStoreKey(&key);   // sealed-storage key (OS-bound); servers.json is unreadable without it
  const char* kUnreadable = "The saved VPN servers cannot be read: their data key is missing or belongs to another computer user. Delete vpn/servers.json and vpn/store.key in the SPS data folder to start over.";

  // "VPN support" must be on (vpn_mode = browser). The page asks the user first and then repeats the call with enable:true.
  auto need_enabled = [&](std::string* answer) {
    if (SettingStr("vpn_mode") == "browser" && VpnBrowserPort() > 0) return true;
    if (!m->HasKey("enable") || !m->GetBool("enable")) {
      *answer = "{\"ok\":false,\"needsEnable\":true,\"error\":\"SPS VPN must be switched on first (Settings > VPN > VPN support).\"}";
      return false;
    }
    store_.Dict("settings")->SetString("vpn_mode", "browser");
    store_.Save();
    OnSettingChanged("vpn_mode");
    if (VpnBrowserPort() <= 0) { *answer = Fail("The local VPN gateway could not start (is the port range blocked by a firewall?)."); return false; }
    return true;
  };

  if (cmd == "vpnbServers") {
    Book b = LoadBook(dir, key);
    CefRefPtr<CefDictionaryValue> o = CefDictionaryValue::Create();
    o->SetBool("ok", true);
    o->SetBool("unreadable", b.unreadable);
    o->SetList("servers", PublicList(b));
    o->SetString("last", b.last);
    o->SetString("mode", SettingStr("vpn_mode"));
    o->SetBool("enabled", SettingStr("vpn_mode") == "browser");
    o->SetBool("killSwitch", SettingBool("vpn_kill_switch"));
    o->SetBool("autoConnect", SettingBool("vpn_auto_connect"));
    o->SetBool("dnsLeak", SettingBool("vpn_dns_leak_protection"));
    o->SetString("os", sandbox::OsName());
    return reply(JsonOf(o));
  }

  if (cmd == "vpnbAdd") {
    Book b = LoadBook(dir, key);
    if (b.unreadable) return reply(Fail(kUnreadable));
    if (b.servers->GetSize() >= kMaxServers) return reply(Fail("The list is full (" + std::to_string(kMaxServers) + " servers). Remove one first."));
    VpnFields f;
    std::string err;
    if (!Take(m, "kind", 20, &f.kind, &err) || !Take(m, "name", 200, &f.name, &err) || !Take(m, "host", 300, &f.host, &err) || !Take(m, "user", 400, &f.user, &err) ||
        !Take(m, "password", 400, &f.password, &err) || !Take(m, "conf", 60000, &f.conf, &err)) { WipeFields(f); return reply(Fail(err)); }
    f.port = PortText(m, "port");
    if (f.port.size() > 10) { WipeFields(f); return reply(Fail("the port must be a number from 1 to 65535")); }
    const std::string checked = VpnCheckServer(f);   // Rust validates and cleans (wg-quick scripts are dropped here)
    WipeFields(f);
    CefRefPtr<CefDictionaryValue> c = ParseObj(checked);
    if (!c) return reply(Fail("The VPN core did not answer."));
    if (!c->GetBool("ok")) return reply(Fail(Str(c, "error").empty() ? "That server could not be used." : Str(c, "error")));
    const std::string kind = Str(c, "kind");
    for (size_t i = 0; i < b.servers->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> e = b.servers->GetDictionary(i);
      if (kind == "tor" && Str(e, "kind") == "tor") return reply(Fail("Tor is already in the list."));
      if (Str(e, "kind") != kind) continue;
      const bool same = kind == "wireguard" ? Str(e, "conf") == Str(c, "conf")
                                            : (Str(e, "host") == Str(c, "host") && IntOf(e, "port") == IntOf(c, "port") && Str(e, "user") == Str(c, "user"));
      if (same) return reply(Fail("That server is already in the list."));
    }
    CefRefPtr<CefDictionaryValue> s = CefDictionaryValue::Create();
    const std::string id = NewId();
    s->SetString("id", id);
    for (const char* k : {"kind", "name", "host", "user", "password", "conf", "endpoint"}) s->SetString(k, Str(c, k));
    s->SetInt("port", IntOf(c, "port"));
    s->SetInt("last_ms", 0);
    b.servers->SetDictionary(b.servers->GetSize(), s);
    if (!SaveBook(b, key)) return reply(Fail("The server list could not be saved (is the data folder writable?)."));
    CefRefPtr<CefDictionaryValue> o = CefDictionaryValue::Create();
    o->SetBool("ok", true);
    o->SetString("id", id);
    o->SetList("servers", PublicList(b));
    return reply(JsonOf(o));
  }

  if (cmd == "vpnbRemove") {
    Book b = LoadBook(dir, key);
    if (b.unreadable) return reply(Fail(kUnreadable));
    const std::string id = Str(m, "id");
    CefRefPtr<CefListValue> nl = CefListValue::Create();
    bool found = false;
    for (size_t i = 0; i < b.servers->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> e = b.servers->GetDictionary(i);
      if (Str(e, "id") == id) { found = true; continue; }
      nl->SetDictionary(nl->GetSize(), e->Copy(false));
    }
    if (!found) return reply(Fail("That server is not in the list."));
    // disconnect when this server is the live one
    CefRefPtr<CefDictionaryValue> st = ParseObj(VpnStatus());
    if (st && Str(st, "server") == id && Str(st, "state") != "off") VpnDisconnect();
    b.servers = nl;
    if (b.last == id) b.last.clear();
    if (!SaveBook(b, key)) return reply(Fail("The server list could not be saved."));
    CefRefPtr<CefDictionaryValue> o = CefDictionaryValue::Create();
    o->SetBool("ok", true);
    o->SetList("servers", PublicList(b));
    return reply(JsonOf(o));
  }

  if (cmd == "vpnbConnect") {
    Book b = LoadBook(dir, key);
    CefRefPtr<CefDictionaryValue> s = Find(b, Str(m, "id"));
    if (!s) return reply(Fail("Add or choose a server first (or press Auto)."));
    std::string answer;
    if (!need_enabled(&answer)) return reply(answer);
    VpnFields f = FieldsOf(s);
    const std::string r = VpnConnect(Str(s, "id"), f);   // returns at once; the connection runs in the background
    WipeFields(f);
    if (r.find("\"ok\":true") == std::string::npos) { CefRefPtr<CefDictionaryValue> d = ParseObj(r); return reply(Fail(d && !Str(d, "error").empty() ? Str(d, "error") : "That server could not be used.")); }
    b.last = Str(s, "id");
    SaveBook(b, key);
    PushState();
    return reply("{\"ok\":true}");
  }

  if (cmd == "vpnbAuto") {
    Book b = LoadBook(dir, key);
    if (b.servers->GetSize() == 0) {   // like the Python window: with an empty list Auto adds Tor (free, no account)
      VpnFields f;
      f.kind = "tor";
      CefRefPtr<CefDictionaryValue> c = ParseObj(VpnCheckServer(f));
      if (!c || !c->GetBool("ok")) return reply(Fail("Tor could not be added."));
      CefRefPtr<CefDictionaryValue> s = CefDictionaryValue::Create();
      s->SetString("id", NewId());
      for (const char* k : {"kind", "name", "host", "user", "password", "conf", "endpoint"}) s->SetString(k, Str(c, k));
      s->SetInt("port", 0);
      s->SetInt("last_ms", 0);
      b.servers->SetDictionary(0, s);
      SaveBook(b, key);
    }
    std::string answer;
    if (!need_enabled(&answer)) return reply(answer);
    std::string err;
    if (!VpnBrowserAuto(&err)) return reply(Fail(err));
    return reply("{\"ok\":true}");
  }

  if (cmd == "vpnbDisconnect") { ping_pending_ = false; lag_strikes_ = 0; std::thread([] { VpnDisconnect(); }).detach(); PushState(); return reply("{\"ok\":true}"); }

  if (cmd == "vpnbStatus") {
    CefRefPtr<CefDictionaryValue> st = ParseObj(VpnStatus());
    if (!st) return reply(Fail("The VPN core did not answer."));
    Book b = LoadBook(dir, key);
    // Finished delay tests go into the stored list (shown as "NN ms" next to each server).
    if (!st->GetBool("testing") && st->HasKey("results") && st->GetType("results") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> res = st->GetDictionary("results");
      CefDictionaryValue::KeyList keys;
      res->GetKeys(keys);
      bool changed = false;
      for (const CefString& k : keys) {
        CefRefPtr<CefDictionaryValue> s = Find(b, k.ToString());
        if (!s) continue;
        const int ms = res->GetType(k) == VTYPE_INT ? res->GetInt(k) : (res->GetType(k) == VTYPE_DOUBLE ? static_cast<int>(res->GetDouble(k)) : 0);   // null = failed
        if (IntOf(s, "last_ms") != ms) { s->SetInt("last_ms", ms); changed = true; }
      }
      if (changed) SaveBook(b, key);
    }
    st->SetList("servers", PublicList(b));
    st->SetString("last", b.last);
    st->SetBool("ok", true);
    st->SetBool("unreadable", b.unreadable);
    st->SetString("mode", SettingStr("vpn_mode"));
    st->SetBool("enabled", SettingStr("vpn_mode") == "browser");
    return reply(JsonOf(st));
  }

  if (cmd == "vpnbTest") {
    Book b = LoadBook(dir, key);
    if (b.servers->GetSize() == 0) return reply(Fail("Add a server first."));
    VpnQueueClear();
    for (size_t i = 0; i < b.servers->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> s = b.servers->GetDictionary(i);
      VpnFields f = FieldsOf(s);
      VpnQueueAdd(Str(s, "id"), f, 0);
      WipeFields(f);
    }
    const std::string r = VpnTestAll();
    if (r.find("\"ok\":true") == std::string::npos) { CefRefPtr<CefDictionaryValue> d = ParseObj(r); return reply(Fail(d && !Str(d, "error").empty() ? Str(d, "error") : "The test could not start.")); }
    return reply("{\"ok\":true}");
  }

  if (cmd == "vpnbFetch") {
    const std::string name = Str(m, "name");
    if (name != "wireproxy" && name != "tor") return reply(Fail("unknown helper"));
    const std::string r = VpnFetch(name);
    if (r.find("\"ok\":true") == std::string::npos) { CefRefPtr<CefDictionaryValue> d = ParseObj(r); return reply(Fail(d && !Str(d, "error").empty() ? Str(d, "error") : "The download could not start.")); }
    return reply("{\"ok\":true}");
  }

  if (cmd == "vpnbOpenFolder") {
    std::error_code ec;
    fs::create_directories(dir, ec);
    platform::OpenPath(dir);
    return reply("{\"ok\":true}");
  }

  // Whole computer: hand a stored WireGuard server to the existing WireGuard-app path (vpn_conf + vpnConnect).
  if (cmd == "vpnbSystem") {
    const std::string action = Str(m, "action");
    if (action == "off") {
      return HandleToolsCommand("vpnDisconnect", CefDictionaryValue::Create(), cb, nullptr);
    }
    if (action != "on") return reply(Fail("unknown action"));
    Book b = LoadBook(dir, key);
    CefRefPtr<CefDictionaryValue> srv = Find(b, Str(m, "id"));
    if (!srv || Str(srv, "kind") != "wireguard") return reply(Fail("Choose a WireGuard server in the list first (add a .conf file)."));
    std::string conf = Str(srv, "conf");
    if (WgCheckJson(conf).find("\"ok\":true") == std::string::npos) { Wipe(conf); return reply(Fail("The stored WireGuard config is not valid any more.")); }
    // The browser gateway (vpn_mode) is left alone: whole-computer and browser VPN can run together, like in the Python browser.
    store_.Dict("settings")->SetString("vpn_conf", conf);
    Wipe(conf);
    store_.Save();
    return HandleToolsCommand("vpnConnect", CefDictionaryValue::Create(), cb, nullptr);   // answers later, from its own thread
  }

  // Windows: install the WireGuard program that was bundled at build time (signature checked first). Elsewhere: say how.
  if (cmd == "vpnbInstallWg") {
    if (sandbox::OsName() != "windows") return reply("{\"ok\":true,\"message\":\"Linux: sudo apt install wireguard-tools   |   macOS: brew install wireguard-tools\"}");
    std::string msi;
    std::error_code ec;
    for (const std::string& d : {exe_dir_ + "/vpn", dir + "/bin"}) {
      if (!fs::is_directory(d, ec)) continue;
      std::vector<std::string> names;
      for (auto& e : fs::directory_iterator(d, ec)) {
        std::string n = e.path().filename().string();
        std::string low = n;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (low.rfind("wireguard", 0) == 0 && low.size() > 4 && low.compare(low.size() - 4, 4, ".msi") == 0) names.push_back(n);
      }
      std::sort(names.begin(), names.end());
      if (!names.empty()) { msi = d + "/" + names.back(); break; }
    }
    if (msi.empty()) return reply("{\"ok\":false,\"error\":\"The WireGuard installer is not bundled in this build. Download it from https://www.wireguard.com/install/\"}");
    std::string quoted;
    for (char c : msi) { quoted.push_back(c); if (c == '\'') quoted.push_back('\''); }
    const std::string ps = "$s=Get-AuthenticodeSignature -LiteralPath '" + quoted + "'; if($s.Status -eq 'Valid' -and $s.SignerCertificate.Subject -like '*WireGuard LLC*'){exit 0}else{exit 1}";
    const AsyncReply r{cb};
    std::thread([r, ps, msi] {
      std::string out;
      const int sig = platform::RunProcess({"powershell", "-NoProfile", "-Command", ps}, false, &out, 60000);
      if (sig != 0) { r.send(Fail("The bundled WireGuard installer failed the signature check (WireGuard LLC). It was NOT installed.")); return; }
      std::string o2;
      const int code = platform::RunProcess({"msiexec.exe", "/i", msi, "/qb"}, true, &o2, 300000);
      if (code == 0) r.send("{\"ok\":true,\"message\":\"WireGuard is being installed - approve the Windows prompt, wait a few seconds, then press 'Protect WHOLE computer'.\"}");
      else r.send(Fail("The installer did not finish (code " + std::to_string(code) + "). Administrator approval may have been refused."));
    }).detach();
    return true;
  }

  return reply(Fail("unknown VPN command"));
}

}  // namespace sps
