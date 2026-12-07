#include <cstdio>
#include "../pages.h"
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
int main() {
  using namespace sps;
  std::string u = "https://hdfcbnak.com/a b?x=1&y=<2>";
  CHECK(PctDecode(PctEncode(u)) == u);
  CHECK(DataUrl("<p>").rfind("data:text/html;charset=utf-8,", 0) == 0);
  PageCheck pc = CheckPage("https://hdfcbnak.com/<script>");
  std::string w = WarningHtml("https://hdfcbnak.com/<script>", pc);
  CHECK(w.find("<script>") == std::string::npos);      // untrusted URL must never reach the page unescaped
  CHECK(w.find(kProceedScheme) != std::string::npos);
  CHECK(TrustCenterHtml(u, pc, "CEF 1").find("Danger") != std::string::npos);
  CHECK(NewTabHtml().find("DuckDuckGo") == std::string::npos);
  CHECK(AboutHtml("1.0<", "e").find("1.0&lt;") != std::string::npos);
  {
    const std::string h = UnknownInternalHtml("sps://<script>alert(1)</script>");
    CHECK(h.find("<script>alert(1)</script>") == std::string::npos);          // the typed address is escaped
    CHECK(h.find("&lt;script&gt;") != std::string::npos);
    CHECK(h.find("sps://support") != std::string::npos && h.find("sps://whats-new") != std::string::npos);  // lists the real pages
  }
  std::puts(failures ? "FAILED" : "OK");
  return failures;
}
