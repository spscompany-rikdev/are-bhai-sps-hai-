// Security settings that act on requests, navigations, certificates and page reports (not on preferences):
// xss_auditing, block_top_level_redirect, https_only / https_upgrade_strict, hsts_preload_check, certificate_errors, certificate_transparency,
// custom_error_pages / error_pages, local_remote_access, block_etag_tracking, block_mixed_audio_video, sandbox_untrusted_sites, content_security_audit
// and the security log that the "Security log" page shows.  Detection logic lives in Rust (policy.rs); this file only applies the answers.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "shell.h"

namespace sps {
namespace {
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
bool StartsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
bool IsWebUrl(const std::string& u) { return StartsWith(u, "http://") || StartsWith(u, "https://"); }
std::string HostOfU(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  const size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return Lower(h);
}
// Addresses that never get the https upgrade: this computer, home networks, plain IP literals and single-label names (routers, intranet).
bool LocalHost(const std::string& h) {
  if (h.empty() || h == "localhost" || h.rfind("127.", 0) == 0 || h == "[::1]" || h == "0.0.0.0") return true;
  if (h.rfind("10.", 0) == 0 || h.rfind("192.168.", 0) == 0) return true;
  if (h.rfind("172.", 0) == 0) { const int b = std::atoi(h.c_str() + 4); if (b >= 16 && b <= 31) return true; }
  if (h.rfind("169.254.", 0) == 0) return true;
  if (h.size() > 6 && (h.compare(h.size() - 6, 6, ".local") == 0 || h.compare(h.size() - 6, 6, ".home") == 0 || h.compare(h.size() - 4, 4, ".lan") == 0)) return true;
  if (h.find('.') == std::string::npos) return true;
  return false;
}
long long NowSec() { return static_cast<long long>(std::time(nullptr)); }
long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
void DropHeader(CefRefPtr<CefRequest> req, const char* name) {
  CefRequest::HeaderMap h;
  req->GetHeaderMap(h);
  bool changed = false;
  for (auto it = h.begin(); it != h.end();) {
    if (Lower(it->first.ToString()) == Lower(name)) { it = h.erase(it); changed = true; } else ++it;
  }
  if (changed) req->SetHeaderMap(h);
}
void DropRespHeader(CefRefPtr<CefResponse> resp, const char* name) {
  CefResponse::HeaderMap h;
  resp->GetHeaderMap(h);
  bool changed = false;
  for (auto it = h.begin(); it != h.end();) {
    if (Lower(it->first.ToString()) == Lower(name)) { it = h.erase(it); changed = true; } else ++it;
  }
  if (changed) resp->SetHeaderMap(h);
}
bool IsTrackingParamName(const std::string& k) {
  const std::string l = Lower(k);
  if (StartsWith(l, "utm_")) return true;
  static const char* const kNames[] = {
      "fbclid", "gclid", "dclid", "gbraid", "wbraid", "msclkid", "yclid",
      "mc_eid", "mc_cid", "igshid", "_hsenc", "_hsmi", "mkt_tok",
      "vero_id", "twclid", "ttclid", "li_fat_id", "irclickid", "oly_anon_id", "oly_enc_id"
  };
  for (const char* p : kNames) if (l == p) return true;
  return false;
}
std::string StripTrackingParams(const std::string& url) {
  const size_t q = url.find('?');
  if (q == std::string::npos) return url;
  const size_t hash = url.find('#', q);
  const std::string query = hash == std::string::npos ? url.substr(q + 1) : url.substr(q + 1, hash - q - 1);
  const std::string frag = hash == std::string::npos ? "" : url.substr(hash);
  std::string keep;
  bool removed = false;
  size_t pos = 0;
  while (pos <= query.size()) {
    const size_t amp = query.find('&', pos);
    const std::string part = amp == std::string::npos ? query.substr(pos) : query.substr(pos, amp - pos);
    if (!part.empty()) {
      const size_t eq = part.find('=');
      const std::string key = eq == std::string::npos ? part : part.substr(0, eq);
      if (IsTrackingParamName(key)) {
        removed = true;
      } else {
        if (!keep.empty()) keep += '&';
        keep += part;
      }
    }
    if (amp == std::string::npos) break;
    pos = amp + 1;
  }
  if (!removed) return url;
  return url.substr(0, q) + (keep.empty() ? "" : "?" + keep) + frag;
}
}  // namespace

// ---------------------------------------------------------------- security log (blocked requests, CSP reports, download scans)
void Shell::LogEvent(const std::string& kind, const std::string& host, const std::string& detail) {
  SecEvent e{NowMs(), kind, host.substr(0, 253), detail.substr(0, 300)};
  seclog_.push_back(e);
  if (seclog_.size() > 2000) seclog_.erase(seclog_.begin(), seclog_.begin() + 500);
}
std::string Shell::SecLogJson(const std::string& kind) {
  std::string o = "[";
  bool first = true;
  for (auto it = seclog_.rbegin(); it != seclog_.rend(); ++it) {
    if (!kind.empty() && it->kind != kind) continue;
    o += std::string(first ? "" : ",") + "{\"t\":" + std::to_string(it->ms) + ",\"kind\":" + JsonEscape(it->kind) + ",\"host\":" + JsonEscape(it->host) + ",\"detail\":" + JsonEscape(it->detail) + "}";
    first = false;
  }
  return o + "]";
}

// ---------------------------------------------------------------- HSTS memory
void Shell::HstsRemember(const std::string& host, const std::string& header) {
  if (host.empty() || LocalHost(host)) return;
  const std::string r = HstsParse(header);   // "max-age|sub" or ""
  if (r.empty()) return;
  const size_t bar = r.find('|');
  const long long max = std::atoll(r.substr(0, bar).c_str());
  CefRefPtr<CefDictionaryValue> d = store_.Dict("hsts");
  if (max <= 0) { d->Remove(host); hsts_dirty_ = true; return; }
  d->SetString(host, std::to_string(NowSec() + std::min<long long>(max, 63072000)) + "|" + r.substr(bar + 1));
  if (d->GetSize() > 5000) { CefDictionaryValue::KeyList k; d->GetKeys(k); for (size_t i = 0; i < 500 && i < k.size(); ++i) d->Remove(k[i]); }
  hsts_dirty_ = true;
}
bool Shell::HstsKnown(const std::string& host) {
  CefRefPtr<CefDictionaryValue> d = store_.Dict("hsts");
  std::string h = host;
  bool exact = true;
  while (!h.empty()) {
    if (d->HasKey(h)) {
      const std::string v = d->GetString(h);
      const size_t bar = v.find('|');
      if (std::atoll(v.c_str()) > NowSec() && (exact || (bar != std::string::npos && v.substr(bar + 1) == "1"))) return true;
    }
    const size_t dot = h.find('.');
    if (dot == std::string::npos) break;
    h = h.substr(dot + 1);
    exact = false;
  }
  return false;
}

// ---------------------------------------------------------------- sub-resource requests of normal tabs. true = cancel the request.
bool Shell::RequestPolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefRequest> req) {
  if (req->GetResourceType() == RT_MAIN_FRAME) return false;
  Tab* t = ByBrowser(b);
  if (!t || !t->internal.empty()) return false;
  const std::string url = req->GetURL();
  if (!IsWebUrl(url) && !StartsWith(url, "ws")) return false;
  const std::string host = HostOfU(url), top = HostOfU(t->url);
  const int type = req->GetResourceType();
  // a local page (file://) may not reach the internet unless the setting allows it
  if (!SettingBool("local_remote_access") && f && StartsWith(f->GetURL().ToString(), "file://")) { CountBlocked(b); LogEvent("blocked", host, "local page -> remote address"); return true; }
  const bool third = !top.empty() && !host.empty() && !SameSite(host, top);
  // Global Privacy Control (Sec-GPC: 1) & strip Chrome variations header
  if (SettingBool("do_not_track") || SettingBool("enhanced_tracking")) req->SetHeaderByName("Sec-GPC", "1", true);
  DropHeader(req, "X-Client-Data");
  // Network-layer tracking parameter stripping (utm_*, fbclid, gclid, etc.)
  if (SettingBool("adblock") || SettingBool("enhanced_tracking")) {
    const std::string cleaned = StripTrackingParams(url);
    if (cleaned != url) { req->SetURL(cleaned); LogEvent("stripped", host, "tracking query params removed"); }
  }
  // Third-party Cookie & ETag isolation at the network layer
  if (third && (SettingBool("block_third_cookies") || SettingBool("total_cookie_protection"))) DropHeader(req, "Cookie");
  // cache-based tracking: a third party cannot see which version of its resource this browser already has
  if (third && SettingBool("block_etag_tracking")) { DropHeader(req, "If-None-Match"); DropHeader(req, "If-Modified-Since"); }
  // plain-http audio / video inside a secure page
  if (type == RT_MEDIA && StartsWith(url, "http://") && StartsWith(t->url, "https://") && SettingBool("block_mixed_audio_video")) {
    CountBlocked(b); LogEvent("blocked", host, "insecure audio/video on a secure page"); return true;
  }
  return false;
}

