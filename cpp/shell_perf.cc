// Performance, recovery and housekeeping of the shell: tab sleep and energy saver, hang / lag / crash recovery, session auto-save, history retention,
// automatic folder sync, wake lock, task manager data, picture-in-picture, DevTools look, the error log and local usage counters.
// One cheap tick (every 2 seconds) drives everything; each part reads its setting live.
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cctype>
#include <set>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "platform.h"
#include "safety.h"
#include "shell.h"

namespace sps {
namespace fs = std::filesystem;
namespace {
long long Now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
long long UnixSeconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
[[maybe_unused]] std::string StrOf(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
std::string Json(CefRefPtr<CefDictionaryValue> d) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
bool IsWebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string HostOf(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  size_t b = u.find_first_of("/?#", a + 3);
  std::string h = u.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
  size_t at = h.rfind('@'); if (at != std::string::npos) h = h.substr(at + 1);
  size_t c = h.rfind(':'); if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return h;
}
std::string LowerOf(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
// A reply sink for work the shell starts by itself (the answer is not needed).
class QuietCallback : public CefMessageRouterBrowserSide::Callback {
 public:
  void Success(const CefString&) override {}
  void Success(const void*, size_t) override {}
  void Failure(int, const CefString&) override {}
  IMPLEMENT_REFCOUNTING(QuietCallback);
};
}  // namespace

// ---------------------------------------------------------------- error log
// error_log.txt in the data directory: one line per event, 512 KB at most, then the old file becomes error_log.1.txt.
void Shell::LogError(const std::string& what) {
  std::error_code ec;
  const std::string path = data_dir_ + "/error_log.txt";
  if (fs::exists(path, ec) && fs::file_size(path, ec) > 512 * 1024) { fs::remove(data_dir_ + "/error_log.1.txt", ec); fs::rename(path, data_dir_ + "/error_log.1.txt", ec); }
  char stamp[40] = "";
  const std::time_t t = static_cast<std::time_t>(UnixSeconds());
  std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  std::string clean;
  for (unsigned char c : what) clean.push_back(c < 32 ? ' ' : static_cast<char>(c));
  std::ofstream(path, std::ios::app | std::ios::binary) << stamp << "  " << clean.substr(0, 600) << "\n";
}

// ---------------------------------------------------------------- start / stop
void Shell::PerfInit() {
  std::error_code ec;
  const std::string flag = data_dir_ + "/running.flag";
  crashed_last_run_ = fs::exists(flag, ec);   // the flag is removed on a clean exit: if it is still there, the last run did not end normally
  if (crashed_last_run_) LogError("The browser did not close normally last time.");
  std::ofstream(flag) << UnixSeconds();
  if (SettingBool("send_usage_stats")) {   // local counters only: nothing is ever sent anywhere
    CefRefPtr<CefDictionaryValue> u = store_.Dict("usage_stats");
    u->SetInt("sessions", (u->HasKey("sessions") ? u->GetInt("sessions") : 0) + 1);
    store_.Save();
  }
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->PerfTick(); }, CefRefPtr<Shell>(this)), 2000);
}
void Shell::PerfShutdown() {
  std::error_code ec;
  fs::remove(data_dir_ + "/running.flag", ec);
  if (wake_on_) { platform::SetWakeLock(false); wake_on_ = false; }
}
void Shell::SaveSessionNow() {
  CefRefPtr<CefListValue> sess = CefListValue::Create();
  std::string key;
  for (auto& t : tabs_) if (!t.priv && IsWebUrl(t.url)) { sess->SetString(sess->GetSize(), t.url); key += t.url + "\n"; }
  if (key == last_session_ || sess->GetSize() == 0) return;
  last_session_ = key;
  CefRefPtr<CefValue> sv = CefValue::Create();
  sv->SetList(sess);
  store_.Set("session", sv);
}

// ---------------------------------------------------------------- crash recovery
void Shell::OnTabCrashed(CefRefPtr<CefBrowser> b, int status, const std::string& why) {
  Tab* t = ByBrowser(b);
  if (!t) return;
  LogError("Tab crashed (" + std::to_string(status) + (why.empty() ? "" : ", " + why) + "): " + (t->priv ? "private tab" : t->url));
  const long long now = Now();
  if (now - t->last_crash_ms > 15000) t->crash_count = 0;
  t->last_crash_ms = now;
  ++t->crash_count;
  if (t->crash_count >= 3 || (!t->internal.empty() && t->crash_count >= 2)) {
    LogError("Stopped auto-reloading crashing tab after " + std::to_string(t->crash_count) + " crashes.");
    Notice("Tab stopped responding", "Auto-reload was paused because this tab crashed repeatedly.", true);
    return;
  }
  if (!SettingBool("auto_recover_crashed_tabs") && !SettingBool("tab_restore_on_crash")) return;
  const int id = t->id;
  frozen_.erase(id);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tab_id) {
    Tab* x = s->ById(tab_id);
    if (!x || !x->view) return;
    if (auto br = x->view->GetBrowser()) br->Reload();
    s->Notice("A tab crashed and was restored", "The page was reloaded. Details are in the error log (sps://tasks).", false);
  }, CefRefPtr<Shell>(this), id), 800);
}

