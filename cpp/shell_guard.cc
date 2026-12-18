// Banking shield, daily threat watch for the web engine, automatic installer update and installation repair.
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_version.h"
#include "include/wrapper/cef_closure_task.h"
#include "platform.h"
#include "safety.h"
#include "shell.h"
#include "sps_safety.h"
#include "update_check.h"

namespace fs = std::filesystem;


#ifndef SPS_UPDATE_BASE
#define SPS_UPDATE_BASE "https://github.com/spscompany-rikdev/sps-browser-uperaction/releases/latest/download/"
#endif
#ifndef SPS_PLATFORM_ID
#if defined(_WIN32) && (defined(_M_ARM64) || defined(__aarch64__))
#define SPS_PLATFORM_ID "windows-arm64"
#elif defined(_WIN64)
#define SPS_PLATFORM_ID "windows-x64"
#elif defined(_WIN32)
#define SPS_PLATFORM_ID "windows-x86"
#elif defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
#define SPS_PLATFORM_ID "macos-arm64"
#elif defined(__APPLE__)
#define SPS_PLATFORM_ID "macos-x64"
#elif defined(__aarch64__)
#define SPS_PLATFORM_ID "linux-arm64"
#else
#define SPS_PLATFORM_ID "linux-x64"
#endif
#endif

