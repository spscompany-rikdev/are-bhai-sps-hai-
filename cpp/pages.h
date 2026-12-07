// Built-in pages (new tab, warning, Trust Center, About). Pure C++ strings: no CEF needed, unit-tested.
#pragma once
#include <string>

#include "safety.h"

namespace sps {
std::string PctEncode(const std::string& s);
std::string PctDecode(const std::string& s);
std::string DataUrl(const std::string& html);

std::string NewTabHtml();
// Shown instead of a page that looks like an imitation of a bank/payment/brand site.
std::string WarningHtml(const std::string& url, const PageCheck& pc);
std::string ThreatHtml(const std::string& url);
std::string SafePlayerHtml(const std::string& url);
// Network error pages (setting custom_error_pages). ErrorCategory("") = leave the engine's own handling (user abort, server answers).
std::string ErrorCategory(int net_error);
std::string ErrorHtml(const std::string& url, int net_error, const std::string& detail);
std::string CertHtml(const std::string& url, int net_error, const std::string& detail, bool overridable);
std::string XssHtml(const std::string& url);                                      // setting xss_auditing
std::string HttpsOnlyHtml(const std::string& url, bool strict);                   // plain-http address refused / not upgradable
std::string UntrustedDownloadNote(const std::string& host);                       // setting sandbox_untrusted_sites   // page shown when the Safe video player blocks an adult site
std::string LockdownHtml(const std::string& url, const std::string& decision_json);   // blocked by lockdown / emergency block list   // address is on a malware/phishing list
std::string TrustCenterHtml(const std::string& url, const PageCheck& pc, const std::string& engine_text);
std::string AboutHtml(const std::string& app_version, const std::string& engine_text);
std::string UnknownInternalHtml(const std::string& url);   // sps://<unknown>: lists the pages that do exist

// Internal link schemes used by built-in pages (intercepted in OnBeforeBrowse; never leave the browser).
inline const char* kProceedScheme = "sps-proceed:";
inline const char* kBackScheme = "sps-back:";
}  // namespace sps