// ---------------------------------------------------------------- the tick
// ---------------------------------------------------------------- memory watchdog
// Every 15 s the memory of the browser and everything it started (pages, GPU process, the local AI engine) is looked at.  When it stays over the
// limit for about 45 s (or the whole computer is nearly out of memory), the AI engine is stopped first; if that is not enough, the browser restarts
// itself: same profile, same tabs (private tabs cannot be saved).  Never while a download runs, never in the first 3 minutes, at most every 10 minutes.
void Shell::MemoryWatchdog() {
  if (sibling_ || app_mode_ || !SettingBool("memory_watchdog")) return;
  static const long long t0 = Now();
  const long long now = Now();
  if (now - wd_last_ms_ < 15000) return;
  wd_last_ms_ = now;
  const int used = platform::ProcessMemoryMb(), total = platform::TotalRamMb(), avail = platform::AvailRamMb();
  if (used <= 0 || total <= 0) return;
  int limit = static_cast<int>(SettingNum("memory_watchdog_limit_mb"));
  if (limit <= 0) limit = std::max(1500, total * 6 / 10);
  const bool starving = avail > 0 && avail < std::max(400, total / 14) && used > total / 5;
  if (used <= limit && !starving) { wd_bad_ = 0; return; }
  if (++wd_bad_ < 3 || now - t0 < 180000) return;
  for (const Dl& d : downloads_) if (d.state == "progress" || d.state == "paused") return;   // wait until the download is finished
  if (AiEngineRunning()) {   // stage 1: the AI engine is usually the big one; the next start picks a smaller setup
    AiShutdown();
    store_.Dict("ai")->SetBool("pressure", true);
    store_.Save();
    LogError("Memory watchdog: " + std::to_string(used) + " MB in use (limit " + std::to_string(limit) + " MB); the AI engine was stopped.");
    Notice("Memory", "The AI engine was using a lot of memory, so it was stopped to keep your computer fast. It starts again when you ask the AI something, with a smaller setup.", false);
    wd_bad_ = 0;
    return;
  }
  const long long wall = UnixSeconds();
  CefRefPtr<CefValue> lv = store_.Get("watchdog_last");
  if (lv && lv->GetType() == VTYPE_DOUBLE && wall - static_cast<long long>(lv->GetDouble()) < 600) return;
  WatchdogRestart(std::to_string(used) + " MB in use (limit " + std::to_string(limit) + " MB, " + std::to_string(avail) + " MB free)");
}
void Shell::WatchdogRestart(const std::string& why) {
  LogError("Memory watchdog restart: " + why);
  last_session_.clear();
  SaveSessionNow();
  CefRefPtr<CefValue> t = CefValue::Create(); t->SetBool(true); store_.Set("watchdog_restart", t);
  CefRefPtr<CefValue> w = CefValue::Create(); w->SetDouble(static_cast<double>(UnixSeconds())); store_.Set("watchdog_last", w);
  store_.Save();
  Notice("Restarting", "SPS Browser is using a lot of memory. It restarts now and brings your tabs back (private tabs are not restored).", false);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->RestartBrowser(); }, CefRefPtr<Shell>(this)), 1500);
}