namespace sps {
namespace {
bool WebUrlOnly(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string HostLower(const std::string& u) {
  size_t i = u.find("://");
  if (i == std::string::npos) return "";
  i += 3;
  size_t e = u.find_first_of("/?#:", i);
  std::string h = u.substr(i, e == std::string::npos ? std::string::npos : e - i);
  for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return h;
}
std::string Unescape(std::string s) {
  const std::pair<const char*, const char*> m[] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&amp;", "&"}};
  for (const auto& p : m) { size_t at = 0; while ((at = s.find(p.first, at)) != std::string::npos) { s.replace(at, std::strlen(p.first), p.second); at += std::strlen(p.second); } }
  return s;
}
std::vector<int> Ver4(const std::string& v) {
  std::vector<int> r;
  std::stringstream ss(v); std::string t;
  while (std::getline(ss, t, '.')) r.push_back(static_cast<int>(std::strtol(t.c_str(), nullptr, 10)));
  while (r.size() < 4) r.push_back(0);
  return r;
}
bool VerLess(const std::string& a, const std::string& b) { return Ver4(a) < Ver4(b); }
std::string OurEngine() {
  return std::to_string(CHROME_VERSION_MAJOR) + "." + std::to_string(CHROME_VERSION_MINOR) + "." + std::to_string(CHROME_VERSION_BUILD) + "." + std::to_string(CHROME_VERSION_PATCH);
}
long long NowSec() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string SafeName(const std::string& s) { std::string o; for (char c : s) o.push_back(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ? c : '_'); return o.substr(0, 40); }
}  // namespace

// ================================================================ banking shield
bool Shell::IsBankingUrl(const std::string& url) {
  if (!WebUrlOnly(url) || !SettingBool("banking_shield")) return false;
  const std::string host = HostLower(url);
  if (host.empty()) return false;
  auto it = bank_cache_.find(host);
  if (it != bank_cache_.end()) return it->second;
  bool bank = CheckPage(url).financial;
  if (!bank) {   // the person's own list: one site per line or comma
    std::stringstream ss(SettingStr("banking_extra_hosts"));
    std::string h;
    while (std::getline(ss, h, '\n')) {
      std::stringstream s2(h); std::string x;
      while (std::getline(s2, x, ',')) {
        std::string t; for (char c : x) if (!std::isspace(static_cast<unsigned char>(c))) t.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        if (t.rfind("*.", 0) == 0) t = t.substr(2);
        if (!t.empty() && (host == t || (host.size() > t.size() && host.compare(host.size() - t.size() - 1, std::string::npos, "." + t) == 0))) bank = true;
      }
    }
  }
  if (bank_cache_.size() > 500) bank_cache_.clear();
  bank_cache_[host] = bank;
  return bank;
}

void Shell::BankingNote(const std::string& url) {   // once per site and run: tell the person what is switched on
  if (!IsBankingUrl(url)) return;
  const std::string host = HostLower(url);
  if (!bank_noted_.insert(host).second) return;
  Notice("Banking shield is on for " + host, "Extensions, AI page reading and certificate exceptions are blocked on this site. Check that the address is exactly your bank's.", false);
}

// ================================================================ daily threat watch (Chrome Releases feed)
void Shell::ThreatWatchRun(bool manual) {
  if (!manual && !SettingBool("threat_watch")) return;
  CefRefPtr<Shell> self(this);
  FetchText("https://chromereleases.googleblog.com/feeds/posts/default?max-results=15", 600u * 1024, [self, manual](bool good, const std::string& feed) {
    if (!good) { if (manual) self->Notice("Threat watch", "The security news could not be fetched. Try again later.", false); return; }
    const std::string ours = OurEngine();
    const bool known = CHROME_VERSION_MAJOR > 0;
    std::string fixed, title, date, cves;
    bool wild = false;
    size_t pos = 0;
    while (true) {
      const size_t a = feed.find("<entry", pos);
      if (a == std::string::npos) break;
      size_t b = feed.find("</entry>", a);
      if (b == std::string::npos) b = feed.size();
      const std::string e = feed.substr(a, b - a);
      pos = b;
      std::smatch tm;
      std::string t;
      if (std::regex_search(e, tm, std::regex("<title[^>]*>([^<]*)</title>"))) t = Unescape(tm[1]);
      if (t.find("Stable Channel Update for Desktop") == std::string::npos && t.find("Extended Stable") == std::string::npos) continue;
      std::smatch pm;
      const std::string d = std::regex_search(e, pm, std::regex("<published>(\\d{4}-\\d{2}-\\d{2})")) ? pm[1].str() : "";
      const std::string content = Unescape(e);
      const size_t w = content.find("in the wild");
      if (w == std::string::npos) continue;
      std::string best;
      static const std::regex ver_re("(\\d{2,3}\\.0\\.\\d{4}\\.\\d{1,3})");
      for (std::sregex_iterator it(content.begin(), content.end(), ver_re), end; it != end; ++it)
        if (best.empty() || VerLess(best, (*it)[1].str())) best = (*it)[1].str();
      std::string found;
      const std::string ctx = content.substr(w > 700 ? w - 700 : 0, w > 700 ? 700 + 12 : w + 12);
      static const std::regex cve_re("CVE-\\d{4}-\\d{4,7}");
      for (std::sregex_iterator it(ctx.begin(), ctx.end(), cve_re), end; it != end; ++it) { const std::string c = (*it)[0].str(); if (found.find(c) == std::string::npos) found += (found.empty() ? "" : ", ") + c; }
      if (best.empty()) continue;
      // only recent news counts: the date prefix yyyy-mm-dd is compared with today
      const long long now = NowSec();
      std::tm tmv{};
      if (d.size() == 10) { tmv.tm_year = std::stoi(d.substr(0, 4)) - 1900; tmv.tm_mon = std::stoi(d.substr(5, 2)) - 1; tmv.tm_mday = std::stoi(d.substr(8, 2)); tmv.tm_hour = 12; }
      const long long then = static_cast<long long>(std::mktime(&tmv));
      if (d.size() == 10 && now - then > 120LL * 86400) continue;
      if (fixed.empty() || VerLess(fixed, best)) { fixed = best; title = t; date = d; cves = found; wild = true; }
    }
    const bool exposed = known && wild && VerLess(ours, fixed);
    CefRefPtr<CefDictionaryValue> st = CefDictionaryValue::Create();
    st->SetDouble("checked", static_cast<double>(NowSec()));
    st->SetBool("exposed", exposed);
    st->SetString("engine", ours);
    st->SetString("fixed", fixed);
    st->SetString("cves", cves);
    st->SetString("date", date);
    st->SetString("title", title);
    st->SetBool("known", known);
    CefRefPtr<CefDictionaryValue> settings = self->store_.Dict("settings");
    CefRefPtr<CefValue> oldv = self->store_.Get("threat_auto");
    CefRefPtr<CefDictionaryValue> autod = oldv && oldv->GetType() == VTYPE_DICTIONARY ? oldv->GetDictionary()->Copy(false) : CefDictionaryValue::Create();
    CefRefPtr<CefListValue> actions = CefListValue::Create();
    const bool was_exposed = autod->GetSize() > 0;
    if (exposed && self->SettingBool("threat_auto_protect")) {
      // protective switches: only a few, only the risky ones, and every old value is remembered so they can be restored
      struct { const char* key; const char* what; } sw[] = {{"emergency_disable_wasm", "WebAssembly is switched off"}, {"extensions_allow_store", "new extensions from the store cannot be installed"}};
      for (const auto& s : sw) {
        if (!autod->HasKey(s.key)) autod->SetBool(s.key, s.key == std::string("extensions_allow_store") ? self->SettingBool(s.key) : self->SettingBool(s.key));
        settings->SetBool(s.key, std::string(s.key) == "extensions_allow_store" ? false : true);
        actions->SetString(actions->GetSize(), s.what);
      }
      actions->SetString(actions->GetSize(), "the script engine runs in a safer, slower mode after the next restart (no JIT)");
      CefRefPtr<CefValue> jv = CefValue::Create(); jv->SetBool(true); self->store_.Set("threat_jitless", jv);
    } else if (!exposed && autod->GetSize() > 0) {   // fixed (the engine was updated): give the switches back
      CefDictionaryValue::KeyList keys; autod->GetKeys(keys);
      for (const CefString& k : keys) settings->SetBool(k, autod->GetBool(k));
      autod->Clear();
      CefRefPtr<CefValue> jv = CefValue::Create(); jv->SetBool(false); self->store_.Set("threat_jitless", jv);
    }
    st->SetList("actions", actions);
    CefRefPtr<CefValue> av = CefValue::Create(); av->SetDictionary(autod); self->store_.Set("threat_auto", av);
    CefRefPtr<CefValue> sv = CefValue::Create(); sv->SetDictionary(st); self->store_.Set("threat_watch_state", sv);
    self->store_.Save();
    if (exposed && !was_exposed) {
      std::string what; for (size_t i = 0; i < actions->GetSize(); ++i) what += (what.empty() ? "" : "; ") + actions->GetString(i).ToString();
      self->EmitBar("threat", "perm", "Security alert: attackers are using a hole in Chrome-based browsers (" + (cves.empty() ? std::string("news of " + date) : cves) + "). For your safety SPS Browser switched off risky features until you update." + (what.empty() ? "" : " (" + what + ")"), {"Details", "OK"});
    } else if (manual) {
      self->Notice("Threat watch", exposed ? "An active attack is known and your engine is older than the fix. See the dashboard." : "No active attack on this engine version is known right now.", exposed);
    }
  });
  if (!manual) CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->ThreatWatchRun(false); }, CefRefPtr<Shell>(this)), 12LL * 3600 * 1000);
}

