#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif

#include "../sandbox.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
namespace fs = std::filesystem;
static void SetEnv(const char* k, const char* v) {   // setenv exists only on POSIX; Windows has _putenv_s
#ifdef _WIN32
  _putenv_s(k, v);
#else
  setenv(k, v, 1);
#endif
}

int main() {
  using namespace sps::sandbox;
  // options: level decides, explicit toggle wins
  Options o = LoadOptions("{\"settings\":{\"sandbox_level\":\"standard\"}}", "/opt/sps", "/home/u/.sps", "/home/u/Downloads", "/home/u");
  CHECK(o.level == "standard" && !o.scrub_env && !o.bwrap);
  o = LoadOptions("{\"settings\":{\"sandbox_level\":\"standard\",\"sandbox_scrub_env\":true}}", "/opt/sps", "/d", "/dl", "/h");
  CHECK(o.scrub_env);
  o = LoadOptions("{}", "/a", "/b", "/c", "/d");
  CHECK(o.level == "high" && o.scrub_env && o.bwrap && o.file_monitor);
  o = LoadOptions("{\"settings\":{\"sandbox_level\":\"evil\"}}", "/a", "/b", "/c", "/d");
  CHECK(o.level == "high");
  CHECK(ParseJsonStrings("[\"a\",\"b\\\"c\",\"d\\\\e\"]") == (std::vector<std::string>{"a", "b\"c", "d\\e"}));
  // env scrub
  SetEnv("MY_SECRET_TOKEN", "x");
  SetEnv("AWS_ACCESS_KEY_ID", "x");
  SetEnv("HARMLESS", "y");
  auto gone = ScrubEnvironment();
  CHECK(!std::getenv("MY_SECRET_TOKEN") && !std::getenv("AWS_ACCESS_KEY_ID") && std::getenv("HARMLESS") && gone.size() >= 2);
  // file monitor: only a NEW program file is reported
  // Must sit outside /tmp (and Windows TEMP), which safe_prefixes() ignores by design.
  // Use passwd db on POSIX instead of getenv("HOME") to avoid path-injection taint.
#ifdef _WIN32
  const fs::path root = fs::current_path() / "sps_sbx_test";
#else
  struct passwd* pw = getpwuid(getuid());
  const fs::path base = (pw && pw->pw_dir && *pw->pw_dir) ? fs::path(pw->pw_dir) : fs::current_path();
  const fs::path root = base / "sps_sbx_test";
#endif
  fs::remove_all(root);
  fs::create_directories(root / "Downloads");
  Options mo = LoadOptions("{}", "/opt/sps", (root / "data").string(), (root / "Downloads").string(), (root / "home").string());
  { std::ofstream(root / "Downloads" / "old.sh") << "echo"; }
  FileMonitor m;
  m.SetWatched({(root / "Downloads").string()});
  m.Start(mo, [](const FileEvent&) {}, 100000);
  m.Stop();
  { std::ofstream(root / "Downloads" / "new.sh") << "echo"; std::ofstream(root / "Downloads" / "pic.png") << "x"; }
  auto ev = m.ScanOnce();
  CHECK(ev.size() == 1 && ev[0].path.find("new.sh") != std::string::npos);
  CHECK(m.ScanOnce().empty());
  CHECK(StatusJson(mo, EnterResult{}).find("\"level\":\"high\"") != std::string::npos);
  fs::remove_all(root);
  std::puts(failures ? "FAILED" : "OK");
    {  // start-up guard: a start that never finished switches the next one to safe mode, a finished one does not
    const std::string d = (fs::temp_directory_path() / "sps_startup_guard_test").generic_string();
    std::error_code ec; fs::remove_all(d, ec);
    CHECK(!StartupBegin(d));            // first start
    StartupDone(d);
    CHECK(!StartupBegin(d));            // the first one finished: normal
    CHECK(!StartupBegin(d));            // this one did not finish: stage 1 (reduced layers) ...
    CHECK(CurrentStage() == 1 && StartupStage(d) == 1);
    CHECK(StartupBegin(d));             // ... which did not finish either: stage 2 = safe mode
    CHECK(fs::exists(d + "/startup_stage.txt"));
    StartupDone(d);
    CHECK(StartupBegin(d));             // it stays until startup_stage.txt is deleted
    fs::remove(d + "/startup_stage.txt", ec); StartupDone(d);
    CHECK(!StartupBegin(d));
    CHECK(!SafeModeResult(d).notes.empty());
    fs::remove_all(d, ec);
  }
  return failures ? 1 : 0;
}
