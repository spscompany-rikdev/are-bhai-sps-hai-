// Features of the Python SPS Browser that the first CEF port still lacked: native "Open file" dialog, session snapshot, images off per tab,
// recently closed tabs and windows, shortcuts of extensions.  Started from the browser UI (chrome.html, panel) only.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <set>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "internal_pages.h"
#include "platform.h"
#include "safety.h"
#include "shell.h"

namespace sps {
namespace {

bool IsWeb(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::vector<std::vector<std::string>> g_closed_windows;   // tabs (urls) of windows that were closed, newest last (UI thread)

[[maybe_unused]] CefRefPtr<CefListValue> ListFrom(CefRefPtr<CefValue> v) {
  return v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
}
[[maybe_unused]] CefRefPtr<CefValue> ValueOfList(CefRefPtr<CefListValue> l) {
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetList(l);
  return v;
}
std::string Text(CefRefPtr<CefDictionaryValue> m, const char* k) {
  return m && m->HasKey(k) && m->GetType(k) == VTYPE_STRING ? m->GetString(k).ToString() : std::string();
}
long long NowSeconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

// the chosen files of the native dialog are opened as tabs
class OpenFileDone : public CefRunFileDialogCallback {
 public:
  explicit OpenFileDone(CefRefPtr<Shell> s) : shell_(s) {}
  void OnFileDialogDismissed(const std::vector<CefString>& paths) override {
    for (const CefString& p : paths) shell_->OpenFromOs(p.ToString());
  }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(OpenFileDone);
};

// a callback for commands that the shell runs itself (extension shortcuts): the answer is not needed
class NullCallback : public CefMessageRouterBrowserSide::Callback {
 public:
  void Success(const CefString&) override {}
  void Success(const void*, size_t) override {}
  void Failure(int, const CefString&) override {}
  IMPLEMENT_REFCOUNTING(NullCallback);
};

// "Ctrl+Shift+K" -> key code and modifiers; false when it is not a usable shortcut (needs Ctrl or Alt, and one letter, digit or F-key)
bool ParseKeys(const std::string& text, int* key, bool* shift, bool* ctrl, bool* alt) {
  *shift = *ctrl = *alt = false;
  *key = 0;
  std::stringstream ss(text);
  std::string part;
  while (std::getline(ss, part, '+')) {
    std::string p;
    for (char c : part) if (c != ' ') p.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    if (p == "CTRL" || p == "CONTROL") *ctrl = true;
    else if (p == "SHIFT") *shift = true;
    else if (p == "ALT") *alt = true;
    else if (p.size() == 1 && ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= '0' && p[0] <= '9'))) *key = p[0];
    else if (p.size() >= 2 && p[0] == 'F' && std::isdigit(static_cast<unsigned char>(p[1]))) { const int n = std::atoi(p.c_str() + 1); if (n >= 1 && n <= 12) *key = 0x6F + n; }
    else return false;
  }
  return *key != 0 && (*ctrl || *alt || (*key >= 0x70 && *key <= 0x7B));
}
class ScanDone : public CefRunFileDialogCallback {
 public:
  explicit ScanDone(CefRefPtr<Shell> s) : shell_(s) {}
  void OnFileDialogDismissed(const std::vector<CefString>& paths) override { if (!paths.empty()) shell_->ScanUserFile(paths[0].ToString()); else shell_->ScanUserFile(""); }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(ScanDone);
};
// a text file chosen in the native dialog is read here and handed to the page (password CSV / backup import)
class PickTextDone : public CefRunFileDialogCallback {
 public:
  explicit PickTextDone(CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) : cb_(cb) {}
  void OnFileDialogDismissed(const std::vector<CefString>& paths) override {
    if (paths.empty()) { cb_->Success("{\"ok\":false,\"cancelled\":true}"); return; }
    std::string text;
    if (!platform::ReadFileText(paths[0].ToString(), 20u * 1024u * 1024u, &text)) { cb_->Success("{\"ok\":false,\"message\":\"Could not open that file (or it is too big).\"}"); return; }
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) text.erase(0, 3);
    cb_->Success("{\"ok\":true,\"text\":" + JsonEscape(text) + "}");
  }
 private:
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb_;
  IMPLEMENT_REFCOUNTING(PickTextDone);
};
// multi-file native picker for the AI side panel "+ -> Upload file from computer"
class PickAiFilesDone : public CefRunFileDialogCallback {
 public:
  explicit PickAiFilesDone(CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) : cb_(cb) {}
  void OnFileDialogDismissed(const std::vector<CefString>& paths) override {
    if (paths.empty()) { cb_->Success("{\"ok\":false,\"cancelled\":true}"); return; }
    constexpr size_t kMaxTotal = 512u * 1024u;
    size_t total = 0;
    std::string files_json = "[", skip_json = "[";
    bool first_f = true, first_s = true;
    for (const auto& cp : paths) {
      const std::string p = cp.ToString();
      const size_t slash = p.find_last_of("/\\");
      const std::string name = slash == std::string::npos ? p : p.substr(slash + 1);
      std::string text;
      if (!platform::ReadFileText(p, kMaxTotal + 1u, &text)) {
        if (!first_s) skip_json += ",";
        first_s = false;
        skip_json += JsonEscape(name + " (too large or unreadable)");
        continue;
      }
      if (text.find('\0') != std::string::npos) {
        if (!first_s) skip_json += ",";
        first_s = false;
        skip_json += JsonEscape(name + " (binary)");
        continue;
      }
      if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) text.erase(0, 3);
      if (total + text.size() > kMaxTotal) {
        if (!first_s) skip_json += ",";
        first_s = false;
        skip_json += JsonEscape(name + " (over 512 KB total)");
        continue;
      }
      total += text.size();
      if (!first_f) files_json += ",";
      first_f = false;
      files_json += "{\"name\":" + JsonEscape(name) + ",\"size\":" + std::to_string(text.size()) + ",\"content\":" + JsonEscape(text) + "}";
    }
    files_json += "]";
    skip_json += "]";
    cb_->Success("{\"ok\":true,\"files\":" + files_json + ",\"skipped\":" + skip_json + "}");
  }
 private:
  CefRefPtr<CefMessageRouterBrowserSide::Callback> cb_;
  IMPLEMENT_REFCOUNTING(PickAiFilesDone);
};
const int kExtKeyBase = 9000;   // accelerator ids of extension shortcuts: 9000 + slot
}  // namespace

