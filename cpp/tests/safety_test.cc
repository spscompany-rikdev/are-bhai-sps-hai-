// Verifies the C++ <-> Rust boundary (links the Rust static library; no CEF needed).
#include <cstdio>
#include <string>

#include "../safety.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
  using namespace sps;
  CHECK(CheckPage("https://www.hdfcbank.com/login").level == Level::kOk);
  CHECK(CheckPage("https://www.hdfcbank.com/login").financial);
  CHECK(CheckPage("https://hdfcbnak.com").level == Level::kHigh);
  CHECK(CheckPage("https://paypal.com-secure.xyz/a").level == Level::kHigh);
  CHECK(CheckPage("http://example.org").level == Level::kMedium);
  CHECK(CheckPage("about:blank").level == Level::kNone);
  CHECK(CheckPage("https://hdfcbnak.com").lines_html.find("<li>") == 0);
  CHECK(CheckPage("https://hdfcbnak.com").registrable == "hdfcbnak.com");
  CHECK(CheckDownload("invoice.pdf.exe").verdict == Verdict::kBlock);
  CHECK(CheckDownload("setup.exe").verdict == Verdict::kWarn);
  CHECK(CheckDownload("a.png").verdict == Verdict::kAllow);
  CHECK(HtmlEscape("<a href=\"x\">&") == "&lt;a href=&quot;x&quot;&gt;&amp;");
  CHECK(!SafetyVersion().empty());
  CHECK(JsonEscape("a\"b\\c\n") == "\"a\\\"b\\\\c\\n\"");
  CHECK(AuditJson("https_only=0").find("\"score\"") != std::string::npos);
  CHECK(UpdateCheckJson("nothing", "1.0.0").find("\"ok\":false") != std::string::npos);
  CHECK(RecommendedSettings().find("https_only=1") != std::string::npos);
  CHECK(PageCheckJson("https://hdfcbnak.com").find("\"level\":\"high\"") != std::string::npos);
  CHECK(CheckPage("").level == Level::kNone);
  CHECK(BlockerLoadBuiltin() > 100);
  BlockerLoad("ads", "||ads.example.com^\n");
  CHECK(ShouldBlock("https://ads.example.com/x.js", "news.org"));
  CHECK(!ShouldBlock("https://ads.example.com/x.js", "www.example.com"));
  CHECK(ShouldBlock("https://doubleclick.net/a", "news.org"));
  BlockerLoad("threat", "0.0.0.0 evil-phish.xyz\n");
  CHECK(IsThreatUrl("https://evil-phish.xyz/") && !IsThreatUrl("https://example.org/"));
  std::string blob, plain;
  CHECK(VaultEncrypt("pw", "{\"x\":1}", &blob));
  CHECK(VaultDecrypt("pw", blob, &plain) && plain == "{\"x\":1}");
  CHECK(!VaultDecrypt("bad", blob, &plain));
  // strict filter engine
  CHECK(FilterLoadBuiltin() > 100 && FilterCount() > 100);
  CHECK(FilterShouldBlock("https://doubleclick.net/ads/x.js", "example.com", kTScript, 1));
  CHECK(!FilterShouldBlock("https://example.com/app.js", "example.com", kTScript, 0));
  CHECK(!CosmeticCss("example.com").empty());
  FilterClear();
  CHECK(FilterLoad("||adhost.test^$third-party\n") >= 1);
  CHECK(FilterShouldBlock("https://adhost.test/a.png", "site.org", kTImage, 1));
  // lockdown
  LockdownSet(true, true, false, "example.com", "evil.test");
  CHECK(LockdownCheck("https://example.com/", true) == LockAction::kAllow);
  CHECK(LockdownCheck("https://other.com/", true) == LockAction::kBlock);
  CHECK(LockdownCheck("http://example.com/", true) == LockAction::kUpgrade);
  CHECK(LockdownJson("https://other.com/", true).find("block") != std::string::npos);
  LockdownSet(false, false, false, "", "");
  // wireguard / sandbox
  CHECK(!WgCheckJson("[Interface]\nPrivateKey = x\n").empty());
  std::string r;
  CHECK(!WgRender("not a conf", true, "linux", &r));
  CHECK(!SandboxLevelJson("strict").empty());
  CHECK(!SandboxSeccompHex(2, "x86_64").empty());
  std::puts(failures ? "FAILED" : "OK");
  return failures ? 1 : 0;
}