void Shell::PerfTick() {
  if (gone_) return;
  const long long now = Now();
  MemoryWatchdog();
  Tab* act = ById(active_);
  // session auto-save
  if (SettingBool("session_auto_save")) SaveSessionNow();
  // energy saver: background tabs are frozen (no timers or scripts run), the front tab is thawed; sounds are never frozen
  const bool game = SettingBool("game_mode") && platform::FullscreenAppRunning();   // a full-screen game: background tabs freeze like in energy saver
  if (game != game_mode_on_) { game_mode_on_ = game; if (game) Notice("Game mode", "A full-screen game is running, so background tabs are frozen to give it the processor.", false); }
  const bool energy = SettingBool("energy_saver") || game_mode_on_;
  std::set<int> live;
  for (auto& t : tabs_) live.insert(t.id);
  for (auto it = frozen_.begin(); it != frozen_.end();) { if (!live.count(*it)) it = frozen_.erase(it); else ++it; }
  for (auto& t : tabs_) {
    if (!t.view || t.sleeping || !t.internal.empty()) continue;
    const bool want = energy && t.id != active_ && !t.audible && IsWebUrl(t.url);
    const bool is = frozen_.count(t.id) > 0;
    if (want == is) continue;
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    p->SetString("state", want ? "frozen" : "active");
    DevCall(&t, "Page.setWebLifecycleState", p, [](bool, const std::string&) {});
    if (want) frozen_.insert(t.id); else frozen_.erase(t.id);
  }
  // hang and lag watchdog on the tab in front: a tiny script is sent and must come back in time
  const int hang_s = std::max(5, std::min(600, static_cast<int>(SettingNum("hang_timeout_seconds"))));
  if (act && act->view && !act->loading && !act->sleeping && act->internal.empty() && IsWebUrl(act->url)) {
    if (ping_pending_) {
      if (ping_tab_ != act->id) { ping_pending_ = false; }
      else if (now - ping_sent_ms_ > static_cast<long long>(hang_s) * 1000) {
        ping_pending_ = false;
        LogError("Page did not answer for " + std::to_string(hang_s) + " seconds: " + (act->priv ? "private tab" : act->url));
        static int s_last_reload_tab = 0;
        static long long s_last_reload_ms = 0;
        const bool can_reload = (act->id != s_last_reload_tab) || (now - s_last_reload_ms > 60000);
        if (SettingBool("auto_restart_on_hang") && can_reload && act->url.rfind("chrome-error://", 0) != 0 && act->url.rfind("data:", 0) != 0) {
          s_last_reload_tab = act->id; s_last_reload_ms = now;
          if (auto br = act->view->GetBrowser()) br->ReloadIgnoreCache();
          Notice("A page stopped responding", "It was reloaded.", false);
        }
      }
    } else if (!frozen_.count(act->id)) {
      ping_pending_ = true; ping_tab_ = act->id; ping_sent_ms_ = now;
      const int id = act->id;
      Evaluate(act, "1", [this, id, now](bool good, const std::string&) {
        if (gone_ || !ping_pending_ || ping_tab_ != id) return;
        ping_pending_ = false;
        const long long rtt = Now() - now;
        lag_strikes_ = good && rtt > 6000 ? lag_strikes_ + 1 : 0;
        if (lag_strikes_ >= 3) {   // three slow answers in a row
          lag_strikes_ = 0;
          LogError("Page is very slow (answer took " + std::to_string(rtt) + " ms).");
          Tab* x = ById(id);
          static int s_lag_reload_tab = 0;
          static long long s_lag_reload_ms = 0;
          const long long lnow = Now();
          const bool lag_ok = x && ((x->id != s_lag_reload_tab) || (lnow - s_lag_reload_ms > 60000));
          if (SettingBool("auto_restart_on_lag") && lag_ok && x->view && x->url.rfind("chrome-error://", 0) != 0 && x->url.rfind("data:", 0) != 0) {
            s_lag_reload_tab = x->id; s_lag_reload_ms = lnow;
            if (auto br = x->view->GetBrowser()) br->ReloadIgnoreCache();
            Notice("A page was very slow", "It was reloaded.", false);
          }
        }
      });
    }
  } else { ping_pending_ = false; }
  if (hsts_dirty_) { hsts_dirty_ = false; store_.Save(); }   // remembered HSTS hosts survive a restart
  // wake lock
  const bool wake = SettingBool("wake_lock");
  if (wake != wake_on_) { platform::SetWakeLock(wake); wake_on_ = wake; }
  // work list hint
  if (act && !SettingBool("is_work_profile") && !act->priv && IsWebUrl(act->url)) {
    const std::string host = LowerOf(HostOf(act->url));
    if (host != work_notice_host_) {
      work_notice_host_ = host;
      CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
      if (st->HasKey("work_domains") && st->GetType("work_domains") == VTYPE_LIST) {
        CefRefPtr<CefListValue> l = st->GetList("work_domains");
        for (size_t i = 0; i < l->GetSize(); ++i) {
          const std::string d = LowerOf(l->GetType(i) == VTYPE_STRING ? l->GetString(i).ToString() : "");
          if (!d.empty() && (host == d || (host.size() > d.size() && host.compare(host.size() - d.size() - 1, d.size() + 1, "." + d) == 0))) { Notice("Work site", host + " is on your work list. Use your work profile for it.", false); break; }
        }
      }
    }
  }
  // once a minute: history retention, usage counters, automatic folder sync
  if (now - perf_minute_ >= 60000) {
    perf_minute_ = now;
    const int days = static_cast<int>(SettingNum("history_retention_days"));
    if (days > 0) {
      CefRefPtr<CefValue> v = store_.Get("history");
      if (v && v->GetType() == VTYPE_LIST) {
        CefRefPtr<CefListValue> l = v->GetList(), keep = CefListValue::Create();
        const double limit = static_cast<double>(UnixSeconds()) - days * 86400.0;
        for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_DICTIONARY && (!l->GetDictionary(i)->HasKey("ts") || l->GetDictionary(i)->GetDouble("ts") >= limit)) keep->SetDictionary(keep->GetSize(), l->GetDictionary(i)->Copy(false));
        if (keep->GetSize() != l->GetSize()) { CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(keep); store_.Set("history", nv); }
      }
    }
    if (SettingBool("send_usage_stats")) {
      CefRefPtr<CefDictionaryValue> u = store_.Dict("usage_stats");
      u->SetInt("active_minutes", (u->HasKey("active_minutes") ? u->GetInt("active_minutes") : 0) + 1);
      store_.Save();
    }
    const int every = std::max(1, static_cast<int>(SettingNum("local_sync_interval_min")));
    if (SettingBool("local_sync_enabled") && SettingBool("sync_auto") && SettingStr("sync_mode") == "folder" && !sync_pass_.empty() && now - last_sync_ms_ >= static_cast<long long>(every) * 60000) {
      last_sync_ms_ = now;   // the passphrase was typed once this session (Settings > Sync); it stays in memory only
      CefRefPtr<CefDictionaryValue> m = CefDictionaryValue::Create();
      m->SetString("passphrase", sync_pass_);
      HandleToolsCommand("syncUpload", m, new QuietCallback(), act);
    }
  }
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->PerfTick(); }, CefRefPtr<Shell>(this)), 2000);
}

