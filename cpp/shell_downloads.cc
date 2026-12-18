// Downloads: where files go, how many run at once, the question before very large files, the built-in content scan, quarantine,
// the scan log and what happens after a download finishes.  Settings used here: download_path, ask_download_location,
// max_concurrent_downloads, auto_open_download_folder_after_save, download_progress_in_title, auto_open_types, scan_downloads,
// fast_download_scanning, scan_archives_before_saving, skip_safe_file_deep_scan, max_download_scan_mb, download_scan_sample_kb,
// ask_before_large_downloads, large_download_warning_mb, trusted_download_domains, allow_trusted_download_domains,
// keep_download_scan_log, block_unknown_executable_sources, quarantine_blocked_downloads, block_insecure_downloads.
// (open_pdf_in_browser is a browser preference, see ApplyExtraPreferences.)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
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
namespace {
namespace fs = std::filesystem;
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string FileName(std::string n) {
  for (char& c : n) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) c = '_';
  if (n.empty() || n == "." || n == "..") n = "download";
  return n.substr(0, 150);
}
std::string ExtOf(const std::string& name) {
  const size_t d = name.rfind('.');
  return d == std::string::npos || d + 1 >= name.size() ? "" : Lower(name.substr(d + 1));
}
std::string HostOfUrl(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  const size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return Lower(h);
}
bool LocalName(const std::string& h) { return h == "localhost" || h == "[::1]" || h.rfind("127.", 0) == 0; }
const std::set<std::string>& SafeFastExt() {
  static const std::set<std::string> s = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "svg", "ico", "mp3", "wav", "ogg", "mp4", "webm", "mkv", "avi", "mov", "pdf", "txt", "csv", "json", "xml", "md"};
  return s;
}
bool ArchiveExt(const std::string& e) { return e == "zip" || e == "rar" || e == "7z" || e == "tar" || e == "gz" || e == "bz2" || e == "xz"; }
[[maybe_unused]] long long NowMsD() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string Stamp() {
  const std::time_t t = std::time(nullptr);
  char b[32];
  std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  return b;
}
}  // namespace

std::string Shell::DownloadsDir() { return platform::DownloadsDir(); }

// A list setting (JSON list in the store) or, for older text values, one entry per line / comma.
std::vector<std::string> Shell::SettingList(const std::string& key) {
  std::vector<std::string> out;
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  if (s->HasKey(key) && s->GetType(key) == VTYPE_LIST) {
    auto l = s->GetList(key);
    for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_STRING) out.push_back(l->GetString(i).ToString());
  } else if (s->HasKey(key) && s->GetType(key) == VTYPE_STRING) {
    std::string cur;
    for (char c : s->GetString(key).ToString() + "\n") { if (c == '\n' || c == ',' || c == ';' || c == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur.push_back(c); }
  }
  return out;
}

bool Shell::TrustedDownloadHost(const std::string& host) {
  if (!SettingBool("allow_trusted_download_domains") || host.empty()) return false;
  std::vector<std::string> l;
  { std::string cur; for (char c : SettingStr("trusted_download_domains") + "\n") { if (c == '\n' || c == ',' || c == ';' || c == ' ' || c == '\r') { if (!cur.empty()) l.push_back(Lower(cur)); cur.clear(); } else cur.push_back(c); } }
  for (const std::string& d : l) if (host == d || (host.size() > d.size() && host.compare(host.size() - d.size() - 1, std::string::npos, "." + d) == 0)) return true;
  return false;
}

