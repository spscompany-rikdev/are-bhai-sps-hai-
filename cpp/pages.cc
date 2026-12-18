#include "pages.h"
#include "internal_pages.h"

#include <cctype>
#include <cstdio>
#include <vector>

namespace sps {
namespace {
const char* kCss = R"(
:root{color-scheme:light dark;--bg:#fff;--fg:#202124;--mut:#5f6368;--card:#f1f3f4;--acc:#1a73e8;--ok:#188038;--warn:#b06000;--bad:#d93025}
@media(prefers-color-scheme:dark){:root{--bg:#202124;--fg:#e8eaed;--mut:#9aa0a6;--card:#303134;--acc:#8ab4f8;--ok:#81c995;--warn:#fdd663;--bad:#f28b82}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.55 "Segoe UI",system-ui,sans-serif}
main{max-width:720px;margin:0 auto;padding:48px 20px}h1{font-size:26px;margin:0 0 6px}h2{font-size:17px;margin:26px 0 8px}
.card{background:var(--card);border-radius:14px;padding:18px 20px;margin:14px 0}.mut{color:var(--mut)}
a.btn,button{display:inline-block;border:0;border-radius:20px;padding:9px 22px;font:inherit;cursor:pointer;text-decoration:none;background:var(--acc);color:#fff;margin:6px 8px 0 0}
a.ghost{background:transparent;color:var(--acc);border:1px solid var(--mut)}
.ok{color:var(--ok)}.medium{color:var(--warn)}.high{color:var(--bad)}code{background:var(--card);padding:2px 6px;border-radius:6px;word-break:break-all}
form{display:flex;gap:8px;margin:28px 0}input{flex:1;padding:12px 18px;border-radius:24px;border:1px solid var(--mut);background:var(--card);color:var(--fg);font:inherit}
)";
std::string Page(const std::string& title, const std::string& body) {
  return "<!doctype html><html><head><meta charset=utf-8><title>" + HtmlEscape(title) +
         "</title><meta name=viewport content='width=device-width,initial-scale=1'><style>" + kCss + "</style></head><body><main>" + body +
         "</main></body></html>";
}
}  // namespace

std::string PctEncode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string o;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o.push_back(static_cast<char>(c));
    else { o.push_back('%'); o.push_back(hex[c >> 4]); o.push_back(hex[c & 15]); }
  }
  return o;
}
std::string PctDecode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() + 0 && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      o.push_back(static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)));
      i += 2;
    } else {
      o.push_back(s[i]);
    }
  }
  return o;
}
std::string DataUrl(const std::string& html) { return "data:text/html;charset=utf-8," + PctEncode(html); }

std::string NewTabHtml() {
  return Page("New tab",
              "<h1>SPS Browser</h1><p class=mut>Private by default. Checks happen on this computer.</p>"
              "<form action='https://www.google.com/search' method=get><input name=q placeholder='Search or type an address' autofocus>"
              "<button>Search</button></form>"
              "<div class=card><b>Shortcuts</b><br><span class=mut>Ctrl+T new tab &middot; Ctrl+W close &middot; Ctrl+L address bar &middot; "
              "F5 reload &middot; F12 developer tools &middot; Ctrl+Shift+T Trust Center</span></div>");
}

std::string WarningHtml(const std::string& url, const PageCheck& pc) {
  std::string b = "<h1 class=high>&#9888; Possible fake site</h1><p>SPS Browser stopped this page because its address looks like an imitation "
                  "of a well-known site. Do not type passwords, OTPs or card numbers here.</p><div class=card><b>Why</b><ul>" + pc.lines_html +
                  "</ul><p class=mut>Address you opened: <code>" + HtmlEscape(url) + "</code></p></div>"
                  "<a class=btn href='" + std::string(kBackScheme) + "'>Go back to safety</a>"
                  "<a class='btn ghost' href='" + kProceedScheme + PctEncode(url) + "'>I understand the risk, continue</a>"
                  "<p class=mut>The check is done on your computer and nothing is sent anywhere. It can be wrong; real banks and "
                  "shops can occasionally look unusual.</p>";
  return Page("Possible fake site", b);
}


