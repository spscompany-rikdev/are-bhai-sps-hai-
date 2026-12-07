#include "safety.h"

#include <cstdio>
#include <vector>

#include "sps_safety.h"

namespace sps {
namespace {
std::string Take(char* p) {
  std::string s = p ? p : "";
  sps_string_free(p);
  return s;
}
// Parses one JSON string literal starting at the opening quote; returns index after the closing quote.
size_t ParseString(const std::string& j, size_t i, std::string* out) {
  out->clear();
  for (++i; i < j.size() && j[i] != '"'; ++i) {
    if (j[i] != '\\') { out->push_back(j[i]); continue; }
    if (++i >= j.size()) break;
    switch (j[i]) {
      case 'n': out->push_back('\n'); break;
      case 't': out->push_back('\t'); break;
      case 'r': out->push_back('\r'); break;
      case 'u': {  // \u00XX only (control chars from our own escaper)
        if (i + 4 < j.size()) { out->push_back(static_cast<char>(std::stoi(j.substr(i + 1, 4), nullptr, 16))); i += 4; }
        break;
      }
      default: out->push_back(j[i]);
    }
  }
  return i + 1;
}
}  // namespace

std::string HtmlEscape(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o.push_back(c);
    }
  }
  return o;
}

std::string JsonString(const std::string& j, const std::string& key) {
  const std::string pat = "\"" + key + "\":\"";
  size_t p = j.find(pat);
  if (p == std::string::npos) return "";
  std::string v;
  ParseString(j, p + pat.size() - 1, &v);
  return v;
}
bool JsonBool(const std::string& j, const std::string& key) { return j.find("\"" + key + "\":true") != std::string::npos; }

PageCheck CheckPage(const std::string& url) {
  PageCheck r;
  const std::string j = Take(sps_page_check_json(url.c_str()));
  const std::string lv = JsonString(j, "level");
  r.level = lv == "ok" ? Level::kOk : lv == "medium" ? Level::kMedium : lv == "high" ? Level::kHigh : Level::kNone;
  r.financial = JsonBool(j, "financial");
  r.host = JsonString(j, "host");
  r.registrable = JsonString(j, "registrable");
  const size_t a = j.find("\"lines\":[");
  if (a != std::string::npos) {
    size_t i = a + 9;
    while (i < j.size() && j[i] != ']') {
      if (j[i] == '"') {
        std::string line;
        i = ParseString(j, i, &line);
        if (r.first_line.empty()) r.first_line = line;
        r.lines_html += "<li>" + HtmlEscape(line) + "</li>";
      } else {
        ++i;
      }
    }
  }
  return r;
}

DownloadCheck CheckDownload(const std::string& name) {
  DownloadCheck r;
  const std::string j = Take(sps_download_check_json(name.c_str()));
  const std::string v = JsonString(j, "verdict");
  r.verdict = v == "block" ? Verdict::kBlock : v == "warn" ? Verdict::kWarn : Verdict::kAllow;
  r.reason = JsonString(j, "reason");
  return r;
}