void Shell::OnDownloadStarted(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefBeforeDownloadCallback> cb, const std::string& name, bool* handled) {
  *handled = true;
  const std::string url = item->GetURL(), host = HostOfUrl(url), safe = FileName(name);
  const bool trusted = TrustedDownloadHost(host);
  if (SettingBool("block_insecure_downloads") && url.rfind("http://", 0) == 0 && !LocalName(host)) {
    Notice("Download blocked", safe + " would travel over plain http, where anyone on the network can change it.", true);
    LogEvent("download", host, "blocked: plain http");
    return;
  }
  const DownloadCheck d = CheckDownload(name);
  const bool dbl = d.reason.find("Double extension") != std::string::npos || d.reason.find("right-to-left") != std::string::npos;
  if (d.verdict == Verdict::kBlock && (dbl ? Setting("block_double_extension_downloads", true) : true)) {
    Notice("Download blocked", d.reason, true);
    LogEvent("download", host, "blocked: " + d.reason);
    return;  // no callback = cancelled
  }
  if (d.verdict != Verdict::kAllow && SettingBool("block_unknown_executable_sources") && !trusted) {
    Notice("Download blocked", safe + " is a program and " + (host.empty() ? "its source" : host) + " is not on your trusted list.", true);
    LogEvent("download", host, "blocked: program from an untrusted source");
    return;
  }
  if (d.verdict != Verdict::kAllow && Setting("warn_executable_downloads", true)) Notice("Careful: program file", d.reason, false);
  BigDl b;
  b.cb = cb;
  b.dl.id = item->GetId();
  b.dl.name = safe;
  b.dl.url = url;
  b.dl.trusted = trusted;
  b.dl.verdict = d.verdict == Verdict::kAllow ? "allow" : "program";
  const long long total = item->GetTotalBytes();
  const long long limit = static_cast<long long>(SettingNum("large_download_warning_mb")) * 1024 * 1024;
  if (SettingBool("ask_before_large_downloads") && limit > 0 && total > limit) {
    big_pending_.push_back(b);
    if (big_pending_.size() == 1)
      EmitBar("bigdl", "bigdl", safe + " is " + std::to_string(total / (1024 * 1024)) + " MB. Download it?", {"Download", "Cancel"});
    return;
  }
  DownloadBegin(b);
}

void Shell::DownloadBigAnswer(const std::string& action) {
  if (big_pending_.empty()) return;
  BigDl b = big_pending_.front();
  big_pending_.erase(big_pending_.begin());
  if (action == "Download") DownloadBegin(b);
  else if (b.cb) { /* no Continue = the download is cancelled */ Notice("Download cancelled", b.dl.name, false); }
  if (!big_pending_.empty()) EmitBar("bigdl", "bigdl", big_pending_.front().dl.name + " is a large file. Download it?", {"Download", "Cancel"});
}

void Shell::DownloadBegin(BigDl b) {
  Dl dl = b.dl;
  int active = 0;
  for (const Dl& x : downloads_) if (x.state == "progress" && !x.held) ++active;
  const int max = std::max(1, static_cast<int>(SettingNum("max_concurrent_downloads")));
  dl.queued = active >= max;
  downloads_.push_back(dl);
  std::string dir = SettingStr("download_path");
  std::error_code ec;
#ifdef _WIN32
  if (!dir.empty() && (dir[0] == '/' || dir[0] == '\\') && dir.rfind("//", 0) != 0 && dir.rfind("\\\\", 0) != 0) dir.clear();   // "/root/Downloads" and the like are not Windows folders: use the real Downloads folder
#endif
  if (dir.empty() || dir[0] == '~') dir = DownloadsDir();
  fs::create_directories(dir, ec);
  if (ec || !fs::is_directory(dir, ec)) dir = DownloadsDir();
  // a name that is already taken gets " (1)", " (2)" ... so nothing is overwritten and no "replace?" box can freeze the window
  std::string leaf = dl.name;
  {
    std::string stem = leaf, ext;
    const size_t dot = leaf.rfind('.');
    if (dot != std::string::npos && dot > 0) { stem = leaf.substr(0, dot); ext = leaf.substr(dot); }
    for (int n = 1; n < 1000 && platform::FileExists((fs::path(dir) / leaf).string()); ++n) leaf = stem + " (" + std::to_string(n) + ")" + ext;
  }
  std::string target = (fs::path(dir) / leaf).make_preferred().string();
#ifdef _WIN32
  for (char& c : target) if (c == '/') c = '\\';
#endif
  // the native Save-as box is only used when the user turned "Ask where to save" on; the default saves straight to the Downloads folder
  const bool retry = dl_retry_.count(b.dl.url) > 0;
  if (retry) { dl_retry_.erase(b.dl.url); LogEvent("download", HostOfUrl(b.dl.url), "retry with the Save-as box"); }
  b.cb->Continue(retry ? std::string() : target, retry || Setting("ask_download_location", false));
  for (Dl& x : downloads_) if (x.id == dl.id) x.why = "saving to " + target;
  PushState();
  EmitDownloads();
  EmitTo(chrome_view_, "downloadStarted", "true");
}