void Shell::ResponsePolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefRequest> req, CefRefPtr<CefResponse> resp) {
  const std::string url = req->GetURL();
  // Strip browser telemetry reporting headers (NEL / Report-To) and third-party Set-Cookie
  DropRespHeader(resp, "NEL");
  DropRespHeader(resp, "Report-To");
  DropRespHeader(resp, "Reporting-Endpoints");
  if (Tab* t = ByBrowser(b)) {
    const std::string host = HostOfU(url), top = HostOfU(t->url);
    if (!top.empty() && !host.empty() && !SameSite(host, top) && SettingBool("block_third_cookies")) {
      DropRespHeader(resp, "Set-Cookie");
    }
  }
  if (!StartsWith(url, "https://")) return;               // HSTS headers are only valid on https answers
  const std::string v = resp->GetHeaderByName("Strict-Transport-Security").ToString();
  if (!v.empty() && SettingBool("hsts_preload_check")) HstsRemember(HostOfU(url), v);
}

// ---------------------------------------------------------------- navigations. true = handled here (blocked, upgraded or replaced by a page)
bool Shell::NavigationPolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, const std::string& url, bool gesture, bool redirect, bool allowed) {
  Tab* t = ByBrowser(b);
  if (!t || !IsWebUrl(url)) return false;
  const std::string host = HostOfU(url);
  const int tid = t->id;
  if (!f->IsMain()) {   // frames: only the script-injection check applies
    if (!allowed && SettingBool("xss_auditing") && XssSuspect(url)) { CountBlocked(b); LogEvent("xss", host, "frame address with script code"); return true; }
    return false;
  }
  auto load = [this, tid](const std::string& u) {
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id, std::string address) { if (auto* tab = s->ById(id)) if (auto br = s->BrowserOf(tab)) br->GetMainFrame()->LoadURL(address); }, CefRefPtr<Shell>(this), tid, u));
  };
  // 1. https: upgrade plain http (setting https_only) and sites that asked for https earlier (HSTS)
  if (StartsWith(url, "http://") && !LocalHost(host) && !allowed) {
    const bool hsts = SettingBool("hsts_preload_check") && HstsKnown(host);
    if (hsts || SettingBool("https_only")) {
      t->upgraded_from = url;
      t->upgrade_strict = hsts || SettingBool("https_upgrade_strict");
      LogEvent("upgraded", host, hsts ? "HSTS: https only" : "http -> https");
      load("https" + url.substr(4));
      return true;
    }
  }
  // 2. reflected script injection in the address
  if (!allowed && SettingBool("xss_auditing") && XssSuspect(url)) {
    LogEvent("xss", host, "address with script code");
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id, std::string u) {
      if (auto* tab = s->ById(id)) { tab->pending_url = u; s->ShowInternalPage(tab, "warning", "Possible attack blocked", XssHtml(u)); tab->check.level = Level::kHigh; tab->check.first_line = "Address contains script code"; s->PushState(); }
    }, CefRefPtr<Shell>(this), tid, url));
    return true;
  }
  // 3. a page sending the tab to another site on its own (no click, no typed address, not a server redirect)
  if (!allowed && !gesture && !redirect && SettingBool("block_top_level_redirect") && IsWebUrl(t->url) && NowMs() > user_nav_until_ && !SameSite(HostOfU(t->url), host)) {
    LogEvent("redirect", host, "blocked redirect from " + HostOfU(t->url));
    Notice("Redirect blocked", HostOfU(t->url) + " tried to open " + host, true);
    return true;
  }
  // 4. untrusted-site sandbox: sites that only look like an imitation get no permissions, downloads or pop-ups
  const PageCheck pc = CheckPage(url);
  t->untrusted = SettingBool("sandbox_untrusted_sites") && pc.level == Level::kMedium;
  return false;
}

