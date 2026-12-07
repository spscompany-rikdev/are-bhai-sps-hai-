#include <cstdio>
#include <cstdlib>

#include "../notify.h"

using namespace sps::notify;
static int n = 0;
#define CHECK(c) do { n++; if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
  // Clean keeps readable text and drops everything that could break a command line
  CHECK(Clean("Your code is 123456") == "Your code is 123456");
  CHECK(Clean("a\"b'c`d$e;f&g|h<i>j\\k") == "abcde;fghijk");
  CHECK(Clean("It works for 5 minutes.\nDo not share it.") == "It works for 5 minutes.\nDo not share it.");
  CHECK(Clean("\xC3\xA4\xC3\xB6 ok").find("\xC3") == std::string::npos);
  CHECK(Clean("").empty());
  // Linux
  auto l = Argv("linux", "SPS Browser - your code", "Your code is 123456\nIt works for 5 minutes.");
  CHECK(l.size() == 9 && l[0] == "notify-send" && l[1] == "-a" && l[2] == "SPS Browser" && l[3] == "-u" && l[4] == "critical");
  CHECK(l[7] == "SPS Browser - your code" && l[8].find("123456") != std::string::npos && l[8].find('\n') != std::string::npos);
  // macOS
  auto m = Argv("macos", "T", "Code 111222\nsecond line");
  CHECK(m.size() == 3 && m[0] == "osascript" && m[1] == "-e");
  CHECK(m[2] == "display notification \"Code 111222 second line\" with title \"T\"");
  // Windows
  auto w = Argv("windows", "SPS Browser - your code", "Your code is 654321\nIt works for 5 minutes.");
  CHECK(w.size() == 5 && w[0] == "powershell" && w[1] == "-NoProfile" && w[3] == "-Command");
  CHECK(w[4].find("654321") != std::string::npos && w[4].find("CreateToastNotifier('SPS Browser')") != std::string::npos);
  CHECK(w[4].find('\n') == std::string::npos);  // one line
  // hostile text cannot break out of the quoted strings we build
  auto h = Argv("windows", "x'); Remove-Item C:\\ -Recurse; ('", "y\"; calc; $(evil) `x`");
  auto benign = Argv("windows", "AAA", "BBB");
  auto count = [](const std::string& s, char ch) { size_t k = 0; for (char c : s) if (c == ch) k++; return k; };
  CHECK(count(h[4], '\'') == count(benign[4], '\''));   // hostile text adds no single quote: it stays inside the string we wrote
  CHECK(count(h[4], '"') == count(benign[4], '"') && count(h[4], '$') == count(benign[4], '$'));
  CHECK(h[4].find("$(evil)") == std::string::npos && h[4].find('`') == std::string::npos);
  auto h2 = Argv("macos", "a\" & do shell script \"rm -rf /", "b\"");
  CHECK(h2[2].find("\" & do") == std::string::npos);
  size_t quotes = 0;
  for (char c : h2[2]) if (c == '"') quotes++;
  CHECK(quotes == 4);  // only the four quotes that we wrote ourselves
  // unknown systems have no notifier
  CHECK(Argv("plan9", "a", "b").empty() && Argv("", "a", "b").empty());
  std::printf("notify_test: %d checks passed\n", n);
}