void Shell::ResumeQueued() {
  const int max = std::max(1, static_cast<int>(SettingNum("max_concurrent_downloads")));
  int active = 0;
  for (const Dl& x : downloads_) if (x.state == "progress" && !x.held && !x.user_paused) ++active;
  for (Dl& x : downloads_) {
    if (active >= max) break;
    if (x.held && !x.user_paused && x.cb) { x.held = false; x.queued = false; x.state = "progress"; x.want_state = "progress"; x.op_until_ms = NowMsD() + 1800; x.cb->Resume(); ++active; }
  }
}

void Shell::UpdateWindowTitle() {
  if (!window_) return;
  if (app_mode_ || picker_) { window_->SetTitle(app_name_.empty() ? "SPS Browser" : app_name_); return; }
  Tab* a = Active();
  std::string t = (a ? a->title : std::string()) + " - " + (window_name_.empty() ? std::string("SPS Browser") : window_name_ + " (SPS Browser)");
  if (dl_title_pct_ >= 0) t = "[" + std::to_string(dl_title_pct_) + "%] " + t;
  window_->SetTitle(t);
}


namespace {
// Chromium's interrupt reason as words the user can act on.
std::string WhyInterrupted(int r) {
  switch (r) {
    case 1: return "the file could not be written";
    case 2: return "no permission to write in the Downloads folder";
    case 3: return "the disk is full";
    case 5: return "the file name is too long";
    case 6: return "the file is too large for this disk";
    case 7: return "the file was flagged as unsafe";
    case 10: return "temporary file error";
    case 11: return "blocked by a security rule";
    case 12: return "the security check failed";
    case 13: return "the file is shorter than announced";
    case 14: return "the file changed while downloading";
    case 15: return "the file would overwrite its own source";
    case 40: return "cancelled";
    case 41: return "the browser was closing";
    case 50: return "the browser crashed";
    default: break;
  }
  if (r >= 20 && r < 30) return "network problem (error " + std::to_string(r) + ")";
  if (r >= 30 && r < 40) return "the server refused or lost the file (error " + std::to_string(r) + ")";
  return "error " + std::to_string(r);
}
}  // namespace