// ---------------------------------------------------------------- network error pages (ported from sps_pages.py)
namespace {
struct ErrText { const char* key; const char* title; const char* text; std::vector<const char*> tips; const char* icon; };
const std::vector<ErrText>& ErrTable() {
  static const std::vector<ErrText> t = {
      {"offline", "No internet connection", "Your computer is not connected to the internet.", {"Check the network cable, Wi-Fi or mobile data.", "Restart your router or modem.", "This page reloads by itself when you are back online."}, "&#128246;"},
      {"dns", "This site can't be found", "The server's address could not be looked up (DNS).", {"Check that the address is spelled correctly.", "Try again in a few minutes.", "Check your DNS / proxy / VPN settings."}, "&#128269;"},
      {"refused", "The site refused to connect", "The server is reachable but it did not accept the connection.", {"The site may be down for maintenance.", "Check that a firewall or antivirus is not blocking it."}, "&#9940;"},
      {"timeout", "The site took too long to respond", "The connection was lost or the server did not answer in time.", {"Check your internet connection and try again.", "The site may be overloaded right now."}, "&#8987;"},
      {"reset", "The connection was interrupted", "The connection was reset while the page was loading.", {"Reload the page.", "If it keeps happening, try another network."}, "&#128260;"},
      {"ssl", "A secure connection could not be made", "The site uses encryption (HTTPS) in a way this browser cannot use safely.", {"The site may be configured incorrectly.", "Do not enter passwords on this site."}, "&#128274;"},
      {"redirects", "Too many redirects", "The site keeps sending the browser from page to page.", {"Clear the cookies for this site and try again."}, "&#128260;"},
      {"blocked", "This page was blocked", "SPS Browser blocked this address.", {"Check Settings > Security if you did not expect this."}, "&#9940;"},
      {"badurl", "The address is not valid", "The browser cannot open this kind of address.", {"Check the address for typing mistakes."}, "&#9888;&#65039;"},
      {"generic", "This page can't be reached", "Something went wrong while loading the page.", {"Reload the page.", "Try again later."}, "&#9888;&#65039;"},
  };
  return t;
}
std::string JsStr(const std::string& s) {   // JSON string with < > & escaped: a hostile address can never close the script element
  std::string o = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break; case '\\': o += "\\\\"; break; case '\n': o += "\\n"; break; case '\r': o += "\\r"; break;
      case '<': o += "\\u003c"; break; case '>': o += "\\u003e"; break; case '&': o += "\\u0026"; break;
      default: if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += static_cast<char>(c);
    }
  }
  return o + "\"";
}
std::string HostFromUrl(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return u;
  a += 3;
  size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  return at == std::string::npos ? h : h.substr(at + 1);
}
}  // namespace

std::string ErrorCategory(int c) {
  if (c == -3 || c == 0) return "";                                         // aborted by the user / a newer navigation
  if (c <= -200 && c >= -220) return "cert";
  switch (c) {
    case -106: case -21: return "offline";
    case -105: case -137: case -801: return "dns";
    case -102: return "refused";
    case -118: case -7: case -109: return "timeout";
    case -101: case -100: case -324: case -104: return "reset";
    case -107: case -113: case -501: return "ssl";
    case -310: return "redirects";
    case -20: case -22: return "blocked";
    case -300: case -301: case -302: return "badurl";
    default: return "generic";
  }
}

std::string ErrorHtml(const std::string& url, int code, const std::string& detail) {
  std::string cat = ErrorCategory(code);
  if (cat.empty() || cat == "cert") cat = "generic";
  const ErrText* e = &ErrTable().back();
  for (auto& x : ErrTable()) if (cat == x.key) e = &x;
  std::string lis;
  for (auto* t : e->tips) lis += std::string("<li>") + HtmlEscape(t) + "</li>";
  const bool auto_reload = cat == "offline" || cat == "dns" || cat == "timeout";
  return Page(e->title,
              std::string("<div style='font-size:46px'>") + e->icon + "</div><h1>" + HtmlEscape(e->title) + "</h1><p><b>" + HtmlEscape(HostFromUrl(url)) + "</b></p><p>" + HtmlEscape(e->text) + "</p><ul>" + lis + "</ul>"
              "<a class=btn href='#' id=r>Reload</a><p class=mut>Error code: " + std::to_string(code) + (detail.empty() ? "" : " - " + HtmlEscape(detail)) + "</p>"
              "<script>var U=" + JsStr(url) + ";document.getElementById('r').addEventListener('click',function(e){e.preventDefault();location.replace(U)});" +
              (auto_reload ? "window.addEventListener('online',function(){location.replace(U)});" : "") + "</script>");
}