// ================================================================ automatic installer update, repair
void Shell::FetchInstaller(const std::string& url, const std::string& sha, long long size, const std::string& version, bool repair, bool install_now) {
#if defined(_WIN32)
  if (update_busy_) return;
  if (url.rfind("https://", 0) != 0 || url.size() < 12 || sha.size() != 64) { Notice("Update", "The update notice has no usable installer address.", true); return; }
  update_busy_ = true;
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<Shell> s, std::string url, std::string sha, long long size, std::string version, bool repair, bool install_now) {
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / "SPS_Browser_Update";
    fs::create_directories(dir, ec);
    const fs::path file = dir / ("SPS_Browser_Setup_" + SafeName(version) + ".exe");
    auto good = [&]() {
      if (!fs::is_regular_file(file, ec)) return false;
      if (size > 0 && static_cast<long long>(fs::file_size(file, ec)) != size) return false;
      char* h = sps_sha256_file(file.string().c_str());
      const std::string got = h ? h : "";
      sps_string_free(h);
      std::string want = sha; for (char& c : want) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return got == want;
    };
    bool ok = good();
    std::string why;
    if (!ok) {
      fs::remove(file, ec);
      std::string out;
      const int rc = platform::RunProcess({"curl.exe", "-L", "--fail", "--silent", "--show-error", "--proto", "=https", "--tlsv1.2", "--max-time", "1800", "-o", file.string(), url}, false, &out, 1850000);
      ok = rc == 0 && good();
      if (!ok) { why = rc == 0 ? "The file does not match the signed notice (size or checksum), so it was thrown away." : "The download failed. " + out.substr(0, 160); fs::remove(file, ec); }
    }
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, bool ok, std::string why, std::string path, std::string version, bool repair, bool install_now) {
      s->update_busy_ = false;
      if (!ok) { s->Notice(repair ? "Repair" : "Update", why, true); return; }
      CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
      d->SetString("path", path); d->SetString("version", version); d->SetBool("repair", repair);
      CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); s->store_.Set("update_ready", v); s->store_.Save();
      if (install_now) { s->LaunchReadyInstaller(); return; }
      s->EmitBar("updready", "perm", "SPS Browser " + version + " is ready. It installs by itself when you close the browser, or now.", {"Restart and update", "Later"});
    }, s, ok, why, file.string(), version, repair, install_now));
  }, CefRefPtr<Shell>(this), url, sha, size, version, repair, install_now));