std::string SafetyVersion() { return Take(sps_safety_version()); }
std::string PageCheckJson(const std::string& url) { return Take(sps_page_check_json(url.c_str())); }
std::string AuditJson(const std::string& kv) { return Take(sps_audit_json(kv.c_str())); }
std::string UpdateCheckJson(const std::string& t, const std::string& v) { return Take(sps_update_check_json(t.c_str(), v.c_str())); }
std::string VLockLoad(const std::string& r, uint64_t now) { return Take(sps_vlock_load(r.c_str(), now)); }
std::string VLockStatus(uint64_t now) { return Take(sps_vlock_status(now)); }
std::string VLockVerify(const std::string& p, uint64_t now) { return Take(sps_vlock_verify(p.c_str(), now)); }
std::string VLockSet(const std::string& p, uint64_t now) { return Take(sps_vlock_set(p.c_str(), now)); }
std::string VLockRemove(const std::string& p, uint64_t now) { return Take(sps_vlock_remove(p.c_str(), now)); }
void VLockLock() { sps_vlock_lock(); }
std::string VLockCodeNew(uint64_t now) { return Take(sps_vlock_code_new(now)); }
void VLockCodeCancel() { sps_vlock_code_cancel(); }
std::string VLockCodeCheck(const std::string& c, uint64_t now) { return Take(sps_vlock_code_check(c.c_str(), now)); }
std::string VKeyNew() { return Take(sps_vkey_new()); }
std::string VKeyFileParse(const std::string& t) { return Take(sps_vkey_file_parse(t.c_str())); }
std::string VKeyFileMake(const std::string& k, const std::string& p) { return Take(sps_vkey_file_make(k.c_str(), p.c_str())); }
std::string VSeal(const std::string& k, const std::string& p) { return Take(sps_vseal(k.c_str(), p.c_str())); }
bool VOpen(const std::string& k, const std::string& t, std::string* plain) {
  char* r = sps_vopen(k.c_str(), t.c_str());
  if (!r) return false;
  *plain = Take(r);
  return true;
}
std::string PinMake(const std::string& pin) { return Take(sps_pin_make(pin.c_str())); }
bool PinCheck(const std::string& s, const std::string& pin) { return sps_pin_check(s.c_str(), pin.c_str()) == 1; }
std::string PinChange(const std::string& s, const std::string& c, const std::string& n) { return Take(sps_pin_change(s.c_str(), c.c_str(), n.c_str())); }
void VpnConfigure(const std::string& work_dir, const std::vector<std::string>& helper_dirs, bool enabled, bool kill_switch, bool block_until_connected) {
  std::string dirs;
  for (const std::string& d : helper_dirs) dirs += d + "\n";
  sps_vpn_configure(work_dir.c_str(), dirs.c_str(), enabled ? 1 : 0, kill_switch ? 1 : 0, block_until_connected ? 1 : 0);
}
int VpnGatewayPort() { return sps_vpn_gateway_port(); }
std::string VpnCheckServer(const VpnFields& f) {
  return Take(sps_vpn_check_server(f.kind.c_str(), f.name.c_str(), f.host.c_str(), f.port.c_str(), f.user.c_str(), f.password.c_str(), f.conf.c_str()));
}
std::string VpnConnect(const std::string& id, const VpnFields& f) {
  return Take(sps_vpn_connect(id.c_str(), f.kind.c_str(), f.name.c_str(), f.host.c_str(), f.port.c_str(), f.user.c_str(), f.password.c_str(), f.conf.c_str()));
}
void VpnDisconnect() { sps_vpn_disconnect(); }
std::string VpnStatus() { return Take(sps_vpn_status()); }
void VpnQueueClear() { sps_vpn_queue_clear(); }
std::string VpnQueueAdd(const std::string& id, const VpnFields& f, uint64_t last_ms) {
  return Take(sps_vpn_queue_add(id.c_str(), f.kind.c_str(), f.name.c_str(), f.host.c_str(), f.port.c_str(), f.user.c_str(), f.password.c_str(), f.conf.c_str(), last_ms));
}
std::string VpnAuto() { return Take(sps_vpn_auto()); }
std::string VpnTestAll() { return Take(sps_vpn_test_all()); }
std::string VpnFetch(const std::string& n) { return Take(sps_vpn_fetch(n.c_str())); }
void VpnShutdown() { sps_vpn_shutdown(); }
std::string SupportFormJson(const std::string& c) { return Take(sps_support_form_json(c.c_str())); }
std::string RecommendedSettings() { return Take(sps_recommended_settings()); }
int BlockerLoad(const std::string& k, const std::string& t) { return sps_blocker_load(k.c_str(), t.c_str()); }
void BlockerClear(const std::string& k) { sps_blocker_clear(k.c_str()); }
int BlockerLoadBuiltin() { return sps_blocker_load_builtin(); }
int BlockerCount(const std::string& k) { return sps_blocker_count(k.c_str()); }
bool ShouldBlock(const std::string& u, const std::string& top) { return sps_blocker_should_block(u.c_str(), top.c_str()) != 0; }
bool IsThreatUrl(const std::string& u) { return sps_blocker_is_threat(u.c_str()) != 0; }
ScanResult ScanContent(const std::string& name, const std::string& head, const std::string& tail, bool deep, bool archives) {
  const std::string j = Take(sps_scan_json(name.c_str(), reinterpret_cast<const unsigned char*>(head.data()), head.size(), reinterpret_cast<const unsigned char*>(tail.data()), tail.size(), deep ? 1 : 0, archives ? 1 : 0));
  ScanResult r;
  auto take = [&](const char* key, std::vector<std::string>* out) {   // "key":["a","b"]
    const std::string pat = std::string("\"") + key + "\":[";
    size_t p = j.find(pat);
    if (p == std::string::npos) return;
    p += pat.size();
    while (p < j.size() && j[p] == '"') {
      std::string v;
      const size_t end = ParseString(j, p, &v);
      out->push_back(v);
      if (end <= p) break;
      p = end;
      if (p < j.size() && j[p] == ',') ++p;
    }
  };
  take("threat", &r.threats);
  take("warn", &r.warnings);
  return r;
}