std::string CertHtml(const std::string& url, int code, const std::string& detail, bool overridable) {
  const std::string host = HostFromUrl(url);
  const std::string proceed = overridable ? "<a class='btn ghost' href='" + std::string(kProceedScheme) + PctEncode(url) + "'>Proceed to " + HtmlEscape(host) + " (unsafe)</a>"
                                          : "<p class=mut>This site cannot be opened with a certificate error.</p>";
  return Page("Your connection is not private",
              "<h1 class=high>&#128274; Your connection is not private</h1><p>Attackers might be trying to steal your information from <b>" + HtmlEscape(host) + "</b> (for example passwords, messages or credit cards).</p>"
              "<a class=btn href='" + std::string(kBackScheme) + "'>Back to safety</a>"
              "<details><summary>Advanced</summary><p>" + HtmlEscape(detail.empty() ? "The site's security certificate could not be verified." : detail) + " (error " + std::to_string(code) + ")</p>" + proceed + "</details>");
}

std::string XssHtml(const std::string& url) {
  return Page("Possible attack blocked",
              "<h1 class=high>&#9888; Possible cross-site scripting attack blocked</h1><p>The address of this page contains program code that a website could be tricked into running. SPS Browser stopped it before anything was loaded.</p>"
              "<div class=card><p class=mut>Address: <code>" + HtmlEscape(url.size() > 400 ? url.substr(0, 400) + "..." : url) + "</code></p></div>"
              "<a class=btn href='" + std::string(kBackScheme) + "'>Go back to safety</a><a class='btn ghost' href='" + kProceedScheme + PctEncode(url) + "'>I understand the risk, continue</a>"
              "<p class=mut>You can switch this protection off in Settings &gt; Security (XSS auditing). A normal search can look like this by mistake.</p>");
}

std::string HttpsOnlyHtml(const std::string& url, bool strict) {
  return Page("Secure connection needed",
              "<h1 class=high>&#128274; This site does not offer a secure connection</h1><p>SPS Browser is set to open only encrypted (https) addresses, and <b>" + HtmlEscape(HostFromUrl(url)) + "</b> did not answer on https.</p>" +
              std::string("<a class=btn href='") + kBackScheme + "'>Go back</a>" +
              (strict ? "<p class=mut>Strict mode is on: plain http is never used as a fallback. Change it in Settings &gt; Security.</p>"
                      : "<a class='btn ghost' href='" + std::string(kProceedScheme) + PctEncode(url) + "'>Open the unencrypted page anyway</a><p class=mut>Anything you type there can be read by others on the network.</p>"));
}

std::string UntrustedDownloadNote(const std::string& host) {
  return "Downloads from " + host + " are blocked: the site looks suspicious (untrusted-site sandbox).";
}

std::string ThreatHtml(const std::string& url) {
  return Page("Dangerous site blocked",
              "<h1 class=high>&#9888; Dangerous site blocked</h1><p>This address is on a list of sites known for malware or phishing, so SPS Browser stopped it before anything was loaded.</p>"
              "<div class=card><p class=mut>Address: <code>" + HtmlEscape(url) + "</code></p></div>"
              "<a class=btn href='" + std::string(kBackScheme) + "'>Go back to safety</a>"
              "<a class='btn ghost' href='" + kProceedScheme + PctEncode(url) + "'>I understand the risk, continue</a>"
              "<p class=mut>The lists come from public sources (see Settings) and are checked on your computer. A site can be listed by mistake or after it was cleaned up.</p>");
}

std::string SafePlayerHtml(const std::string& url) {
  return Page("Blocked by Safe video player",
              "<h1>&#128737; Blocked by Safe video player</h1><p>This site is on the list of adult websites, so SPS Browser did not load it.</p>"
              "<div class=card><p class=mut>Address: <code>" + HtmlEscape(url) + "</code></p></div>"
              "<a class=btn href='" + std::string(kBackScheme) + "'>Go back</a>"
              "<p class=mut>Safe video player is on. It can be switched off in Settings &gt; Security &amp; privacy, and if a PIN was set only someone who knows it can do that. "
              "No filter is perfect: this is a safety net, not a guarantee.</p>");
}