#else
  // Linux and macOS: the package (tar.gz) is downloaded, checked against the signed notice (size, SHA-256) and against its own file list,
  // unpacked, and then ONLY the files that are missing or different are written into the installed folder (Rust: sps_apply_update).
  if (update_busy_) return;
  if (url.rfind("https://", 0) != 0 || url.size() < 12 || sha.size() != 64 || url.find(".tar.gz") == std::string::npos) { Notice(repair ? "Repair" : "Update", "The update notice has no usable package address.", true); return; }
  update_busy_ = true;
  const std::string app_dir = platform::ExeDir();
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<Shell> s, std::string url, std::string sha, long long size, std::string version, bool repair, std::string app_dir) {
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / ("SPS_Browser_Update_" + SafeName(version));
    fs::remove_all(dir, ec);
    fs::create_directories(dir / "x", ec);
    const fs::path file = dir / "package.tar.gz";
    std::string why, summary;
    bool ok = false;
    for (;;) {
      std::string out;
      int rc = platform::RunProcess({"curl", "-L", "--fail", "--silent", "--show-error", "--proto", "=https", "--tlsv1.2", "--max-time", "1800", "-o", file.string(), url}, false, &out, 1850000);
      if (rc != 0) { why = "The download failed. " + out.substr(0, 160); break; }
      if (size > 0 && static_cast<long long>(fs::file_size(file, ec)) != size) { why = "The downloaded file has the wrong size, so it was thrown away."; break; }
      char* h = sps_sha256_file(file.string().c_str());
      std::string got = h ? h : "";
      sps_string_free(h);
      std::string want = sha; for (char& c : want) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (got != want) { why = "The downloaded file does not match the signed notice, so it was thrown away."; break; }
      rc = platform::RunProcess({"tar", "-xzf", file.string(), "-C", (dir / "x").string()}, false, &out, 300000);
      if (rc != 0) { why = "The package could not be unpacked."; break; }
      fs::path root;
      for (auto& e : fs::directory_iterator(dir / "x", ec)) if (e.is_directory(ec)) { root = e.path(); break; }
      if (root.empty()) { why = "The package is empty."; break; }
      std::ofstream probe(fs::path(app_dir) / ".sps-write-test");
      if (!probe) { why = "SPS Browser is installed in a folder that you cannot write to, so it cannot update itself there. Download the new package from the project page."; break; }
      probe.close(); fs::remove(fs::path(app_dir) / ".sps-write-test", ec);
      char* r = sps_apply_update(root.string().c_str(), app_dir.c_str());
      const std::string res = r ? r : "";
      sps_string_free(r);
      CefRefPtr<CefValue> rv = CefParseJSON(res, JSON_PARSER_RFC);
      if (!rv || rv->GetType() != VTYPE_DICTIONARY || !rv->GetDictionary()->GetBool("ok")) { why = rv && rv->GetType() == VTYPE_DICTIONARY ? rv->GetDictionary()->GetString("error").ToString() : "The update could not be applied."; break; }
      CefRefPtr<CefDictionaryValue> d = rv->GetDictionary()->GetDictionary("result");
      if (d && d->GetList("failed") && d->GetList("failed")->GetSize() > 0) { why = "Some files could not be written: " + d->GetList("failed")->GetString(0).ToString(); break; }
      summary = d ? std::to_string(d->GetInt("copied")) + " file(s) updated, " + std::to_string(d->GetInt("skipped")) + " already correct, " + std::to_string(d->GetInt("removed")) + " old file(s) removed" : "done";
      ok = true;
      break;
    }
    fs::remove_all(dir, ec);
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> sh, bool ok, std::string why, std::string summary, std::string version, bool repair) {
      sh->update_busy_ = false;
      if (!ok) { sh->Notice(repair ? "Repair" : "Update", why, true); return; }
      sh->EmitBar("updready", "perm", repair ? "Repair done (" + summary + "). Restart to use the repaired files." : "SPS Browser " + version + " is installed (" + summary + "). Restart to use it.", {"Restart now", "Later"});
    }, s, ok, why, summary, version, repair));
  }, CefRefPtr<Shell>(this), url, sha, size, version, repair, app_dir));
  (void)install_now;