void Shell::OnDownloadChanged(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> cb) {
  bool ended = false, state_changed = false;
  uint32_t drop_retry_id = 0;
  const long long now_ms = NowMsD();
  for (auto& d : downloads_) {
    if (d.id != item->GetId()) continue;
    const std::string prev_state = d.state;
    d.cb = cb;
    d.percent = item->GetPercentComplete();
    d.bytes = item->GetReceivedBytes();
    d.total = item->GetTotalBytes();
    if (!item->GetFullPath().empty()) d.path = item->GetFullPath();
    std::string raw_state = item->IsComplete() ? "done" : item->IsCanceled() ? "canceled" : item->IsInterrupted() ? "failed" : item->IsPaused() ? "paused" : "progress";
    // Honor a very recent Pause/Resume user command until Chromium's asynchronous DownloadItem catches up.
    if (!d.want_state.empty() && (raw_state == "progress" || raw_state == "paused")) {
      if (raw_state == d.want_state) {
        d.want_state.clear();
        d.op_until_ms = 0;
      } else if (now_ms < d.op_until_ms) {
        if (cb) {
          if (d.want_state == "paused" && !item->IsPaused()) cb->Pause();
          else if (d.want_state == "progress" && item->IsPaused()) cb->Resume();
        }
        raw_state = d.want_state;
      } else {
        d.want_state.clear();
        d.op_until_ms = 0;
      }
    } else if (raw_state != "progress" && raw_state != "paused") {
      d.want_state.clear();
      d.op_until_ms = 0;
      d.user_paused = false;
    }
    d.state = raw_state;
    if (d.state != prev_state) state_changed = true;
    if (d.state == "progress" && !d.held) {
      const long long cef_spd = static_cast<long long>(item->GetCurrentSpeed());
      if (d.prev_ms <= 0) {
        d.prev_ms = now_ms;
        d.prev_bytes = d.bytes;
        if (cef_spd > 0) d.speed_bps = cef_spd;
      } else if (now_ms - d.prev_ms >= 200) {
        const long long dt = now_ms - d.prev_ms;
        const long long db = std::max(0LL, d.bytes - d.prev_bytes);
        const long long inst_bps = (db * 1000LL) / dt;
        d.speed_bps = cef_spd > 0 ? cef_spd : (d.speed_bps > 0 ? (d.speed_bps * 3 + inst_bps) / 4 : inst_bps);
        d.prev_ms = now_ms;
        d.prev_bytes = d.bytes;
      } else if (cef_spd > 0) {
        d.speed_bps = cef_spd;
      }
      if (d.total > d.bytes && d.speed_bps > 0) d.eta_sec = (d.total - d.bytes) / d.speed_bps;
      else d.eta_sec = -1;
      if (d.percent < 0 && d.total > 0) d.percent = static_cast<int>((d.bytes * 100LL) / d.total);
    } else {
      d.speed_bps = 0;
      d.eta_sec = -1;
    }
    if (d.state == "failed" && d.why.rfind("saving to", 0) == 0) {
      const int r = static_cast<int>(item->GetInterruptReason());
      const std::string target = d.why.substr(10);
      d.why = WhyInterrupted(r);
      LogError("download failed: " + d.why + " [" + target + "] " + d.url);
      const bool filey = r == 1 || r == 2 || r == 5 || r == 10 || r == 11 || r == 12;
      if (filey && !dl_retry_.count(d.url)) {
        // the automatic save did not work: ask the system Save-as box once and drop the duplicate failed card
        dl_retry_.insert(d.url);
        drop_retry_id = d.id;
        if (Tab* a = Active()) if (auto b = BrowserOf(a)) { b->GetHost()->StartDownload(d.url); Notice("Choose where to save", d.name + " could not be saved automatically (" + d.why + ").", false); }
      }
    }
    if (d.queued && !d.held && !d.user_paused && d.state == "progress") { d.held = true; cb->Pause(); }   // over the limit: wait for a free slot
    if (d.held && (d.state == "paused" || d.state == "progress")) d.state = "paused";
    if (d.state != "progress" && d.state != "paused") { d.cb = nullptr; if (d.held) d.held = false; d.user_paused = false; ended = true; }
    if (d.state == "done" && d.scan.empty() && !d.path.empty()) {
      if (SettingBool("scan_downloads") && !d.trusted) { d.scan = "scanning"; ScanDownload(d.id, d.path); }
      else { d.scan = d.trusted ? "trusted" : "off"; FinishDownload(d.id); }
    }
  }
  if (drop_retry_id) {
    downloads_.erase(std::remove_if(downloads_.begin(), downloads_.end(), [drop_retry_id](const Dl& d) { return d.id == drop_retry_id; }), downloads_.end());
    ended = true;
  }
  if (ended) ResumeQueued();
  // percent of the first running download in the window title
  int pct = -1;
  if (SettingBool("download_progress_in_title"))
    for (const Dl& d : downloads_) if (d.state == "progress" && !d.held && d.total > 0) { pct = d.percent; break; }
  if (pct != dl_title_pct_) { dl_title_pct_ = pct; UpdateWindowTitle(); }
  // progress arrives many times a second: the list is only re-sent about 4 times a second (always at once on state change / end)
  static long long last_emit_ms = 0;
  if (ended || state_changed || now_ms - last_emit_ms >= 250) {
    last_emit_ms = now_ms;
    EmitDownloads();
  }
}