std::string LockdownHtml(const std::string& url, const std::string& j) {
  std::string why = "Blocked by your safety rules.";
  const size_t a = j.find("\"reason\":\"");
  if (a != std::string::npos) {
    const size_t s = a + 10;
    std::string r;
    for (size_t i = s; i < j.size() && j[i] != '"'; ++i) { if (j[i] == '\\' && i + 1 < j.size()) ++i; r.push_back(j[i]); }
    if (!r.empty()) why = r;
  }
  return Page("Blocked", "<h1 class=high>&#128274; Blocked</h1><p>" + HtmlEscape(why) + "</p><div class=card><p class=mut>Address: <code>" + HtmlEscape(url) +
              "</code></p></div><a class=btn href='" + std::string(kBackScheme) + "'>Go back</a>"
              "<p class=mut>You can change this in Settings &rsaquo; Emergency lockdown.</p>");
}

std::string TrustCenterHtml(const std::string& url, const PageCheck& pc, const std::string& engine) {
  std::string lvl = pc.level == Level::kOk ? "ok" : pc.level == Level::kMedium ? "medium" : pc.level == Level::kHigh ? "high" : "";
  std::string head = pc.level == Level::kOk ? "No problem found" : pc.level == Level::kMedium ? "Be careful" : pc.level == Level::kHigh ? "Danger: do not log in" : "";
  std::string b = "<h1>Trust Center</h1><p class=mut>Everything here is checked on your computer. Nothing is sent anywhere.</p><h2>This page</h2>";
  if (pc.level == Level::kNone) {
    b += "<div class=card>Open a website, then press Ctrl+Shift+T again.</div>";
  } else {
    b += "<div class=card><b class=" + lvl + ">" + head + "</b><ul>" + pc.lines_html + "</ul><p>Real site (registered name): <b>" +
         HtmlEscape(pc.registrable) + "</b>" + (pc.financial ? " &mdash; banking/payment type" : "") + "<br><span class=mut><code>" + HtmlEscape(url) +
         "</code></span></p></div>";
  }
  b += "<h2>Engine and updates</h2><div class=card>" + HtmlEscape(engine) +
       "<br><span class=mut>Security fixes for the web engine arrive when a new version of SPS Browser is installed. "
       "Keep automatic updates on.</span></div>"
       "<h2>Banking checklist</h2><div class=card><ul>"
       "<li>Type your bank's address yourself, or use a bookmark you made on the real site. Do not click links in SMS, e-mail or chat.</li>"
       "<li>Check the registered name above matches your bank. The padlock alone does not prove a site is real.</li>"
       "<li>Turn on two-step login at your bank. Never share an OTP, PIN or CVV: banks never ask for them.</li>"
       "<li>If your computer has malware (a keylogger), no browser can protect you. Keep Windows updated.</li></ul></div>";
  return Page("Trust Center", b);
}

std::string AboutHtml(const std::string& v, const std::string& engine) {
  return Page("About SPS Browser",
              "<h1>SPS Browser</h1><div class=card>Version <b>" + HtmlEscape(v) + "</b><br>" + HtmlEscape(engine) +
                  "<br>Safety core: Rust (memory-safe), user interface and engine integration: C++ (CEF).<br>License: GPL-3.0</div>"
                  "<p class=mut>One-person project. Installers are not code-signed yet, so Windows may show an 'unknown publisher' warning.</p>");
}

std::string UnknownInternalHtml(const std::string& url) {
  std::string list;
  for (const internal::Entry& e : internal::All()) list += std::string("<li><code>sps://") + e.name + "</code> &ndash; " + HtmlEscape(e.title) + "</li>";
  return Page("Unknown SPS page",
              "<div class=card><h1>Unknown SPS page</h1><p>There is no internal page called <code>" + HtmlEscape(url) + "</code>.</p>"
              "<p class=mut>These pages exist:</p><ul>" + list + "</ul></div>");
}

}  // namespace sps
