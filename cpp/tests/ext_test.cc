#include <cstdio>

#include "../ext_core.h"
#include "../minijson.h"
#include "../safety.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
int main() {
  using namespace sps;
  mj::Value v; std::string e;
  CHECK(mj::Parse("{\"a\":[1,2,{\"b\":\"x\\u00e9\\n\"}],\"t\":true,\"n\":null}", &v, &e) && v.Get("a")->a.size() == 3 && v.Get("a")->a[2].Str("b") == "x\xc3\xa9\n" && v.Bool("t"));
  CHECK(!mj::Parse("{\"a\":1,}", &v, &e));
  CHECK(!mj::Parse("[1 2]", &v, &e));
  CHECK(!mj::Parse("{\"a\":1} x", &v, &e));
  CHECK(!mj::Parse(std::string(200, '['), &v, &e));
  CHECK(mj::Parse("\xEF\xBB\xBF[1]", &v, &e));
  // match patterns
  CHECK(ext::MatchPattern("<all_urls>", "https://a.com/x"));
  CHECK(ext::MatchPattern("*://*.example.com/*", "https://www.example.com/a?b=1"));
  CHECK(ext::MatchPattern("*://*.example.com/*", "http://example.com/"));
  CHECK(!ext::MatchPattern("*://*.example.com/*", "https://notexample.com/"));
  CHECK(!ext::MatchPattern("https://example.com/*", "http://example.com/"));
  CHECK(ext::MatchPattern("https://example.com/path*", "https://example.com/path/deep"));
  CHECK(!ext::MatchPattern("https://example.com/path", "https://example.com/path/deep"));
  CHECK(ext::MatchPattern("https://example.com/*", "https://user:pw@example.com:8443/x#frag"));
  CHECK(!ext::MatchPattern("*://*/*", "file:///etc/passwd"));
  // manifest
  ext::Manifest m;
  CHECK(ext::ParseManifest("{\"name\":\"T\",\"version\":\"1.2\",\"manifest_version\":3,\"content_scripts\":[{\"matches\":[\"https://a.com/*\"],\"js\":[\"c.js\"],\"run_at\":\"document_start\"}],"
                           "\"declarative_net_request\":{\"rule_resources\":[{\"id\":\"r\",\"enabled\":true,\"path\":\"rules.json\"}]}}", &m, nullptr) && m.scripts.size() == 1 && m.scripts[0].run_at == "document_start" && m.dnr_files.size() == 1);
  std::string err;
  CHECK(!ext::ParseManifest("{\"name\":\"T\",\"version\":\"1\",\"manifest_version\":3,\"content_scripts\":[{\"matches\":[\"*://*/*\"],\"js\":[\"../../x.js\"]}]}", &m, &err));
  CHECK(!ext::ParseManifest("{\"name\":\"T\",\"version\":\"1\",\"manifest_version\":4}", &m, &err));
  CHECK(!ext::SafeRelativePath("/etc/passwd") && !ext::SafeRelativePath("a/../b") && !ext::SafeRelativePath("C:x") && ext::SafeRelativePath("js/a.js"));
  // DNR -> ABP, then through the real Rust filter engine
  int ok = 0, skip = 0;
  const std::string abp = ext::DnrToAbp("[{\"id\":1,\"action\":{\"type\":\"block\"},\"condition\":{\"urlFilter\":\"||ads.test^\",\"resourceTypes\":[\"script\",\"image\"],\"domainType\":\"thirdParty\"}},"
                                        "{\"id\":2,\"action\":{\"type\":\"allow\"},\"condition\":{\"urlFilter\":\"||ads.test/ok.js\"}},"
                                        "{\"id\":3,\"action\":{\"type\":\"block\"},\"condition\":{\"regexFilter\":\"^x\"}},"
                                        "{\"id\":4,\"action\":{\"type\":\"redirect\"},\"condition\":{\"urlFilter\":\"x\"}}]", &ok, &skip);
  CHECK(ok == 2 && skip == 2 && abp.find("||ads.test^$script,image,third-party") != std::string::npos && abp.find("@@||ads.test/ok.js") != std::string::npos);
  FilterClear();
  FilterLoad(abp);
  CHECK(FilterShouldBlock("https://ads.test/a.js", "site.org", kTScript, 1));
  CHECK(!FilterShouldBlock("https://ads.test/ok.js", "site.org", kTScript, 1));
  CHECK(!FilterShouldBlock("https://ads.test/a.css", "site.org", kTStylesheet, 1));
  CHECK(ext::ExtensionId("a", "/x") == ext::ExtensionId("a", "/x") && ext::ExtensionId("a", "/x") != ext::ExtensionId("b", "/x") && ext::ExtensionId("a", "/x").size() == 16);
  CHECK(ext::WrapScript("id", "N</script>", "1", "var x=1;").find("</script>") == std::string::npos);
  std::puts(failures ? "FAILED" : "OK");
  return failures ? 1 : 0;
}