// ---------------------------------------------------------------- load errors -> SPS error pages
bool Shell::OnLoadFailed(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, int code, const std::string& text, const std::string& url) {
  Tab* t = ByBrowser(b);
  if (!t || !f->IsMain() || !t->internal.empty() || !IsWebUrl(url)) return false;
  const std::string cat = ErrorCategory(code);
  if (cat.empty()) return false;
  const int tid = t->id;
  // an https upgrade that failed: strict mode stops, otherwise the person may open the plain page
  if (!t->upgraded_from.empty() && url == "https" + t->upgraded_from.substr(4)) {
    const std::string from = t->upgraded_from;
    const bool strict = t->upgrade_strict;
    t->upgraded_from.clear();
    if (cat != "cert" && cat != "ssl" && cat != "blocked") {
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id, std::string u, bool st) {
        if (auto* tab = s->ById(id)) { tab->pending_url = u; s->ShowInternalPage(tab, "error", "Secure connection needed", HttpsOnlyHtml(u, st)); }
      }, CefRefPtr<Shell>(this), tid, from, strict));
      return true;
    }
  }
  if (!SettingBool("error_pages")) {   // no page at all: the tab stays empty, the address bar still shows the address
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id, std::string u) { if (auto* tab = s->ById(id)) { tab->pending_url = u; s->ShowInternalPage(tab, "error", "Page not loaded", "<!doctype html><title>Page not loaded</title>"); } }, CefRefPtr<Shell>(this), tid, url));
    return true;
  }
  if (!SettingBool("custom_error_pages")) return false;   // the engine draws its own page
  const bool cert = cat == "cert";
  const std::string host = HostOfU(url);
  const bool overridable = cert && !HstsKnown(host);
  CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id, std::string u, int c, std::string d, bool is_cert, bool ov) {
    if (auto* tab = s->ById(id)) {
      tab->pending_url = u;
      s->ShowInternalPage(tab, is_cert ? "warning" : "error", is_cert ? "Your connection is not private" : "Page not reachable", is_cert ? CertHtml(u, c, d, ov) : ErrorHtml(u, c, d));
      if (is_cert) { tab->check.level = Level::kHigh; tab->check.first_line = "Certificate problem"; s->PushState(); }
    }
  }, CefRefPtr<Shell>(this), tid, url, code, text, cert, overridable));
  return true;
}