#endif
}

std::string Shell::UpdateNoticeUrl(bool beta) {
  return std::string(SPS_UPDATE_BASE) + (beta ? "SPS_UPDATE_BETA_" : "SPS_UPDATE_") + SPS_PLATFORM_ID + ".txt";
}

void Shell::RestartBrowser() {
  const std::string exe = platform::SelfExePath();
  if (exe.empty() || !platform::StartDetached(platform::RestartCommand(exe))) { Notice("Restart", "Close SPS Browser and open it again to use the new files.", false); return; }
  CefPostDelayedTask(TID_UI, base::BindOnce([]() { for (Shell* sh : Shell::ShellsOpen()) sh->CloseWindowNow(); }), 200);
}

bool Shell::IsVersionNewer(const std::string& candidate, const std::string& current) {
  auto parse = [](const std::string& raw, int out[4]) {
    for (int i = 0; i < 4; ++i) out[i] = 0;
    size_t a = 0, b = raw.size();
    while (a < b && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(raw[b - 1]))) --b;
    if (a < b && (raw[a] == 'v' || raw[a] == 'V')) ++a;
    if (a >= b) return false;
    std::string part;
    int idx = 0;
    for (size_t i = a; i <= b; ++i) {
      const bool end = (i == b || raw[i] == '.');
      if (!end) {
        if (!std::isdigit(static_cast<unsigned char>(raw[i])) || part.size() >= 6) return false;
        part.push_back(raw[i]);
      } else {
        if (part.empty() || idx >= 4) return false;
        out[idx++] = std::stoi(part);
        part.clear();
      }
    }
    return idx >= 2;
  };
  int cv[4], av[4];
  if (!parse(candidate, cv) || !parse(current, av)) return false;
  for (int i = 0; i < 4; ++i) {
    if (cv[i] != av[i]) return cv[i] > av[i];
  }
  return false;
}

void Shell::ClearStaleUpdates() {
  bool dirty = false;
  std::error_code ec;
  if (CefRefPtr<CefValue> u = store_.Get("update"); u && u->GetType() == VTYPE_DICTIONARY) {
    const std::string uver = u->GetDictionary()->GetString("version").ToString();
    if (!IsVersionNewer(uver, app_version_)) {
      store_.Set("update", CefValue::Create());
      dirty = true;
    }
  }
  if (CefRefPtr<CefValue> r = store_.Get("update_ready"); r && r->GetType() == VTYPE_DICTIONARY) {
    const bool repair = r->GetDictionary()->GetBool("repair");
    const std::string rver = r->GetDictionary()->GetString("version").ToString();
    const std::string rpath = r->GetDictionary()->GetString("path").ToString();
    if (!repair && !IsVersionNewer(rver, app_version_)) {
      if (!rpath.empty()) fs::remove(rpath, ec);
      store_.Set("update_ready", CefValue::Create());
      dirty = true;
    }
  }
  if (dirty) store_.Save();
}

// starts the downloaded installer silently and closes the browser cleanly so files can be replaced and restarted
bool Shell::LaunchReadyInstaller(bool close_browser) {
  CefRefPtr<CefValue> v = store_.Get("update_ready");
  if (!v || v->GetType() != VTYPE_DICTIONARY) return false;
  const std::string path = v->GetDictionary()->GetString("path").ToString();
  const std::string version = v->GetDictionary()->GetString("version").ToString();
  const bool repair = v->GetDictionary()->GetBool("repair");
  std::error_code ec;
  if (!repair && !IsVersionNewer(version, app_version_)) {
    if (!path.empty()) fs::remove(path, ec);
    store_.Set("update_ready", CefValue::Create());
    store_.Save();
    ClearStaleUpdates();
    return false;
  }
  if (!fs::is_regular_file(path, ec)) {
    store_.Set("update_ready", CefValue::Create());
    store_.Save();
    Notice("Update", "The downloaded installer is gone. It will be downloaded again.", true);
    return false;
  }
  std::vector<std::string> argv = {path, "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/CLOSEAPPLICATIONS", "/RESTARTAPPLICATIONS"};
  if (repair) argv.push_back("/REPAIR");
  if (!platform::StartDetached(argv)) {
    Notice("Update", "The installer could not be started. It is in the folder that opens now; double-click it.", true);
    platform::ShowInFolder(path);
    return false;
  }
  store_.Set("update_ready", CefValue::Create());
  store_.Save();
  for (Shell* sh : Shell::ShellsOpen()) {
    sh->quit_install_done_ = true;
    sh->close_confirmed_ = true;
  }
  if (close_browser) {
    CefPostDelayedTask(TID_UI, base::BindOnce([]() {
      for (Shell* sh : Shell::ShellsOpen()) sh->CloseWindowNow();
    }), 200);
  }
  return true;
}