bool Shell::HandleParityCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome) {
  auto ok = [&](const std::string& j = "{}") { cb->Success(j); return true; };
  auto reply = [&](bool good, const std::string& text) { return ok("{\"ok\":" + std::string(good ? "true" : "false") + ",\"message\":" + JsonEscape(text) + "}"); };

  // ---------------------------------------------------------------- Open file / Open media file (native dialog)
  if (cmd == "openFile") {
    const bool media = m && m->GetType("media") == VTYPE_BOOL && m->GetBool("media");
    CefRefPtr<CefBrowser> b = BrowserOf(ById(active_));
    if (!b && chrome_view_) b = chrome_view_->GetBrowser();
    if (!b) return reply(false, "No window to show the dialog.");
    std::vector<CefString> filters;
    if (media) filters = {"audio/*", "video/*", ".mp3", ".m4a", ".ogg", ".wav", ".flac", ".mp4", ".webm", ".mkv", ".mov"};
    else filters = {"text/html", "application/pdf", "image/*", "audio/*", "video/*", ".html", ".htm", ".xhtml", ".mhtml", ".pdf", ".txt", ".json", ".xml", ".svg"};
    b->GetHost()->RunFileDialog(FILE_DIALOG_OPEN_MULTIPLE, media ? "Open a media file" : "Open a file", platform::DownloadsDir(), filters, new OpenFileDone(this));
    return ok("{\"ok\":true}");
  }

  if (cmd == "aiPickFiles") {
    CefRefPtr<CefBrowser> b = BrowserOf(ById(active_));
    if (!b && chrome_view_) b = chrome_view_->GetBrowser();
    if (!b) return reply(false, "No window to show the dialog.");
    std::vector<CefString> filters;
    b->GetHost()->RunFileDialog(FILE_DIALOG_OPEN_MULTIPLE, "Attach files to SPS AI", platform::DownloadsDir(), filters, new PickAiFilesDone(cb));
    return true;
  }

  if (cmd == "pickTextFile") {
    CefRefPtr<CefBrowser> b = BrowserOf(ById(active_));
    if (!b && chrome_view_) b = chrome_view_->GetBrowser();
    if (!b) return reply(false, "No window to show the dialog.");
    const bool backup = Text(m, "kind") == "backup";
    std::vector<CefString> filters;
    if (backup) filters = {".spspw", ".txt", "text/plain"}; else filters = {".csv", "text/csv"};
    b->GetHost()->RunFileDialog(FILE_DIALOG_OPEN, backup ? "Choose a password backup" : "Choose a CSV file", platform::DownloadsDir(), filters, new PickTextDone(cb));
    return true;   // the answer comes when the dialog closes
  }

  // ---------------------------------------------------------------- session snapshot: one saved set of tabs
  if (cmd == "snapshotSave" || cmd == "snapshotInfo" || cmd == "snapshotRestore") {
    if (cmd == "snapshotSave") {
      CefRefPtr<CefListValue> l = CefListValue::Create();
      for (const Tab& t : tabs_) {
        if (t.priv || !t.internal.empty() || !IsWeb(t.url)) continue;
        CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
        e->SetString("url", t.url); e->SetString("title", t.title); e->SetBool("pinned", t.pinned);
        l->SetDictionary(l->GetSize(), e);
      }
      if (l->GetSize() == 0) return reply(false, "There are no web tabs to save (private and internal tabs are not saved).");
      CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
      d->SetList("tabs", l); d->SetDouble("time", static_cast<double>(NowSeconds()));
      CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d);
      store_.Set("session_snapshot", v); store_.Save();
      return reply(true, "Snapshot saved: " + std::to_string(l->GetSize()) + " tab(s).");
    }
    CefRefPtr<CefValue> sv = store_.Get("session_snapshot");
    if (!sv || sv->GetType() != VTYPE_DICTIONARY) return cmd == "snapshotInfo" ? ok("{\"count\":0,\"time\":0}") : reply(false, "No snapshot saved yet. Use Save session snapshot first.");
    CefRefPtr<CefListValue> l = sv->GetDictionary()->GetList("tabs");
    if (cmd == "snapshotInfo") return ok("{\"count\":" + std::to_string(l ? l->GetSize() : 0) + ",\"time\":" + std::to_string(static_cast<long long>(sv->GetDictionary()->GetDouble("time"))) + "}");
    size_t n = 0;
    for (size_t i = 0; l && i < l->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> e = l->GetDictionary(i);
      if (!IsWeb(e->GetString("url"))) continue;
      OpenTab(e->GetString("url"), i + 1 == l->GetSize());
      ++n;
    }
    return reply(true, "Snapshot restored: " + std::to_string(n) + " tab(s) opened.");
  }

  // ---------------------------------------------------------------- images off / on for the tab in front
  if (cmd == "tabImagesToggle") {
    Tab* t = ById(active_);
    if (!t || !t->internal.empty() || !IsWeb(t->url)) return reply(false, "Open a web page first.");
    t->no_images = !t->no_images;
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    CefRefPtr<CefListValue> urls = CefListValue::Create();
    if (t->no_images) for (const char* ext : {"png", "jpg", "jpeg", "gif", "webp", "avif", "bmp", "ico", "svg"}) urls->SetString(urls->GetSize(), std::string("*.") + ext);
    p->SetList("urls", urls);
    DevCall(t, "Network.enable", CefDictionaryValue::Create(), [](bool, const std::string&) {});
    DevCall(t, "Network.setBlockedURLs", p, [](bool, const std::string&) {});
    if (auto b = BrowserOf(t)) b->Reload();
    const bool off = t->no_images;
    return reply(true, off ? "Images are off for this tab. The page reloads without them." : "Images are on again for this tab.");
  }

  // ---------------------------------------------------------------- recently closed tabs and windows
  if (cmd == "closedList") {
    std::string o = "{\"tabs\":[";
    for (size_t i = closed_info_.size(); i-- > 0;) o += "{\"i\":" + std::to_string(i) + ",\"title\":" + JsonEscape(closed_info_[i].first) + ",\"url\":" + JsonEscape(closed_info_[i].second) + "},";
    if (o.back() == ',') o.pop_back();
    o += "],\"windows\":[";
    for (size_t i = g_closed_windows.size(); i-- > 0;) o += "{\"i\":" + std::to_string(i) + ",\"count\":" + std::to_string(g_closed_windows[i].size()) + ",\"first\":" + JsonEscape(g_closed_windows[i].empty() ? "" : g_closed_windows[i][0]) + "},";
    if (o.back() == ',') o.pop_back();
    return ok(o + "]}");
  }
  if (cmd == "closedOpen") {
    const int i = m && m->HasKey("i") ? m->GetInt("i") : -1;
    if (i < 0 || static_cast<size_t>(i) >= closed_info_.size()) return reply(false, "That tab is not in the list any more.");
    const std::string url = closed_info_[static_cast<size_t>(i)].second;
    closed_info_.erase(closed_info_.begin() + i);
    auto it = std::find(closed_urls_.begin(), closed_urls_.end(), url);
    if (it != closed_urls_.end()) closed_urls_.erase(it);
    OpenTab(url);
    return reply(true, "Reopened.");
  }
  if (cmd == "reopenWindow") {
    int i = m && m->HasKey("i") ? m->GetInt("i") : static_cast<int>(g_closed_windows.size()) - 1;
    if (i < 0 || static_cast<size_t>(i) >= g_closed_windows.size()) return reply(false, "No closed window to reopen.");
    const std::vector<std::string> urls = g_closed_windows[static_cast<size_t>(i)];
    g_closed_windows.erase(g_closed_windows.begin() + i);
    NewWindow(urls.empty() ? std::string() : urls[0]);
    for (size_t k = 1; k < urls.size(); ++k)
      CefPostDelayedTask(TID_UI, base::BindOnce([](std::string u) { Shell::OpenInNewestWindow(u); }, urls[k]), 900 + static_cast<int64_t>(k) * 150);
    return reply(true, "Window reopened with " + std::to_string(urls.size()) + " tab(s).");
  }


  // ---------------------------------------------------------------- protected video (Widevine) and the manual file scan
  if (cmd == "drmStatus") {
    std::string ver;
    const std::string lib = platform::FindWidevineCdm(&ver);
    return ok("{\"found\":" + std::string(lib.empty() ? "false" : "true") + ",\"path\":" + JsonEscape(lib) + ",\"version\":" + JsonEscape(ver) + ",\"auto\":" + (SettingBool("widevine_auto") ? "true" : "false") + ",\"manual\":" + JsonEscape(SettingStr("widevine_cdm_path")) + "}");
  }
  if (cmd == "scanFileDialog") {
    CefRefPtr<CefBrowser> b = BrowserOf(ById(active_));
    if (!b && chrome_view_) b = chrome_view_->GetBrowser();
    if (!b) return reply(false, "No window to show the dialog.");
    last_scan_ = "{\"state\":\"choosing\"}";
    b->GetHost()->RunFileDialog(FILE_DIALOG_OPEN, "Choose a file to scan", platform::DownloadsDir(), std::vector<CefString>(), new ScanDone(this));
    return ok("{\"ok\":true}");
  }
  if (cmd == "scanLast") return ok(last_scan_.empty() ? "{\"state\":\"none\"}" : last_scan_);
  // ---------------------------------------------------------------- quit the whole browser (all windows)
  if (cmd == "quitBrowser") {
    CefPostDelayedTask(TID_UI, base::BindOnce([]() { for (Shell* sh : Shell::ShellsOpen()) sh->CloseWindowNow(); }), 150);
    return ok("{\"ok\":true}");
  }
  // ---------------------------------------------------------------- bulk helpers of the Tools Pack
  if (cmd == "tabsStop" || cmd == "tabsZoomReset" || cmd == "tabsReverse" || cmd == "sortTabsBy") {
    int n = 0;
    if (cmd == "tabsReverse" || cmd == "sortTabsBy") {
      const std::string by = Text(m, "by");
      std::stable_sort(tabs_.begin(), tabs_.end(), [&](const Tab& a, const Tab& b) {
        if (a.pinned != b.pinned) return a.pinned > b.pinned;
        if (cmd == "tabsReverse") return false;
        auto host = [](const std::string& u) { size_t i = u.find("://"); i = i == std::string::npos ? 0 : i + 3; size_t e = u.find_first_of("/?#", i); return u.substr(i, e == std::string::npos ? std::string::npos : e - i); };
        auto low = [](std::string x) { for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return x; };
        if (by == "url") return low(a.url) < low(b.url);
        if (by == "domain") return low(host(a.url)) < low(host(b.url));
        return low(a.title) < low(b.title);
      });
      if (cmd == "tabsReverse") {   // pinned tabs stay first, the rest in reverse order
        auto first = std::find_if(tabs_.begin(), tabs_.end(), [](const Tab& t) { return !t.pinned; });
        std::reverse(first, tabs_.end());
      }
      PushState();
      return ok("{\"ok\":true}");
    }
    for (Tab& t : tabs_) {
      auto b = BrowserOf(&t);
      if (!b) continue;
      if (cmd == "tabsStop") b->StopLoad();
      else b->GetHost()->SetZoomLevel(0.0);
      ++n;
    }
    return ok("{\"ok\":true,\"n\":" + std::to_string(n) + "}");
  }
  if (cmd == "pageScroll" || cmd == "readAloud" || cmd == "pickColor" || cmd == "autofillPage") {
    Tab* t = ById(active_);
    auto b = t ? BrowserOf(t) : nullptr;
    if (!b || !t->internal.empty() || !IsWeb(t->url)) return reply(false, "Open a web page first.");
    std::string js;
    if (cmd == "pageScroll") js = Text(m, "to") == "bottom" ? "window.scrollTo({top:document.documentElement.scrollHeight,behavior:'smooth'})" : "window.scrollTo({top:0,behavior:'smooth'})";
    else if (cmd == "readAloud") js =
        "(function(){var s=window.speechSynthesis;if(!s)return;if(s.speaking){s.cancel();return}"
        "var t=(getSelection().toString()||'').trim();if(!t){var a=document.querySelector('article,main,[role=main]')||document.body;t=(a.innerText||'').trim()}"
        "if(!t)return;t=t.slice(0,20000);var parts=t.match(/[^.!?\\n]+[.!?\\n]?/g)||[t];parts.forEach(function(p){if(p.trim()){var u=new SpeechSynthesisUtterance(p.trim());u.lang=document.documentElement.lang||navigator.language;s.speak(u)}})})()";
    else if (cmd == "pickColor") js =
        "(function(){if(!window.EyeDropper){alert('This version of the engine has no eyedropper.');return}"
        "new EyeDropper().open().then(function(r){var c=r.sRGBHex;var done=function(){var d=document.createElement('div');d.textContent='Copied '+c;d.style.cssText='position:fixed;z-index:2147483647;right:18px;bottom:18px;padding:10px 16px;border-radius:12px;font:600 14px system-ui;color:#fff;background:'+c+';text-shadow:0 1px 3px #000a;box-shadow:0 6px 24px #0006';document.body.appendChild(d);setTimeout(function(){d.remove()},2600)};"
        "if(navigator.clipboard)navigator.clipboard.writeText(c).then(done,done);else done()}).catch(function(){})})()";
    else {   // autofillPage: the saved address profile (store key address_profile) goes into the fields of this page
      CefRefPtr<CefValue> pv = store_.Get("address_profile");
      if (!pv || pv->GetType() != VTYPE_DICTIONARY) return reply(false, "Save your address details first (Address autofill).");
      const std::string data = CefWriteJSON(pv, JSON_WRITER_DEFAULT).ToString();
      js = "(function(P){var map={name:['name','fullname','full-name','cc-name'],given:['given-name','firstname','first-name','fname'],family:['family-name','lastname','last-name','lname'],email:['email','e-mail'],phone:['tel','phone','mobile'],street:['street-address','address-line1','address1','address','street'],city:['address-level2','city','town'],state:['address-level1','state','region','province'],zip:['postal-code','zip','postcode','pincode'],country:['country','country-name'],org:['organization','company']};var n=0;"
           "[].forEach.call(document.querySelectorAll('input,select,textarea'),function(el){if(el.type==='password'||el.type==='hidden'||el.type==='file'||el.disabled||el.readOnly)return;var k=((el.autocomplete||'')+' '+(el.name||'')+' '+(el.id||'')+' '+(el.placeholder||'')+' '+(el.getAttribute('aria-label')||'')).toLowerCase();"
           "for(var f in map){if(!P[f])continue;if(map[f].some(function(x){return k.indexOf(x)>=0})){var v=P[f];if(el.tagName==='SELECT'){var o=[].filter.call(el.options,function(o){return o.text.toLowerCase()===String(v).toLowerCase()||o.value.toLowerCase()===String(v).toLowerCase()})[0];if(o){el.value=o.value}else continue}else el.value=v;el.dispatchEvent(new Event('input',{bubbles:true}));el.dispatchEvent(new Event('change',{bubbles:true}));n++;break}}});})(" + data + ")";
    }
    b->GetMainFrame()->ExecuteJavaScript(js, b->GetMainFrame()->GetURL(), 0);
    return ok("{\"ok\":true}");
  }

  // ---------------------------------------------------------------- shortcuts of extensions ("run when I click its button" ones)
  if (cmd == "extShortcutGet") {
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetDictionary(store_.Dict("ext_shortcuts"));
    return ok(CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString());
  }
  if (cmd == "extShortcutSet") {
    const std::string id = Text(m, "id"), keys = Text(m, "keys");
    if (id.empty() || id.size() > 64) return reply(false, "Unknown extension.");
    CefRefPtr<CefDictionaryValue> d = store_.Dict("ext_shortcuts");
    if (keys.empty()) { d->Remove(id); store_.Save(); Shell::ApplyAllExtShortcuts(); return reply(true, "Shortcut removed."); }
    int key; bool sh, ct, al;
    if (!ParseKeys(keys, &key, &sh, &ct, &al)) return reply(false, "Use Ctrl or Alt plus a letter, digit or F-key, for example Ctrl+Shift+K.");
    // one shortcut for one extension; the browser's own shortcuts stay reserved
    static const std::set<std::string> kReserved = {"CTRL+T", "CTRL+W", "CTRL+L", "CTRL+R", "CTRL+N", "CTRL+D", "CTRL+P", "CTRL+H", "CTRL+J", "CTRL+F", "CTRL+K", "CTRL+SHIFT+T", "CTRL+SHIFT+N", "CTRL+SHIFT+L", "CTRL+SHIFT+A", "CTRL+SHIFT+Y", "CTRL+SHIFT+F", "CTRL+0", "CTRL+1", "CTRL+2", "CTRL+3", "CTRL+4", "CTRL+5", "CTRL+6", "CTRL+7", "CTRL+8", "CTRL+9"};
    std::string norm = std::string(ct ? "CTRL+" : "") + (sh ? "SHIFT+" : "") + (al ? "ALT+" : "");
    norm += key >= 0x70 ? "F" + std::to_string(key - 0x6F) : std::string(1, static_cast<char>(key));
    if (kReserved.count(norm)) return reply(false, "That shortcut belongs to the browser. Choose another one.");
    CefDictionaryValue::KeyList used;
    d->GetKeys(used);
    for (const CefString& other : used) if (other.ToString() != id && d->GetString(other).ToString() == norm) return reply(false, "Another extension already uses " + norm + ".");
    d->SetString(id, norm);
    store_.Save();
    Shell::ApplyAllExtShortcuts();
    return reply(true, "Shortcut set: " + norm);
  }
  return false;
}