void Shell::EmitDownloads() {
  std::ostringstream o;
  o << "[";
  for (size_t i = 0; i < downloads_.size(); ++i) {
    const Dl& d = downloads_[i];
    o << (i ? "," : "") << "{\"id\":" << d.id << ",\"name\":" << JsonEscape(d.name) << ",\"url\":" << JsonEscape(d.url) << ",\"state\":" << JsonEscape(d.state) << ",\"percent\":" << d.percent
      << ",\"bytes\":" << d.bytes << ",\"total\":" << d.total << ",\"speedBps\":" << d.speed_bps << ",\"etaSec\":" << d.eta_sec
      << ",\"why\":" << JsonEscape(d.why) << ",\"scan\":" << JsonEscape(d.scan) << ",\"queued\":" << (d.held ? "true" : "false") << ",\"autoOpen\":" << (d.auto_open ? "true" : "false") << "}";
  }
  o << "]";
  EmitTo(chrome_view_, "downloads", o.str());
  if (panel_open_ && panel_name_ == "downloads") EmitTo(panel_view_, "downloads", o.str());
  if (overlay_open_ && overlay_ready_) EmitTo(overlay_view_, "downloads", o.str());
}

// What happens when a file is saved and (if it was scanned) found clean.
void Shell::FinishDownload(uint32_t id) {
  for (const Dl& d : downloads_) {
    if (d.id != id || d.path.empty()) continue;
    // A Chrome Web Store "Add extension" click downloads a .crx package: install it instead of leaving it in the downloads folder.
    if (ExtOf(d.name) == "crx" || d.url.find("/service/update2/crx") != std::string::npos) {
      std::string data;
      { std::ifstream f(d.path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); data = ss.str(); }
      const std::string path = d.path, name = d.name;
      if (data.size() < 16 || data.size() > 40u * 1024 * 1024) { Notice("Extension not installed", name + " is not a valid extension package.", true); return; }
      const std::string res = InstallExtensionData(data, "file");
      CefRefPtr<CefValue> rv = CefParseJSON(res, JSON_PARSER_RFC);
      const bool good = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->GetBool("ok");
      const std::string msg = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->HasKey("message") ? rv->GetDictionary()->GetString("message").ToString() : std::string();
      Notice(good ? "Extension installed" : "Extension not installed", msg.empty() ? name : msg, !good);
      if (good) { std::error_code ec; fs::remove(path, ec); ++ext_rev_; PushState(); }   // the package is no longer needed once it is installed; the toolbar shows the new extension at once
      return;
    }
    if (d.auto_open && d.scan != "threat" && d.scan != "warning") {
      Toast("Opening " + d.name);
      platform::OpenPath(d.path);
      return;
    }
    if (SettingBool("auto_open_download_folder_after_save")) platform::ShowInFolder(d.path);
    const std::string ext = ExtOf(d.name);
    if (!ext.empty() && d.verdict != "program") {   // programs are never started automatically
      for (const std::string& t : SettingList("auto_open_types")) {
        std::string x = Lower(t);
        while (!x.empty() && (x[0] == '.' || x[0] == '*')) x.erase(0, 1);
        if (x == ext) { platform::OpenPath(d.path); break; }
      }
    }
    return;
  }
}

struct ScanPlan {
  std::string path, name, quarantine_dir, log_path;
  bool content = true, deep = false, archives = false, defender = true, quarantine = true, keep_log = true;
  size_t sample = 512 * 1024;
};