void Shell::InstallReadyUpdateOnQuit() {
  if (quit_install_done_) return;
  quit_install_done_ = true;
  ClearStaleUpdates();
  CefRefPtr<CefValue> v = store_.Get("update_ready");
  if (v && v->GetType() == VTYPE_DICTIONARY && SettingBool("auto_update_install")) LaunchReadyInstaller(false);
}

bool Shell::HandleGuardCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  if (cmd == "threatWatchRun") { ThreatWatchRun(true); return ok("{\"ok\":true}"); }
  if (cmd == "threatWatchStatus") {
    CefRefPtr<CefValue> v = store_.Get("threat_watch_state");
    return ok(v ? CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString() : "{}");
  }
  if (cmd == "updateInstallNow") {
    ClearStaleUpdates();
    CefRefPtr<CefValue> r = store_.Get("update_ready");
    if (r && r->GetType() == VTYPE_DICTIONARY) return ok(std::string("{\"ok\":") + (LaunchReadyInstaller(true) ? "true" : "false") + "}");
    CefRefPtr<CefValue> u = store_.Get("update");
    if (!u || u->GetType() != VTYPE_DICTIONARY || !u->GetDictionary()->GetBool("ok")) return ok("{\"ok\":false,\"message\":\"No update is waiting. Use Check for updates first.\"}");
    CefRefPtr<CefDictionaryValue> d = u->GetDictionary();
    FetchInstaller(d->GetString("url"), d->GetString("sha256"), static_cast<long long>(d->GetDouble("size")), d->GetString("version"), false, true);
    return ok("{\"ok\":true,\"message\":\"Downloading the update. It installs as soon as it is checked.\"}");
  }
  if (cmd == "repairCheck") {
    const std::string dir = platform::ExeDir();
    CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, std::string dir) {
      std::ifstream f(dir + "/files.manifest", std::ios::binary);
      if (!f) { cb->Success("{\"ok\":false,\"message\":\"This build has no file list (files.manifest), so the check cannot compare files.\"}"); return; }
      std::stringstream ss; ss << f.rdbuf();
      char* r = sps_verify_manifest(dir.c_str(), ss.str().c_str());
      const std::string j = r ? r : "{}";
      sps_string_free(r);
      cb->Success("{\"ok\":true,\"result\":" + j + "}");
    }, cb, dir));
    return true;
  }
  if (cmd == "repairRun") {   // the newest signed installer, started silently in repair mode: it puts back every missing or different file
#if defined(_WIN32)
    CefRefPtr<Shell> self(this);
    CheckForUpdates(UpdateNoticeUrl(false), "0.0.0", [self, cb](const std::string& json) {
      CefRefPtr<CefValue> v = CefParseJSON(json, JSON_PARSER_RFC);
      if (!v || v->GetType() != VTYPE_DICTIONARY || !v->GetDictionary()->GetBool("ok")) { cb->Success("{\"ok\":false,\"message\":\"The signed installer address could not be fetched. Check the internet connection.\"}"); return; }
      CefRefPtr<CefDictionaryValue> d = v->GetDictionary();
      self->FetchInstaller(d->GetString("url"), d->GetString("sha256"), static_cast<long long>(d->GetDouble("size")), d->GetString("version"), true, true);
      cb->Success("{\"ok\":true,\"message\":\"Downloading the repair package. Windows: the installer then closes SPS Browser and starts it again repaired. Linux and macOS: only missing or different files are written, then you restart.\"}");
    });
    return true;
#else
    return ok("{\"ok\":false}");
#endif
  }
  (void)m;
  return false;
}

}  // namespace sps