// registers the shortcuts of extensions in this window (called at start and whenever one changes)
void Shell::ApplyExtShortcuts() {
  if (!window_) return;
  for (size_t i = 0; i < ext_key_ids_.size(); ++i) window_->RemoveAccelerator(kExtKeyBase + static_cast<int>(i));
  ext_key_ids_.clear();
  CefRefPtr<CefDictionaryValue> d = store_.Dict("ext_shortcuts");
  CefDictionaryValue::KeyList keys;
  d->GetKeys(keys);
  for (const CefString& k : keys) {
    int key; bool sh, ct, al;
    if (!ParseKeys(d->GetString(k).ToString(), &key, &sh, &ct, &al)) continue;
    const int slot = static_cast<int>(ext_key_ids_.size());
    if (slot >= 40) break;
    ext_key_ids_.push_back(k.ToString());
    window_->SetAccelerator(kExtKeyBase + slot, key, sh, ct, al, true);
  }
}

void Shell::RunExtShortcut(int id) {
  const size_t slot = static_cast<size_t>(id - kExtKeyBase);
  if (slot >= ext_key_ids_.size()) return;
  CefRefPtr<CefDictionaryValue> m = CefDictionaryValue::Create();
  m->SetString("id", ext_key_ids_[slot]);
  HandleExtCommand("extRun", m, new NullCallback());
}