bool XssSuspect(const std::string& u) { return sps_xss_suspect(u.c_str()) != 0; }
bool SameSite(const std::string& a, const std::string& b) { return sps_same_site(a.c_str(), b.c_str()) != 0; }
std::string HstsParse(const std::string& v) { return Take(sps_hsts_parse(v.c_str())); }
std::string PwStrength(const std::string& pw) { return Take(sps_pw_strength(pw.c_str())); }
std::string PwLocalIssues(const std::string& e) { return Take(sps_pw_local_issues(e.c_str())); }
std::string PwRangePrefix(const std::string& pw) { return Take(sps_pw_range_prefix(pw.c_str())); }
long long PwRangeCount(const std::string& body, const std::string& pw) { return static_cast<long long>(sps_pw_range_count(body.c_str(), pw.c_str())); }
std::string PwLeakedIssue(const std::string& id, const std::string& site, const std::string& user, long long n) { return Take(sps_pw_leaked_issue(id.c_str(), site.c_str(), user.c_str(), n)); }
std::string PwGenerate(int mode, int length, unsigned flags, const std::string& sep) { return Take(sps_pw_generate(mode, length, flags, sep.c_str())); }
bool SafeIsAdult(const std::string& h) { return sps_safe_is_adult(h.c_str()) != 0; }
std::string SafeSearchRedirect(const std::string& u) { return Take(sps_safe_search_redirect(u.c_str())); }
bool SafeIsYoutube(const std::string& h) { return sps_safe_is_youtube(h.c_str()) != 0; }
bool VaultEncrypt(const std::string& m, const std::string& p, std::string* out) {
  char* r = sps_vault_encrypt(m.c_str(), p.c_str());
  if (!r) return false;
  *out = r; sps_string_free(r); return true;
}
bool VaultDecrypt(const std::string& m, const std::string& b, std::string* out) {
  char* r = sps_vault_decrypt(m.c_str(), b.c_str());
  if (!r) return false;
  *out = r; sps_string_free(r); return true;
}
int FilterLoad(const std::string& t) { return sps_filter_load(t.c_str()); }
void FilterClear() { sps_filter_clear(); }
int FilterLoadBuiltin() { return sps_filter_load_builtin(); }
int FilterCount() { return sps_filter_count(); }
bool FilterShouldBlock(const std::string& u, const std::string& src, unsigned mask, int third) { return sps_filter_should_block(u.c_str(), src.c_str(), mask, third) != 0; }
std::string CosmeticCss(const std::string& host) { return Take(sps_cosmetic_css(host.c_str())); }
void LockdownSet(bool a, bool w, bool f, const std::string& wl, const std::string& bl) { sps_lockdown_set(a, w, f, wl.c_str(), bl.c_str()); }
LockAction LockdownCheck(const std::string& u, bool main) { return static_cast<LockAction>(sps_lockdown_check(u.c_str(), main)); }
std::string LockdownJson(const std::string& u, bool main) { return Take(sps_lockdown_json(u.c_str(), main)); }
std::string WgCheckJson(const std::string& c) { return Take(sps_wg_check_json(c.c_str())); }
bool WgRender(const std::string& c, bool ks, const std::string& os, std::string* out) {
  char* r = sps_wg_render(c.c_str(), ks, os.c_str());
  if (!r) return false;
  *out = r; sps_string_free(r); return true;
}
std::string WgCommandJson(const std::string& a, const std::string& os, const std::string& p, const std::string& e) { return Take(sps_wg_command_json(a.c_str(), os.c_str(), p.c_str(), e.c_str())); }
std::string SandboxLevelJson(const std::string& l) { return Take(sps_sandbox_level_json(l.c_str())); }
bool SandboxAskAbout(const std::string& os, const std::string& bd, const std::string& dd, const std::string& home, const std::string& path, int write, bool fresh) {
  return sps_sandbox_classify(os.c_str(), bd.c_str(), dd.c_str(), home.c_str(), path.c_str(), write, fresh) != 0;
}
std::string SandboxScrubEnvJson(const std::string& p) { return Take(sps_sandbox_scrub_env_json(p.c_str())); }
std::string SandboxBwrapJson(const std::string& spec) { return Take(sps_sandbox_bwrap_json(spec.c_str())); }
std::string SandboxSeccompHex(int level, const std::string& arch) { return Take(sps_sandbox_seccomp_hex(level, arch.c_str())); }
std::string SandboxMacProfile(const std::string& h, const std::string& d, const std::string& dl) { return Take(sps_sandbox_macos_profile(h.c_str(), d.c_str(), dl.c_str())); }
std::string JsonEscape(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o.push_back(static_cast<char>(c));
    }
  }
  return o + "\"";
}
}  // namespace sps
