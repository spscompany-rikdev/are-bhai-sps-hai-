#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include "../internal_pages.h"

using namespace sps::internal;
static int n = 0;
#define CHECK(c) do { n++; if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
  const std::string P = "file:///opt/sps/ui/";
  Route r;
  // parsing: both spellings, case, trailing slash, query, fragment, spaces
  CHECK(Parse("sps://support", &r) && std::string(r.entry->name) == "support");
  CHECK(Parse("sps:whats-new", &r) && std::string(r.entry->name) == "whats-new");
  CHECK(Parse("  SPS://Dino/  ", &r) && std::string(r.entry->name) == "dino");
  CHECK(Parse("sps://support?x=1#diag", &r) && r.fragment == "diag");
  CHECK(Parse("sps://settings#tabs", &r) && SettingsSection(r) == "tabs");
  CHECK(Parse("sps://emergency", &r) && SettingsSection(r) == "lockdown");
  CHECK(Parse("sps://permissions", &r) && SettingsSection(r) == "persite");
  CHECK(Parse("sps://extensions#new", &r) && std::string(r.entry->name) == "extensions" && r.entry->kind == Kind::kPage && r.fragment == "new");   // the extension manager is a page of its own
  CHECK(Parse("sps://settings", &r) && SettingsSection(r).empty());
  CHECK(Parse("sps://security", &r) && r.entry->kind == Kind::kPanel && std::string(r.entry->target) == "privacy");
  // unknown / hostile names are recognised as sps but never resolve
  CHECK(IsSpsUrl("sps://nope") && !Parse("sps://nope", &r));
  CHECK(IsSpsUrl("sps:") && !Parse("sps:", &r));
  CHECK(!Parse("sps://../../etc/passwd", &r));
  CHECK(Parse("sps://support/../x", &r) && std::string(r.entry->name) == "support");  // the path part is ignored, it never reaches a file URL
  CHECK(!Parse("sps://sup port", &r));
  CHECK(!Parse("sps://%73upport", &r));
  CHECK(!IsSpsUrl("https://sps.example/") && !IsSpsUrl("spsx://support") && !IsSpsUrl("") && !IsSpsUrl("sp"));
  // a fragment with unsafe characters is dropped, not passed on
  CHECK(Parse("sps://support#a\"><script>", &r) && r.fragment.empty());
  CHECK(PageFileUrl(P, *Find("support"), "diag") == P + "pages/support.html#diag");
  CHECK(PageFileUrl(P, *Find("support"), "a b") == P + "pages/support.html");
  // address bar display and reverse lookup
  CHECK(DisplayUrl(P, P + "pages/whats-new.html") == "sps://whats-new");
  CHECK(DisplayUrl(P, P + "pages/support.html#diag") == "sps://support#diag");
  CHECK(DisplayUrl(P, P + "settings.html#tabs") == "sps://settings#tabs");
  CHECK(DisplayUrl(P, P + "settings.html") == "sps://settings");
  CHECK(DisplayUrl(P, P + "newtab.html").empty() && DisplayUrl(P, P + "pages/unknown.html").empty() && DisplayUrl(P, "https://x.org/").empty());
  CHECK(DisplayUrl(P, P + "settings.htmlx").empty() && DisplayUrl(P, P + "pages/support.htmlx").empty());
  // pages whose file name differs from the route name must still be recognised, so their bridge commands are allowed
  CHECK(PageNameFromUrl(P, P + "pages/default_browser.html") == "default-browser" && BridgeAllows("default-browser", "defaultBrowserSet"));
  CHECK(PageNameFromUrl(P, P + "pages/bookmarks.html") == "bookmark-manager" && PageNameFromUrl(P, P + "pages/recent.html") == "recently-closed");
  CHECK(PageNameFromUrl(P, P + "pages/security_log.html") == "security-log" && PageNameFromUrl(P, P + "pages/privacy_guide.html") == "privacy-guide" && PageNameFromUrl(P, P + "pages/sync.html") == "sync-manager");
  CHECK(PageNameFromUrl(P, P + "pages/dino.html") == "dino" && PageNameFromUrl(P, P + "pages/dino.js").empty() && PageNameFromUrl(P, P + "pages/settings.html").empty());
  // bridge permissions are per page and exact
  CHECK(BridgeAllows("support", "supportInfo") && BridgeAllows("support", "openUrl") && BridgeAllows("support", "uiSettings"));
  CHECK(BridgeAllows("whats-new", "appVersion") && !BridgeAllows("support", "appVersion") && !BridgeAllows("dino", "appVersion"));
  CHECK(!BridgeAllows("dino", "supportInfo") && !BridgeAllows("whats-new", "openUrl") && BridgeAllows("dino", "uiSettings"));
  CHECK(!BridgeAllows("support", "support") && !BridgeAllows("support", "") && !BridgeAllows("settings", "uiSettings") && !BridgeAllows("nope", "openUrl"));
  CHECK(!BridgeAllows("support", "getSettings") && !BridgeAllows("support", "vaultList"));  // never the secret-bearing commands
  // table sanity: unique names, valid charset, pages have a bridge list, others have none
  std::set<std::string> seen;
  std::map<std::string, std::string> bridge_of_page;
  for (const Entry& e : All()) {
    CHECK(seen.insert(e.name).second);
    Route q;
    CHECK(Parse(std::string("sps://") + e.name, &q) && q.entry == &e);
    if (e.kind == Kind::kPage) {
      // several names may open one page file (sps://terms and sps://privacy are sections of "legal"): they must all carry the SAME bridge list,
      // so an alias can never give a page more rights than the page itself
      CHECK(std::string(e.bridge).size() > 0 && std::string(e.target).size() > 0);
      auto it = bridge_of_page.find(e.target);
      if (it == bridge_of_page.end()) bridge_of_page[e.target] = e.bridge;
      else CHECK(it->second == e.bridge);
    } else CHECK(std::string(e.bridge).empty());
  }
  std::printf("internal_pages_test: %d checks passed\n", n);
}