void Shell::RememberClosedWindow() {   // called when a window closes while others stay open
  std::vector<std::string> urls;
  for (const Tab& t : tabs_) if (!t.priv && t.internal.empty() && IsWeb(t.url)) urls.push_back(t.url);
  if (urls.empty()) return;
  g_closed_windows.push_back(urls);
  if (g_closed_windows.size() > 10) g_closed_windows.erase(g_closed_windows.begin());
}

// "Scan a file": the same two checks as for downloads (built-in content scan, then the antivirus engine of the computer), nothing is deleted
void Shell::ScanUserFile(const std::string& path) {
  if (path.empty()) { last_scan_ = "{\"state\":\"cancelled\"}"; return; }
  last_scan_ = "{\"state\":\"scanning\",\"file\":" + JsonEscape(path) + "}";
  CefPostTask(TID_FILE_USER_VISIBLE, base::BindOnce([](CefRefPtr<Shell> s, std::string path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    std::string head, tail;
    {
      std::ifstream f(path, std::ios::binary);
      head.resize(512 * 1024);
      f.read(&head[0], static_cast<std::streamsize>(head.size()));
      head.resize(static_cast<size_t>(f.gcount()));
      if (!ec && size > 1024 * 1024) {
        const size_t n = 1024 * 1024;
        std::ifstream g(path, std::ios::binary);
        g.seekg(static_cast<std::streamoff>(size - n));
        tail.resize(n);
        g.read(&tail[0], static_cast<std::streamsize>(n));
        tail.resize(static_cast<size_t>(g.gcount()));
      }
    }
    std::string name = path;
    const size_t sl = name.find_last_of("/\\");
    if (sl != std::string::npos) name = name.substr(sl + 1);
    const ScanResult r = ScanContent(name, head, tail, true, true);
    const int av = platform::ScanFile(path);
    std::string verdict = !r.threats.empty() || av == 1 ? "threat" : !r.warnings.empty() ? "warning" : av == 2 ? "unsure" : "clean";
    std::string detail;
    for (const auto& t : r.threats) detail += (detail.empty() ? "" : "; ") + t;
    if (av == 1) detail += std::string(detail.empty() ? "" : "; ") + "the antivirus engine of this computer flagged it";
    for (const auto& w : r.warnings) detail += (detail.empty() ? "" : "; ") + w;
    const std::string engine = av == -1 ? "built-in scan only (no antivirus engine found)" : av == 2 ? "built-in scan; the antivirus engine could not finish" : "built-in scan and the antivirus engine of this computer";
    const std::string json = "{\"state\":\"done\",\"file\":" + JsonEscape(name) + ",\"verdict\":" + JsonEscape(verdict) + ",\"detail\":" + JsonEscape(detail) + ",\"engine\":" + JsonEscape(engine) + "}";
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> sh, std::string j, std::string name, std::string verdict) {
      sh->last_scan_ = j;
      sh->Notice("Scan of " + name, verdict == "clean" ? "No problem found." : verdict == "threat" ? "Dangerous: do not open this file." : verdict == "warning" ? "Careful: see the Controls page." : "The result is not certain.", verdict == "threat");
    }, s, json, name, verdict));
  }, CefRefPtr<Shell>(this), path));
}

void Shell::CloseWindowNow() { if (window_) window_->Close(); }
void Shell::ApplyAllExtShortcuts() { for (Shell* s : ShellsOpen()) s->ApplyExtShortcuts(); }
void Shell::OpenInNewestWindow(const std::string& url) { std::vector<Shell*> v = ShellsOpen(); if (!v.empty()) v.back()->OpenTab(url, false); }

bool Shell::IsExtShortcutId(int id) { return id >= kExtKeyBase && id < kExtKeyBase + 40; }

}  // namespace sps