// true = accept the certificate problem (the person chose "proceed", the setting allows it, or CT enforcement is off)
bool Shell::CertificateDecision(CefRefPtr<CefBrowser> b, int err, const std::string& url, bool allowed) {
  (void)b;
  if (IsBankingUrl(url)) { LogEvent("cert", HostOfU(url), "refused, banking shield (error " + std::to_string(err) + ")"); return false; }   // a bank page never gets a certificate exception
  if (SettingBool("certificate_errors")) { LogEvent("cert", HostOfU(url), "accepted (setting)"); return true; }
  if (allowed && !HstsKnown(HostOfU(url))) { LogEvent("cert", HostOfU(url), "accepted by the person"); return true; }
  if (err == -214 && !SettingBool("certificate_transparency")) return true;   // ERR_CERTIFICATE_TRANSPARENCY_REQUIRED
  LogEvent("cert", HostOfU(url), "refused, error " + std::to_string(err));
  return false;
}

// ---------------------------------------------------------------- CSP violation reports from pages (guard.js -> "csp:<directive>")
void Shell::CspViolation(CefRefPtr<CefBrowser> b, const std::string& what) {
  if (!SettingBool("content_security_audit")) return;
  Tab* t = ByBrowser(b);
  if (!t || !t->internal.empty()) return;
  if (what.empty() || what.size() > 60) return;
  for (char c : what) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == ':' || c == '.' || c == '/' || c == '_')) return;
  LogEvent("csp", HostOfU(t->url), what);
}

}  // namespace sps