// ---------------------------------------------------------------- DevTools look (theme and dock) before the window opens
void Shell::ApplyDevToolsLook(CefRefPtr<CefBrowser> b) {
  if (!b) return;
  CefRefPtr<CefRequestContext> rc = b->GetHost()->GetRequestContext();
  if (!rc) return;
  CefRefPtr<CefDictionaryValue> prefs = CefDictionaryValue::Create();
  if (CefRefPtr<CefValue> cur = rc->GetPreference("devtools.preferences")) if (cur->GetType() == VTYPE_DICTIONARY) prefs = cur->GetDictionary()->Copy(false);
  std::string theme = LowerOf(SettingStr("devtools_theme")), dock = LowerOf(SettingStr("devtools_dock"));
  theme = theme == "dark" ? "dark" : theme == "light" ? "default" : "systemPreferred";
  dock = "undocked";
  prefs->SetString("uiTheme", "\"" + theme + "\"");
  prefs->SetString("currentDockState", "\"" + dock + "\"");
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(prefs);
  CefString err;
  if (rc->CanSetPreference("devtools.preferences")) rc->SetPreference("devtools.preferences", v, err);   // the engine may refuse this key in a windowed DevTools; then DevTools keeps its own look
}

// ---------------------------------------------------------------- commands: task manager, picture-in-picture, error log, clipboard limits
bool Shell::HandlePerfCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& j) { cb->Success(j); return true; };
  if (cmd == "taskList") {
    if (!SettingBool("task_manager_enabled")) return ok("{\"disabled\":true}");
    CefRefPtr<CefDictionaryValue> root = CefDictionaryValue::Create();
    CefRefPtr<CefListValue> list = CefListValue::Create();
    for (auto& t : tabs_) {
      CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
      e->SetInt("id", t.id);
      e->SetString("title", t.priv ? "Private tab" : t.title);
      e->SetString("url", t.priv ? "" : t.url);
      e->SetString("state", t.sleeping ? "sleeping" : frozen_.count(t.id) ? "frozen" : t.id == active_ ? "active" : "background");
      e->SetBool("audible", t.audible);
      e->SetBool("priv", t.priv);
      e->SetBool("pinned", t.pinned);
      e->SetBool("internal", !t.internal.empty());
      list->SetDictionary(list->GetSize(), e);
    }
    root->SetList("tabs", list);
    root->SetInt("memoryMb", platform::ProcessMemoryMb());
    root->SetBool("monitor", SettingBool("performance_monitor"));
    root->SetBool("energy", SettingBool("energy_saver"));
    root->SetBool("wake", wake_on_);
    return ok(Json(root));
  }
  if (cmd == "taskSleep" || cmd == "taskClose" || cmd == "taskWake") {
    if (!SettingBool("task_manager_enabled")) return ok("{\"ok\":false}");
    const int id = m->HasKey("id") && m->GetType("id") == VTYPE_INT ? m->GetInt("id") : 0;
    Tab* t = ById(id);
    if (!t) return ok("{\"ok\":false}");
    if (cmd == "taskClose") { RequestCloseTab(id); return ok("{\"ok\":true}"); }
    if (cmd == "taskWake") { ActivateTab(id); return ok("{\"ok\":true}"); }
    if (id == active_ || t->sleeping || !t->view || !t->internal.empty() || !IsWebUrl(t->url)) return ok("{\"ok\":false,\"message\":\"Only background web tabs can sleep.\"}");
    DetachAndClose(t->view);
    t->view = nullptr;
    t->sleeping = true;
    frozen_.erase(id);
    PushState();
    return ok("{\"ok\":true}");
  }
  if (cmd == "errorLog") {
    const std::string path = data_dir_ + "/error_log.txt";
    if (m->HasKey("open") && m->GetType("open") == VTYPE_BOOL && m->GetBool("open")) { std::ofstream(path, std::ios::app); platform::OpenPath(path); return ok("{\"ok\":true}"); }
    if (m->HasKey("clear") && m->GetType("clear") == VTYPE_BOOL && m->GetBool("clear")) { std::error_code ec; fs::remove(path, ec); fs::remove(data_dir_ + "/error_log.1.txt", ec); return ok("{\"text\":\"\"}"); }
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str();
    if (text.size() > 20000) text = text.substr(text.size() - 20000);
    return ok("{\"text\":" + JsonEscape(text) + ",\"path\":" + JsonEscape(path) + "}");
  }
  if (cmd == "pip") {
    Tab* t = ById(active_);
    if (!SettingBool("enable_pip")) { Notice("Picture-in-picture is off", "Turn it on in Settings > Tools.", true); return ok("{}"); }
    if (!t || !t->view || !IsWebUrl(t->url)) { Notice("Open a page with a video first", "", true); return ok("{}"); }
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    p->SetString("expression", "(async()=>{const v=[...document.querySelectorAll('video')].filter(x=>x.readyState>0).sort((a,b)=>(b.clientWidth*b.clientHeight)-(a.clientWidth*a.clientHeight))[0];if(document.pictureInPictureElement){await document.exitPictureInPicture();return 'closed'}if(v&&v.requestPictureInPicture&&!v.disablePictureInPicture){try{await v.requestPictureInPicture();return 'opened'}catch(e){}}const y=document.querySelector('.ytp-pip-button');if(y){y.click();return 'opened'}return v?'err':'none'})()");
    p->SetBool("userGesture", true);
    p->SetBool("awaitPromise", true);
    p->SetBool("returnByValue", true);
    DevCall(t, "Runtime.evaluate", p, [this](bool good, const std::string& json) {
      if (!good || json.find("\"none\"") != std::string::npos) Notice("No video found on this page", "Picture-in-picture needs a video that is loaded.", true);
    });
    return ok("{}");
  }
  if (cmd == "videoFullscreen") {
    Tab* t = ById(active_);
    if (!t || !t->view || !IsWebUrl(t->url)) { Notice("Open a page with a video first", "", true); return ok("{}"); }
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    p->SetString("expression", "(async()=>{if(document.fullscreenElement){await document.exitFullscreen();return 'exited'}const y=document.querySelector('.ytp-fullscreen-button');if(y){y.click();return 'yt'}const v=[...document.querySelectorAll('video')].sort((a,b)=>(b.clientWidth*b.clientHeight)-(a.clientWidth*a.clientHeight))[0];const el=(v&&(v.closest('#movie_player,.html5-video-player,[data-testid=\"video-player\"]')||v))||document.documentElement;if(el&&el.requestFullscreen){await el.requestFullscreen();return 'entered'}return 'none'})()");
    p->SetBool("userGesture", true);
    p->SetBool("awaitPromise", true);
    p->SetBool("returnByValue", true);
    DevCall(t, "Runtime.evaluate", p, [this](bool good, const std::string& json) {
      if (!good || json.find("\"none\"") != std::string::npos) Notice("Fullscreen unavailable on this page", "", true);
    });
    return ok("{}");
  }
  if (cmd == "openTasks") { OpenTab("sps://tasks"); return ok("{}"); }
  return false;
}
}  // namespace sps