void Shell::ScanDownload(uint32_t id, const std::string& path) {
  std::string name = path;
  for (const Dl& d : downloads_) if (d.id == id) name = d.name;
  const std::string ext = ExtOf(name);
  ScanPlan p;
  p.path = path;
  p.name = name;
  p.quarantine_dir = data_dir_ + "/quarantine";
  p.log_path = data_dir_ + "/download_scan_log.txt";
  p.quarantine = SettingBool("quarantine_blocked_downloads");
  p.keep_log = SettingBool("keep_download_scan_log");
  p.sample = static_cast<size_t>(std::max(16.0, std::min(16384.0, SettingNum("download_scan_sample_kb")))) * 1024;
  p.archives = SettingBool("scan_archives_before_saving") && ArchiveExt(ext);
  const bool fast = SettingBool("fast_download_scanning");
  // deep pattern scan: programs and scripts always, archives when asked, everything else only when "fast" is off and the type is not a plain document
  const DownloadCheck chk = CheckDownload(name);
  bool deep = chk.verdict != Verdict::kAllow || p.archives;
  if (!deep && !fast) deep = !(SettingBool("skip_safe_file_deep_scan") && SafeFastExt().count(ext));
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  const unsigned long long maxScan = static_cast<unsigned long long>(std::max(1.0, SettingNum("max_download_scan_mb"))) * 1024 * 1024;
  if (!ec && size > maxScan && fast) deep = false;       // too large for the deep scan: fast path
  p.deep = deep;
  p.defender = ec || size <= maxScan || !fast;
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce(
      [](CefRefPtr<Shell> s, uint32_t id, ScanPlan p) {
        std::string head, tail;
        {
          std::ifstream f(p.path, std::ios::binary);
          head.resize(p.sample);
          f.read(&head[0], static_cast<std::streamsize>(p.sample));
          head.resize(static_cast<size_t>(f.gcount()));
          if (p.archives) {
            std::error_code e2;
            const auto sz = fs::file_size(p.path, e2);
            const size_t n = static_cast<size_t>(std::min<unsigned long long>(sz, 1024 * 1024));
            std::ifstream g(p.path, std::ios::binary);
            g.seekg(static_cast<std::streamoff>(sz - n));
            tail.resize(n);
            g.read(&tail[0], static_cast<std::streamsize>(n));
            tail.resize(static_cast<size_t>(g.gcount()));
          }
        }
        const ScanResult r = ScanContent(p.name, head, tail, p.deep, p.archives);
        const int av = p.defender ? platform::ScanFile(p.path) : -1;
        bool threat = !r.threats.empty() || av == 1;
        std::string why = r.threats.empty() ? (av == 1 ? "antivirus scanner" : "") : r.threats[0];
        std::string movedTo;
        if (threat) {
          std::error_code ec;
          if (p.quarantine) {   // keep the file for inspection under a harmless name instead of deleting it
            fs::create_directories(p.quarantine_dir, ec);
            const std::string dst = p.quarantine_dir + "/" + std::to_string(id) + "_" + FileName(p.name) + ".quarantine";
            ec.clear();
            fs::rename(p.path, dst, ec);
            if (ec) { ec.clear(); fs::copy_file(p.path, dst, fs::copy_options::overwrite_existing, ec); if (!ec) { movedTo = dst; fs::remove(p.path, ec); } else fs::remove(p.path, ec); }
            else movedTo = dst;
          } else fs::remove(p.path, ec);
        }
        if (p.keep_log) {
          std::error_code ec;
          if (fs::exists(p.log_path, ec) && fs::file_size(p.log_path, ec) > 512 * 1024) fs::remove(p.log_path, ec);
          std::ofstream lg(p.log_path, std::ios::app);
          lg << Stamp() << "\t" << (threat ? "BLOCKED" : r.warnings.empty() ? "clean" : "warning") << "\t" << p.name << "\t" << (threat ? why : r.warnings.empty() ? "" : r.warnings[0]) << "\n";
        }
        CefPostTask(TID_UI, base::BindOnce(
            [](CefRefPtr<Shell> s, uint32_t id, std::string name, bool threat, int av, ScanResult r, std::string why, std::string movedTo) {
              for (auto& d : s->downloads_) {
                if (d.id != id) continue;
                d.scan = threat ? "threat" : av == 2 ? "failed" : !r.warnings.empty() ? "warning" : av == -1 ? "checked" : "clean";
                if (threat) {
                  d.state = "failed";
                  s->Notice("Download removed", name + ": " + why + (movedTo.empty() ? " The file was deleted." : " The file was moved to quarantine."), true);
                } else if (!r.warnings.empty()) s->Notice("Careful with " + name, r.warnings[0], false);
                s->LogEvent("download-scan", HostOfUrl(d.url), name + ": " + (threat ? "blocked (" + why + ")" : r.warnings.empty() ? "clean" : r.warnings[0]));
              }
              if (!threat) s->FinishDownload(id);
              s->PushState();
              if (s->panel_open_ && s->panel_name_ == "downloads") s->ShowPanel("downloads");
            },
            s, id, p.name, threat, av, r, why, movedTo));
      },
      CefRefPtr<Shell>(this), id, p));
}

}  // namespace sps
