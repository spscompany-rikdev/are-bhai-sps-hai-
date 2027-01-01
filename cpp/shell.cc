#include "shell.h"

#include <algorithm>
#include <cmath>
#include "include/cef_audio_handler.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/cef_parser.h"
#include "include/cef_request_context_handler.h"
#include "include/cef_task.h"
#include "include/cef_version.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_fill_layout.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "internal_pages.h"
#include "pages.h"
#include "platform.h"
#include "include/cef_response_filter.h"
#include "include/wrapper/cef_stream_resource_handler.h"
#include "update_check.h"
#include "yt_json_filter.h"

namespace sps {
namespace fs = std::filesystem;

// ───────────────────────── Store ─────────────────────────
void Store::Load(const std::string& path) {
  std::lock_guard<std::recursive_mutex> lk(mu_);
  path_ = path;
  root_ = CefDictionaryValue::Create();
  std::ifstream f(path, std::ios::binary);
  if (!f) return;
  std::stringstream ss;
  ss << f.rdbuf();
  CefRefPtr<CefValue> v = CefParseJSON(ss.str(), JSON_PARSER_RFC);
  if (v && v->GetType() == VTYPE_DICTIONARY) root_ = v->GetDictionary()->Copy(false);
}
CefRefPtr<CefValue> Store::Get(const std::string& key) {
  std::lock_guard<std::recursive_mutex> lk(mu_);
  if (!root_ || !root_->IsValid()) root_ = CefDictionaryValue::Create();
  return root_->HasKey(key) ? root_->GetValue(key) : nullptr;
}
bool Store::Set(const std::string& key, CefRefPtr<CefValue> v) {
  std::lock_guard<std::recursive_mutex> lk(mu_);
  if (!root_ || !root_->IsValid()) root_ = CefDictionaryValue::Create();
  if (!v || key.empty() || key.size() > 64) return false;
  if (CefWriteJSON(v, JSON_WRITER_DEFAULT).size() > 5 * 1024 * 1024) return false;
  root_->SetValue(key, v->Copy());
  Save();
  return true;
}
CefRefPtr<CefDictionaryValue> Store::Dict(const std::string& key) {
  std::lock_guard<std::recursive_mutex> lk(mu_);
  if (!root_ || !root_->IsValid()) root_ = CefDictionaryValue::Create();
  if (!root_->HasKey(key) || root_->GetType(key) != VTYPE_DICTIONARY) root_->SetDictionary(key, CefDictionaryValue::Create());
  CefRefPtr<CefDictionaryValue> d = root_->GetDictionary(key);
  if (!d || !d->IsValid()) {
    d = CefDictionaryValue::Create();
    root_->SetDictionary(key, d);
  }
  return d;
}
void Store::Save() {
  std::lock_guard<std::recursive_mutex> lk(mu_);
  if (path_.empty()) return;
  if (!root_ || !root_->IsValid()) root_ = CefDictionaryValue::Create();
  CefRefPtr<CefValue> v = CefValue::Create();
  v->SetDictionary(root_->Copy(false));
  std::ofstream f(path_ + ".tmp", std::ios::binary | std::ios::trunc);
  if (!f) return;
  f << CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString();
  f.close();
  std::remove(path_.c_str());
  std::rename((path_ + ".tmp").c_str(), path_.c_str());
}

namespace {

std::string ToUrl(std::string t, const std::string& engine = "https://www.google.com/search?q=") {
  while (!t.empty() && t.front() == ' ') t.erase(t.begin());
  while (!t.empty() && t.back() == ' ') t.pop_back();
  if (t.empty()) return "";
  if (t.rfind("http://", 0) == 0 || t.rfind("https://", 0) == 0 || t.rfind("about:", 0) == 0) return t;
  const bool has_space = t.find(' ') != std::string::npos;
  const bool looks_host = t.find('.') != std::string::npos || t.rfind("localhost", 0) == 0;
  if (!has_space && looks_host) return "https://" + t;  // https first, never silently http
  return engine + PctEncode(t);
}

std::string HostOf(const std::string& u) {
  size_t a = u.find("://");
  if (a == std::string::npos) return "";
  a += 3;
  size_t e = u.find_first_of("/?#", a);
  std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.find(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  for (auto& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return h;
}
long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
bool IsWeb(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }

class DevToolsViewDel : public CefBrowserViewDelegate {
 public:
  explicit DevToolsViewDel(CefRefPtr<Shell> s) : shell_(s) {}
  CefSize GetPreferredSize(CefRefPtr<CefView>) override { return CefSize(1100, 720); }
  bool OnPopupBrowserViewCreated(CefRefPtr<CefBrowserView> opener, CefRefPtr<CefBrowserView> popup, bool is_devtools) override {
    if (!shell_) return false;
    if (is_devtools) { shell_->AttachDevToolsView(opener, popup); return true; }
    shell_->OpenTabWithView(popup, true);
    return true;
  }
  cef_runtime_style_t GetBrowserRuntimeStyle() override { return CEF_RUNTIME_STYLE_CHROME; }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(DevToolsViewDel);
};

class ChromeMv3ViewDel : public CefBrowserViewDelegate {
 public:
  explicit ChromeMv3ViewDel(CefRefPtr<Shell> s) : shell_(s) {}
  CefSize GetPreferredSize(CefRefPtr<CefView>) override { return CefSize(1180, 760); }
  cef_runtime_style_t GetBrowserRuntimeStyle() override { return CEF_RUNTIME_STYLE_CHROME; }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(ChromeMv3ViewDel);
};

class UiViewDel : public CefBrowserViewDelegate {
 public:
  UiViewDel(CefRefPtr<Shell> s, int w, int h, bool chrome = false) : shell_(s), w_(w), h_(h), chrome_(chrome) {}
  CefSize GetPreferredSize(CefRefPtr<CefView>) override { return CefSize(w_ < 0 ? shell_->SideWidth() : w_, chrome_ ? shell_->chrome_height() : h_); }
  CefRefPtr<CefBrowserViewDelegate> GetDelegateForPopupBrowserView(CefRefPtr<CefBrowserView>, const CefBrowserSettings&, CefRefPtr<CefClient>, bool is_devtools) override {
    if (is_devtools) return new DevToolsViewDel(shell_);
    return this;
  }
  bool OnPopupBrowserViewCreated(CefRefPtr<CefBrowserView> opener, CefRefPtr<CefBrowserView> popup, bool is_devtools) override {
    if (is_devtools) { shell_->AttachDevToolsView(opener, popup); return true; }
    if (shell_->next_popup_.window) { shell_->next_popup_.window = false; shell_->OpenPopupWindow(popup); return true; }   // sign-in window
    const int id = shell_->OpenTabWithView(popup, !shell_->SettingBool("open_links_in_background"));  // target=_blank / window.open becomes a tab
    shell_->InheritFromOpener(id, opener);   // a link opened from a private tab is a private tab too
    return true;
  }
  cef_runtime_style_t GetBrowserRuntimeStyle() override { return chrome_ ? CEF_RUNTIME_STYLE_ALLOY : CEF_RUNTIME_STYLE_CHROME; }
 private:
  CefRefPtr<Shell> shell_;
  int w_, h_;
  bool chrome_;
  IMPLEMENT_REFCOUNTING(UiViewDel);
};

// A sign-in pop-up ("Continue with Google"): a small window of its own whose page keeps window.opener, so the login can hand its result back.
class DevToolsPanelDel : public CefPanelDelegate {
 public:
  CefSize GetPreferredSize(CefRefPtr<CefView>) override { return CefSize(460, 100); }
  IMPLEMENT_REFCOUNTING(DevToolsPanelDel);
};

class DevToolsLifeSpan : public CefLifeSpanHandler {
 public:
  explicit DevToolsLifeSpan(CefRefPtr<Shell> s) : shell_(s) {}
  void OnAfterCreated(CefRefPtr<CefBrowser> b) override {
    if (!b || !b->GetHost()) return;
    platform::SetWindowIconFile(reinterpret_cast<void*>(b->GetHost()->GetWindowHandle()), platform::ExeDir() + "/assets/sps.ico");
  }
  bool DoClose(CefRefPtr<CefBrowser>) override { return false; }
  void OnBeforeClose(CefRefPtr<CefBrowser> b) override { if (shell_) shell_->DevToolsClosed(b); }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(DevToolsLifeSpan);
};

class DevToolsClient : public CefClient {
 public:
  explicit DevToolsClient(CefRefPtr<Shell> s) : life_(new DevToolsLifeSpan(s)) {}
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return life_; }
 private:
  CefRefPtr<DevToolsLifeSpan> life_;
  IMPLEMENT_REFCOUNTING(DevToolsClient);
};

class ChromeMv3LifeSpan : public CefLifeSpanHandler {
 public:
  explicit ChromeMv3LifeSpan(CefRefPtr<Shell> s) : shell_(s) {}
  void OnAfterCreated(CefRefPtr<CefBrowser> b) override {
    if (!b || !b->GetHost()) return;
    platform::SetWindowIconFile(reinterpret_cast<void*>(b->GetHost()->GetWindowHandle()), platform::ExeDir() + "/assets/sps.ico");
  }
  bool DoClose(CefRefPtr<CefBrowser>) override { return false; }
  void OnBeforeClose(CefRefPtr<CefBrowser> b) override { if (shell_ && b) shell_->PopupBrowserClosed(b); }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(ChromeMv3LifeSpan);
};

class ChromeMv3Display : public CefDisplayHandler {
 public:
  void OnTitleChange(CefRefPtr<CefBrowser> b, const CefString& title) override {
    if (!b || !b->GetHost()) return;
    const std::string base = title.ToString();
    const std::string branded = base.empty() ? "SPS Browser — Extensions (MV3)" : (base + " — SPS Browser Extensions (MV3)");
#if defined(_WIN32)
    HWND hwnd = reinterpret_cast<HWND>(b->GetHost()->GetWindowHandle());
    if (hwnd) SetWindowTextA(hwnd, branded.c_str());
#else
    (void)branded;
#endif
  }
  IMPLEMENT_REFCOUNTING(ChromeMv3Display);
};

class ChromeMv3Client : public CefClient {
 public:
  explicit ChromeMv3Client(CefRefPtr<Shell> s) : life_(new ChromeMv3LifeSpan(s)), disp_(new ChromeMv3Display()) {}
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return life_; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return disp_; }
 private:
  CefRefPtr<ChromeMv3LifeSpan> life_;
  CefRefPtr<ChromeMv3Display> disp_;
  IMPLEMENT_REFCOUNTING(ChromeMv3Client);
};

class PopupWinDel : public CefWindowDelegate {
 public:
  PopupWinDel(CefRefPtr<Shell> s, CefRefPtr<CefBrowserView> v, int w, int h, const std::string& title = "Sign in - SPS Browser", cef_runtime_style_t style = CEF_RUNTIME_STYLE_CHROME)
      : shell_(s), view_(v), w_(w), h_(h), title_(title), style_(style) {}
  void OnWindowCreated(CefRefPtr<CefWindow> w) override {
    if (!view_) return;
    w->AddChildView(view_);
    w->SetTitle(title_);
    w->CenterWindow(CefSize(w_, h_));
    w->Show();
    w->Activate();
  }
  CefSize GetPreferredSize(CefRefPtr<CefView>) override { return CefSize(w_, h_); }
  bool CanClose(CefRefPtr<CefWindow>) override { return true; }
  cef_runtime_style_t GetWindowRuntimeStyle() override { return style_; }
 private:
  CefRefPtr<Shell> shell_;
  CefRefPtr<CefBrowserView> view_;
  int w_, h_;
  std::string title_;
  cef_runtime_style_t style_;
  IMPLEMENT_REFCOUNTING(PopupWinDel);
};

class WindowDel : public CefWindowDelegate {
 public:
  WindowDel(CefRefPtr<Shell> s, CefRefPtr<CefPanel> root) : shell_(s), root_(root) {}
  void OnWindowCreated(CefRefPtr<CefWindow> w) override {
    shell_->SetWindow(w);
    w->AddChildView(root_);
    w->SetTitle("SPS Browser");
    const struct { int cmd, key; bool shift, ctrl, alt; } keys[] = {
        {Shell::kNewTab, 'T', false, true, false}, {Shell::kCloseTab, 'W', false, true, false}, {Shell::kFocusAddress, 'L', false, true, false},
        {Shell::kFocusAddress, 0x75 /*F6*/, false, false, false}, {Shell::kFocusAddress, 'D', false, false, true},
        {Shell::kReload, 'R', false, true, false}, {Shell::kReload, 0x74, false, false, false}, {Shell::kBack, 0x25, false, false, true},
        {Shell::kForward, 0x27, false, false, true}, {Shell::kDevTools, 0x7B, false, false, false}, {Shell::kTrust, 'Y', true, true, false},
        {Shell::kNextTab, 0x09, false, true, false}, {Shell::kPrevTab, 0x09, true, true, false}, {Shell::kBookmark, 'D', false, true, false},
        {Shell::kPrint, 'P', false, true, false}, {Shell::kHistory, 'H', false, true, false}, {Shell::kLab, 'L', true, true, false},
        {Shell::kAi, 'A', true, true, false}, {Shell::kReopen, 'T', true, true, false}, {Shell::kPrivate, 'N', true, true, false},
        {Shell::kFind, 'F', false, true, false}, {Shell::kZoomIn, 0xBB, false, true, false}, {Shell::kZoomOut, 0xBD, false, true, false},
        {Shell::kZoomReset, '0', false, true, false}, {Shell::kClearData, 0x2E, true, true, false}, {Shell::kDownloads, 'J', false, true, false},
        {Shell::kFullscreen, 0x7A, false, false, false}, {Shell::kPalette, 'K', false, true, false}, {Shell::kFocusMode, 'F', true, true, false}, {Shell::kHelpPage, 0x70 /*F1*/, false, false, false}, {Shell::kChromeMv3Win, 'E', true, true, false}, {Shell::kNewWindow, 'N', false, true, false},
        {Shell::kTab1 + 0, '1', false, true, false}, {Shell::kTab1 + 1, '2', false, true, false}, {Shell::kTab1 + 2, '3', false, true, false},
        {Shell::kTab1 + 3, '4', false, true, false}, {Shell::kTab1 + 4, '5', false, true, false}, {Shell::kTab1 + 5, '6', false, true, false},
        {Shell::kTab1 + 6, '7', false, true, false}, {Shell::kTab1 + 7, '8', false, true, false}, {Shell::kTab1 + 8, '9', false, true, false}};
    for (const auto& k : keys) w->SetAccelerator(k.cmd, k.key, k.shift, k.ctrl, k.alt, true);
    if (auto ov = shell_->overlay_view()) {
      shell_->SetOverlayController(w->AddOverlayView(ov, CEF_DOCKING_MODE_CUSTOM, true));
    }
    if (auto sf = shell_->side_fly_view()) {
      shell_->SetSideFlyController(w->AddOverlayView(sf, CEF_DOCKING_MODE_CUSTOM, false));
    }
    w->Show();
    shell_->Start();
  }
  bool OnAccelerator(CefRefPtr<CefWindow>, int id) override { shell_->Command(id); return true; }
  void OnWindowDestroyed(CefRefPtr<CefWindow>) override { shell_->OnWindowGone(); }
  bool CanClose(CefRefPtr<CefWindow>) override { return shell_->CanCloseAll(); }
  bool IsFrameless(CefRefPtr<CefWindow>) override { return shell_->Frameless(); }
  CefRect GetInitialBounds(CefRefPtr<CefWindow>) override { return CefRect(80, 60, 1360, 860); }
  cef_runtime_style_t GetWindowRuntimeStyle() override { return CEF_RUNTIME_STYLE_ALLOY; }
 private:
  CefRefPtr<Shell> shell_;
  CefRefPtr<CefPanel> root_;
  IMPLEMENT_REFCOUNTING(WindowDel);
};

class DevObserver : public CefDevToolsMessageObserver {
 public:
  explicit DevObserver(CefRefPtr<Shell> s) : shell_(s) {}
  void OnDevToolsMethodResult(CefRefPtr<CefBrowser>, int id, bool ok, const void* data, size_t size) override {
    shell_->OnDevResult(id, ok, std::string(static_cast<const char*>(data), size));
  }
 private:
  CefRefPtr<Shell> shell_;
  IMPLEMENT_REFCOUNTING(DevObserver);
};

class Client : public CefClient, public CefDisplayHandler, public CefLoadHandler, public CefRequestHandler, public CefDownloadHandler,
               public CefLifeSpanHandler, public CefFindHandler, public CefFocusHandler, public CefPermissionHandler, public CefResourceRequestHandler, public CefJSDialogHandler, public CefAudioHandler, public CefDragHandler, public CefContextMenuHandler {
 public:
  explicit Client(CefRefPtr<Shell> s) : shell_(s) {}
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
  CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return this; }
  CefRefPtr<CefAudioHandler> GetAudioHandler() override { return this; }
  CefRefPtr<CefDragHandler> GetDragHandler() override { return this; }
  // ---- right-click menu (like Chrome: page, link, image, selection, text field) ----
  enum { kCmLinkTab = MENU_ID_USER_FIRST + 1, kCmLinkWin, kCmLinkPriv, kCmLinkCopy, kCmLinkSave, kCmImgTab, kCmImgCopyUrl, kCmImgSave, kCmSearchSel, kCmSource, kCmInspect, kCmSavePage, kCmCopyPageUrl, kCmMediaUrl, kCmMediaSave };
  CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
  void OnBeforeContextMenu(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams> p, CefRefPtr<CefMenuModel> m) override {
    m->Clear();
    if (!shell_->ByBrowser(b)) return;   // our own bars and panels: no browser menu
    const int f = p->GetTypeFlags();
    const bool link = f & CM_TYPEFLAG_LINK, sel = f & CM_TYPEFLAG_SELECTION, edit = f & CM_TYPEFLAG_EDITABLE, media = f & CM_TYPEFLAG_MEDIA;
    const bool image = media && p->GetMediaType() == CM_MEDIATYPE_IMAGE;
    const bool av = media && (p->GetMediaType() == CM_MEDIATYPE_VIDEO || p->GetMediaType() == CM_MEDIATYPE_AUDIO);
    std::string seltxt = p->GetSelectionText().ToString();
    if (seltxt.size() > 40) seltxt = seltxt.substr(0, 37) + "...";
    if (edit) {
      const int ef = p->GetEditStateFlags();
      m->AddItem(MENU_ID_UNDO, "Undo"); m->SetEnabled(MENU_ID_UNDO, ef & CM_EDITFLAG_CAN_UNDO);
      m->AddItem(MENU_ID_REDO, "Redo"); m->SetEnabled(MENU_ID_REDO, ef & CM_EDITFLAG_CAN_REDO);
      m->AddSeparator();
      m->AddItem(MENU_ID_CUT, "Cut"); m->SetEnabled(MENU_ID_CUT, ef & CM_EDITFLAG_CAN_CUT);
      m->AddItem(MENU_ID_COPY, "Copy"); m->SetEnabled(MENU_ID_COPY, ef & CM_EDITFLAG_CAN_COPY);
      m->AddItem(MENU_ID_PASTE, "Paste"); m->SetEnabled(MENU_ID_PASTE, ef & CM_EDITFLAG_CAN_PASTE);
      m->AddItem(MENU_ID_DELETE, "Delete"); m->SetEnabled(MENU_ID_DELETE, ef & CM_EDITFLAG_CAN_DELETE);
      m->AddSeparator();
      m->AddItem(MENU_ID_SELECT_ALL, "Select all");
      if (sel) { m->AddSeparator(); m->AddItem(kCmSearchSel, "Search the web for \"" + seltxt + "\""); }
    } else {
      if (link) {
        m->AddItem(kCmLinkTab, "Open link in new tab");
        m->AddItem(kCmLinkWin, "Open link in new window");
        m->AddItem(kCmLinkPriv, "Open link in private tab");
        m->AddSeparator();
        m->AddItem(kCmLinkSave, "Save link as...");
        m->AddItem(kCmLinkCopy, "Copy link address");
        m->AddSeparator();
      }
      if (image) {
        m->AddItem(kCmImgTab, "Open image in new tab");
        m->AddItem(kCmImgSave, "Save image as...");
        m->AddItem(kCmImgCopyUrl, "Copy image address");
        m->AddSeparator();
      }
      if (av) {
        m->AddItem(kCmMediaSave, "Save video/audio as...");
        m->AddItem(kCmMediaUrl, "Copy video/audio address");
        m->AddSeparator();
      }
      if (sel) {
        m->AddItem(MENU_ID_COPY, "Copy");
        m->AddItem(kCmSearchSel, "Search the web for \"" + seltxt + "\"");
        m->AddSeparator();
      }
      if (!link && !image && !av && !sel) {
        m->AddItem(MENU_ID_BACK, "Back"); m->SetEnabled(MENU_ID_BACK, b->CanGoBack());
        m->AddItem(MENU_ID_FORWARD, "Forward"); m->SetEnabled(MENU_ID_FORWARD, b->CanGoForward());
        m->AddItem(MENU_ID_RELOAD, "Reload");
        m->AddSeparator();
        m->AddItem(kCmSavePage, "Save page as...");
        m->AddItem(MENU_ID_PRINT, "Print...");
        m->AddItem(kCmCopyPageUrl, "Copy page address");
        m->AddSeparator();
        m->AddItem(MENU_ID_SELECT_ALL, "Select all");
        m->AddSeparator();
      }
      m->AddItem(kCmSource, "View page source");
    }
    m->AddItem(kCmInspect, "Inspect");
  }
  bool OnContextMenuCommand(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams> p, int id, EventFlags) override {
    Shell::Tab* t = shell_->ByBrowser(b);
    const bool priv = t && t->priv;
    switch (id) {
      case kCmLinkTab: shell_->OpenTab(p->GetLinkUrl().ToString(), true, priv); return true;
      case kCmLinkWin: shell_->NewWindow(p->GetLinkUrl().ToString()); return true;
      case kCmLinkPriv: shell_->OpenTab(p->GetLinkUrl().ToString(), true, true); return true;
      case kCmLinkCopy: platform::SetClipboardText(p->GetUnfilteredLinkUrl().ToString()); return true;
      case kCmLinkSave: b->GetHost()->StartDownload(p->GetLinkUrl()); return true;
      case kCmImgTab: shell_->OpenTab(p->GetSourceUrl().ToString(), true, priv); return true;
      case kCmImgCopyUrl: case kCmMediaUrl: platform::SetClipboardText(p->GetSourceUrl().ToString()); return true;
      case kCmImgSave: case kCmMediaSave: b->GetHost()->StartDownload(p->GetSourceUrl()); return true;
      case kCmSearchSel: shell_->OpenSearchTab(p->GetSelectionText().ToString()); return true;
      case kCmSavePage: b->GetHost()->StartDownload(p->GetPageUrl()); return true;
      case kCmCopyPageUrl: platform::SetClipboardText(p->GetPageUrl().ToString()); return true;
      case kCmSource: shell_->OpenTab("view-source:" + p->GetPageUrl().ToString(), true, priv); return true;
      case kCmInspect: shell_->InspectAt(b, p->GetXCoord(), p->GetYCoord()); return true;
      default: return false;   // Back, Forward, Reload, Print, Cut, Copy, Paste ...: the engine does them
    }
  }
  // the tab strip of the toolbar view is the window's title bar (-webkit-app-region: drag in chrome.html)
  void OnDraggableRegionsChanged(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, const std::vector<CefDraggableRegion>& regions) override { shell_->SetDragRegions(b, regions); }
  // audio indicator: which tab is making sound
  bool GetAudioParameters(CefRefPtr<CefBrowser>, CefAudioParameters&) override { return false; }   // false = the sound plays normally (true would capture it and play nothing)
  void OnAudioStreamStarted(CefRefPtr<CefBrowser> b, const CefAudioParameters&, int) override { shell_->SetAudible(b, true); }
  void OnAudioStreamPacket(CefRefPtr<CefBrowser>, const float**, int, int64_t) override {}
  void OnAudioStreamStopped(CefRefPtr<CefBrowser> b) override { shell_->SetAudible(b, false); }
  void OnAudioStreamError(CefRefPtr<CefBrowser>, const CefString&) override {}
  void OnStatusMessage(CefRefPtr<CefBrowser> b, const CefString& value) override { if (shell_->IsActiveBrowser(b)) shell_->OnLinkHover(value.ToString()); }
  void OnFullscreenModeChange(CefRefPtr<CefBrowser> b, bool fullscreen) override { shell_->OnHtmlFullscreen(b, fullscreen); }
  bool OnJSDialog(CefRefPtr<CefBrowser> b, const CefString& origin, JSDialogType type, const CefString& text, const CefString& def, CefRefPtr<CefJSDialogCallback> cb, bool&) override {
    return shell_->OnJsDialog(b, origin, static_cast<int>(type), text, def, cb);
  }
  bool OnBeforeUnloadDialog(CefRefPtr<CefBrowser>, const CefString&, bool, CefRefPtr<CefJSDialogCallback> cb) override { cb->Continue(true, ""); return true; }
  CefRefPtr<CefFindHandler> GetFindHandler() override { return this; }
  CefRefPtr<CefFocusHandler> GetFocusHandler() override { return this; }
  void OnGotFocus(CefRefPtr<CefBrowser> b) override { if (shell_->OverlayOpen() && shell_->ByBrowser(b)) shell_->HideOverlay(true); }
  CefRefPtr<CefPermissionHandler> GetPermissionHandler() override { return this; }

  // ---- native YouTube JSON response filter (strips adPlacements / playerAds / adSlots before renderer sees them) ----
  class YoutubeJsonResponseFilter : public CefResponseFilter {
   public:
    bool InitFilter() override { return true; }
    FilterStatus Filter(void* data_in, size_t data_in_size, size_t& data_in_read,
                        void* data_out, size_t data_out_size, size_t& data_out_written) override {
      data_in_read = 0;
      data_out_written = 0;
      if (!data_out || data_out_size == 0) return RESPONSE_FILTER_NEED_MORE_DATA;

      if (data_in && data_in_size > 0) {
        // Buffer incoming JSON up to 16 MB. If exceeded, flush without buffering more.
        if (buf_.size() + data_in_size <= kMaxBufBytes) {
          buf_.append(static_cast<const char*>(data_in), data_in_size);
          data_in_read = data_in_size;
          return RESPONSE_FILTER_NEED_MORE_DATA;
        }
        // Oversized response: pass through remaining data unchanged.
        if (!processed_) {
          processed_ = true;
          out_ = std::move(buf_);
        }
        const size_t n = std::min(data_in_size, data_out_size);
        std::copy_n(static_cast<const char*>(data_in), n, static_cast<char*>(data_out));
        data_in_read = n;
        data_out_written = n;
        return RESPONSE_FILTER_NEED_MORE_DATA;
      }

      // End of input stream: strip YouTube ad keys once, then drain output buffer.
      if (!processed_) {
        processed_ = true;
        if (!buf_.empty() && (buf_[0] == '{' || buf_[0] == '[' || buf_[0] == ' ' || buf_[0] == '\n' || buf_[0] == '\t')) {
          out_ = sps::yt::StripYoutubeAdJson(buf_);
        } else {
          out_ = std::move(buf_);
        }
        buf_.clear();
      }
      if (out_pos_ < out_.size()) {
        const size_t rem = out_.size() - out_pos_;
        const size_t n = std::min(rem, data_out_size);
        std::copy_n(out_.data() + out_pos_, n, static_cast<char*>(data_out));
        out_pos_ += n;
        data_out_written = n;
        return out_pos_ < out_.size() ? RESPONSE_FILTER_NEED_MORE_DATA : RESPONSE_FILTER_DONE;
      }
      return RESPONSE_FILTER_DONE;
    }

   private:
    static constexpr size_t kMaxBufBytes = 4u * 1024u * 1024u;
    std::string buf_, out_;
    size_t out_pos_ = 0;
    bool processed_ = false;
    IMPLEMENT_REFCOUNTING(YoutubeJsonResponseFilter);
  };

  bool YoutubeShieldActive(CefRefPtr<CefBrowser> b, const std::string& top) const {
    return b && shell_->Setting("youtube_shield", true) && shell_->AdBlockEnabledFor(top) && shell_->SiteMode(top, "adblock") != "off" && sps::yt::IsYoutubeHost(top);
  }

  // ---- ad / tracker blocking (sub-resources only; the page itself is never blocked here) ----
  CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool, const CefString&, bool&) override { return this; }
  ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> fr, CefRefPtr<CefRequest> req, CefRefPtr<CefCallback>) override {
    if (shell_->SafePlayerOn()) {   // Safe video player: YouTube Restricted Mode for every YouTube request, adult hosts never load as sub-resources
      const std::string su = req->GetURL();
      if (IsWeb(su)) {
        const std::string sh = HostOf(su);
        if (SafeIsYoutube(sh)) req->SetHeaderByName("YouTube-Restrict", "Strict", true);
        if (req->GetResourceType() != RT_MAIN_FRAME && SafeIsAdult(sh)) { shell_->CountBlocked(b); return RV_CANCEL; }
      }
    }
    if (req->GetResourceType() == RT_MAIN_FRAME) return RV_CONTINUE;  // pages are checked in OnBeforeBrowse (lockdown, threats)
    if (shell_->RequestPolicy(b, fr, req)) return RV_CANCEL;           // security settings: local->remote, ETag tracking, mixed media
    const std::string url = req->GetURL();
    Shell::Tab* t = shell_->ByBrowser(b);
    if (!t || !t->internal.empty()) return RV_CONTINUE;
    if (!IsWeb(url) && url.rfind("ws", 0) != 0) return RV_CONTINUE;
    const std::string top = HostOf(t->url);
    // Core YouTube video/audio chunks (googlevideo.com/videoplayback) must always pass through.
    if (sps::yt::IsYoutubeHost(top) && sps::yt::IsYoutubeVideoChunkUrl(url)) return RV_CONTINUE;
    // Ad-status / ad-bait endpoints on YouTube are answered with a clean 200 OK stub in GetResourceHandler
    // instead of a hard RV_CANCEL network error (which triggers YouTube's anti-adblock onerror check).
    if (YoutubeShieldActive(b, top) && sps::yt::IsYoutubeAdStubUrl(url, nullptr, nullptr)) return RV_CONTINUE;
    if ((req->GetResourceType() == RT_PING || req->GetResourceType() == RT_CSP_REPORT) && shell_->AdBlockEnabledFor(top) && shell_->SiteMode(top, "adblock") != "off") {
      shell_->CountBlocked(b, url);
      return RV_CANCEL;
    }
    std::string reason;
    // lockdown + per-site switches + strict ABP/uBO engine (Rust)
    if (shell_->FilterRequest(url, top, req->GetResourceType(), false, t->priv, &reason) != Shell::RequestVerdict::kAllow) { shell_->CountBlocked(b, url); return RV_CANCEL; }
    // plain host lists (hosts files)
    if (IsWeb(url) && shell_->AdBlockEnabledFor(top) && shell_->SiteMode(top, "adblock") != "off" && ShouldBlock(url, top)) { shell_->CountBlocked(b, url); return RV_CANCEL; }
    return RV_CONTINUE;
  }

  CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> req) override {
    Shell::Tab* t = shell_->ByBrowser(b);
    if (!t || !t->internal.empty() || req->GetResourceType() == RT_MAIN_FRAME) return nullptr;
    const std::string top = HostOf(t->url);
    if (!YoutubeShieldActive(b, top)) return nullptr;
    const std::string url = req->GetURL();
    std::string mime, body;
    if (sps::yt::IsYoutubeAdStubUrl(url, &mime, &body)) {
      shell_->CountBlocked(b, url);
      CefResponse::HeaderMap headers;
      headers.emplace("Cache-Control", "no-store");
      headers.emplace("Content-Length", std::to_string(body.size()));
      CefRefPtr<CefStreamReader> stream = CefStreamReader::CreateForData(const_cast<char*>(body.data()), body.size());
      return new CefStreamResourceHandler(200, "OK", mime, headers, stream);
    }
    return nullptr;
  }

  CefRefPtr<CefResponseFilter> GetResourceResponseFilter(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> req, CefRefPtr<CefResponse> resp) override {
    Shell::Tab* t = shell_->ByBrowser(b);
    if (!t || !t->internal.empty() || req->GetResourceType() == RT_MAIN_FRAME) return nullptr;
    const std::string top = HostOf(t->url);
    if (!YoutubeShieldActive(b, top)) return nullptr;
    // Only filter JSON API responses so binary, media, script, or HTML streams never buffer or lag.
    if (resp) {
      const std::string mime = sps::yt::Lower(resp->GetMimeType().ToString());
      if (!mime.empty() && mime.find("json") == std::string::npos) return nullptr;
    }
    const std::string url = req->GetURL();
    if (sps::yt::IsYoutubeAdApiUrl(url)) return new YoutubeJsonResponseFilter();
    return nullptr;
  }

  bool OnResourceResponse(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> req, CefRefPtr<CefResponse> resp) override {
    shell_->ResponsePolicy(b, req, resp);   // HSTS memory
    return false;
  }
  void OnLoadError(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, ErrorCode code, const CefString& text, const CefString& url) override {
    shell_->OnLoadFailed(b, f, static_cast<int>(code), text.ToString(), url.ToString());   // SPS error pages (custom_error_pages / error_pages)
  }
  bool OnCertificateError(CefRefPtr<CefBrowser> b, cef_errorcode_t err, const CefString& url, CefRefPtr<CefSSLInfo>, CefRefPtr<CefCallback> cb) override {
    const std::string u = url.ToString();
    const bool ok = shell_->CertificateDecision(b, static_cast<int>(err), u, std::find(allowed_.begin(), allowed_.end(), HostOf(u)) != allowed_.end());
    if (ok) cb->Continue(); else cb->Cancel();
    return true;
  }
  void OnLoadStart(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, TransitionType) override { shell_->OnFrameLoadStart(b, f); }
  void OnLoadEnd(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, int) override { shell_->OnFrameLoadEnd(b, f); }
  void OnFindResult(CefRefPtr<CefBrowser>, int, int count, const CefRect&, int active, bool) override { shell_->OnFind(count, active); }
  bool OnShowPermissionPrompt(CefRefPtr<CefBrowser> b, uint64_t, const CefString& origin, uint32_t mask, CefRefPtr<CefPermissionPromptCallback> cb) override {
    return shell_->OnPermission(b, origin, mask, false, [cb](bool allow) { cb->Continue(allow ? CEF_PERMISSION_RESULT_ACCEPT : CEF_PERMISSION_RESULT_DENY); });
  }
  bool OnRequestMediaAccessPermission(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame>, const CefString& origin, uint32_t mask, CefRefPtr<CefMediaAccessCallback> cb) override {
    return shell_->OnPermission(b, origin, mask, true, [cb, mask](bool allow) { if (allow) cb->Continue(mask); else cb->Cancel(); });
  }

  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefProcessId src, CefRefPtr<CefProcessMessage> m) override {
    if (m->GetName() == "sps_pw") {
      CefRefPtr<CefListValue> a = m->GetArgumentList();
      if (a->GetSize() == 3) shell_->OnPasswordSeen(b, b->GetMainFrame()->GetURL(), a->GetString(1), a->GetString(2));  // origin comes from the browser, never from the renderer
      return true;
    }
    if (m->GetName() == "sps_cmd") {
      CefRefPtr<CefListValue> a = m->GetArgumentList();
      if (a->GetSize() == 1 && f && f->IsMain()) shell_->OnPageCommand(b, a->GetString(0));
      return true;
    }
    return shell_->router() && shell_->router()->OnProcessMessageReceived(b, f, src, m);
  }
  void OnAfterCreated(CefRefPtr<CefBrowser> b) override {
    // DevTools, extension pop-ups and other extra windows would show the engine's default icon: give them the SPS logo
    if (!b || !b->GetHost()) return;
    const std::string dir = platform::ExeDir();
    if (CefRefPtr<CefBrowserView> bv = CefBrowserView::GetForBrowser(b)) {
      if (CefRefPtr<CefWindow> win = bv->GetWindow()) {
        CefRefPtr<CefImage> icon = CefImage::CreateImage();
        std::ifstream f(dir + "/assets/logo_256.png", std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string png = ss.str();
        if (!png.empty() && icon->AddPNG(1.0f, png.data(), png.size())) { win->SetWindowIcon(icon); win->SetWindowAppIcon(icon); }
      }
    }
    platform::SetWindowIconFile(reinterpret_cast<void*>(b->GetHost()->GetWindowHandle()), dir + "/assets/sps.ico");
  }
  // A tab was closed (not the window): without this, the default (false) makes CEF send a close request to the whole window as soon as the tab is
  // ready to close - possibly seconds later, after the guard in CanCloseAll has expired - and the browser closes, freezes and crashes with every tab inside.
  bool DoClose(CefRefPtr<CefBrowser> b) override { if (shell_->IsDevToolsBrowser(b) || shell_->IsPopupWinBrowser(b)) return false; return !shell_->WindowCloseRequested(); }
  void OnBeforeClose(CefRefPtr<CefBrowser> b) override { if (shell_->IsDevToolsBrowser(b)) shell_->DevToolsClosed(b); if (shell_->IsPopupWinBrowser(b)) shell_->PopupBrowserClosed(b); if (auto r = shell_->router()) r->OnBeforeClose(b); }   // router_ is already gone when the window closed first (crash at every quit)

  void OnAddressChange(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, const CefString& url) override {
    if (!f->IsMain()) return;
    const std::string u = url;
    Shell::Tab* t = shell_->ByBrowser(b);
    if (!t) return;
    if (u.rfind("data:", 0) == 0) return;  // built-in warning/about pages keep the label we set
    t->url = u;
    if (u.rfind(shell_->ui_prefix(), 0) == 0) {
      const std::string own = internal::PageNameFromUrl(shell_->ui_prefix(), u);
      t->internal = u.rfind(shell_->ui_prefix() + "settings.html", 0) == 0 ? "settings" : u.rfind(shell_->ui_prefix() + "print.html", 0) == 0 ? "print" : !own.empty() ? own : "newtab";
      t->check = PageCheck();
    }
    else { t->internal.clear(); t->check = CheckPage(u); }
    shell_->PushState();
  }
  void OnTitleChange(CefRefPtr<CefBrowser> b, const CefString& title) override {
    if (auto* t = shell_->ByBrowser(b)) { if (t->internal != "warning" && t->internal != "about") t->title = title; shell_->PushState(); }
  }
  void OnFaviconURLChange(CefRefPtr<CefBrowser> b, const std::vector<CefString>& icons) override {
    if (auto* t = shell_->ByBrowser(b)) { t->favicon = icons.empty() ? "" : icons[0].ToString(); shell_->PushState(); }
  }
  void OnLoadingStateChange(CefRefPtr<CefBrowser> b, bool loading, bool back, bool fwd) override {
    if (auto* t = shell_->ByBrowser(b)) {
      const bool done = t->loading && !loading;
      t->loading = loading; t->can_back = back; t->can_fwd = fwd;
      if (done) { shell_->RecordVisit(t); shell_->AfterLoad(t); }
      shell_->PushState();
    }
  }

  // Look-alike protection happens BEFORE any request leaves the machine.
  void OnRenderProcessTerminated(CefRefPtr<CefBrowser> b, TerminationStatus status, int error_code, const CefString& error_string) override {
    shell_->OnTabCrashed(b, static_cast<int>(status), error_string.ToString());
  }
  bool OnBeforeBrowse(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefRequest> req, bool user_gesture, bool is_redirect) override {
    if (auto r = shell_->router()) r->OnBeforeBrowse(b, f);
    if (f && f->IsMain() && req) {
      const std::string nav_url = req->GetURL().ToString();
      static const std::pair<const char*, const char*> kChromeToSps[] = {
        {"chrome://settings",   "sps://settings"},
        {"chrome://history",    "sps://history"},
        {"chrome://downloads",  "sps://downloads"},
        {"chrome://bookmarks",  "sps://bookmark-manager"},
        {"chrome://newtab",     "sps://newtab"},
        {"chrome://flags",      "sps://controls"},
        {"chrome://version",    "sps://version"},
      };
      for (const auto& [src, dst] : kChromeToSps) {
        if (nav_url.rfind(src, 0) == 0) {
          shell_->OpenInternal(dst);
          return true;
        }
      }
    }
    if (!f->IsMain()) {
      const std::string su = req->GetURL();
      if (internal::IsSpsUrl(su)) {
        const std::string fu = f->GetURL().ToString();
        const std::string up = shell_->ui_prefix();
        if (!up.empty() && fu.rfind(up, 0) == 0 && (shell_->IsTrusted(b) || (shell_->ByBrowser(b) && !shell_->ByBrowser(b)->internal.empty()))) {
          CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string u) { s->OpenInternal(u); }, CefRefPtr<Shell>(shell_), su));
        }
        return true;
      }
      return IsWeb(su) && shell_->NavigationPolicy(b, f, su, user_gesture, is_redirect, std::find(allowed_.begin(), allowed_.end(), HostOf(su)) != allowed_.end());
    }
    Shell::Tab* t = shell_->ByBrowser(b);
    if (!t) return false;
    const std::string url = req->GetURL();
    if (internal::IsSpsUrl(url)) {
      // sps:// links work only from our own pages (new tab, support, ...); a web page can never open an internal page or trigger lockdown.
      if (!t->internal.empty()) {
        CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string u) { s->OpenInternal(u); }, CefRefPtr<Shell>(shell_), url));
      }
      return true;  // the engine never tries to load an sps: address itself
    }
    if (url.rfind(kBackScheme, 0) == 0) {
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int id) {
        if (auto* tab = s->ById(id)) { auto br = s->BrowserOf(tab); if (br && br->CanGoBack()) br->GoBack(); else if (br) br->GetMainFrame()->LoadURL(s->ui_prefix() + "newtab.html"); }
      }, CefRefPtr<Shell>(shell_), t->id));
      return true;
    }
    if (url.rfind(kProceedScheme, 0) == 0) {
      const std::string target = PctDecode(url.substr(std::string(kProceedScheme).size()));
      if (IsWeb(target)) { allowed_.push_back(HostOf(target)); b->GetMainFrame()->LoadURL(target); }
      return true;
    }
    if (!IsWeb(url)) return false;
    if (shell_->NavigationPolicy(b, f, url, user_gesture, is_redirect, std::find(allowed_.begin(), allowed_.end(), HostOf(url)) != allowed_.end())) return true;
    {
      std::string why;
      const auto v = shell_->FilterRequest(url, "", RT_MAIN_FRAME, true, t->priv, &why);
      if (v == Shell::RequestVerdict::kUpgrade) {
        CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u) {
          if (auto* tab = s->ById(tid)) if (auto br = s->BrowserOf(tab)) br->GetMainFrame()->LoadURL("https" + u.substr(4));
        }, CefRefPtr<Shell>(shell_), t->id, url));
        return true;
      }
      if (v == Shell::RequestVerdict::kBlock) {
        CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u, std::string j) {
          if (auto* tab = s->ById(tid)) s->ShowLockdownPage(tab, u, j);
        }, CefRefPtr<Shell>(shell_), t->id, url, why));
        return true;
      }
    }
    if (shell_->SafePlayerOn() || shell_->SettingBool("force_safe_search")) {   // SafeSearch on Google / Bing / DuckDuckGo (setting force_safe_search or Safe video player); adult sites only with the player
      const std::string red = SafeSearchRedirect(url);
      if (!red.empty()) {
        CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u) { if (auto* tab = s->ById(tid)) if (auto br = s->BrowserOf(tab)) br->GetMainFrame()->LoadURL(u); }, CefRefPtr<Shell>(shell_), t->id, red));
        return true;
      }
      if (shell_->SafePlayerOn() && SafeIsAdult(HostOf(url))) {
        CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u) {
          if (auto* tab = s->ById(tid)) { s->ShowInternalPage(tab, "warning", "Blocked by Safe video player", SafePlayerHtml(u)); tab->check.level = Level::kHigh; tab->check.first_line = "Blocked by Safe video player"; s->PushState(); }
        }, CefRefPtr<Shell>(shell_), t->id, url));
        return true;
      }
    }
    if (shell_->ThreatCheck(url) && std::find(allowed_.begin(), allowed_.end(), HostOf(url)) == allowed_.end()) {
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u) {
        if (auto* tab = s->ById(tid)) { tab->pending_url = u; s->ShowInternalPage(tab, "warning", "Dangerous site blocked", ThreatHtml(u)); tab->check.level = Level::kHigh; tab->check.first_line = "Known malware / phishing address"; s->PushState(); }
      }, CefRefPtr<Shell>(shell_), t->id, url));
      return true;
    }
    if (!shell_->Setting("block_credential_harvesting", true)) return false;
    const PageCheck pc = CheckPage(url);
    if (pc.level == Level::kHigh && std::find(allowed_.begin(), allowed_.end(), pc.host) == allowed_.end()) {
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, int tid, std::string u) {
        if (auto* tab = s->ById(tid)) s->ShowWarning(tab, u);
      }, CefRefPtr<Shell>(shell_), t->id, url));
      return true;  // cancelled: nothing was requested from the fake site
    }
    return false;
  }

  bool OnBeforeDownload(CefRefPtr<CefBrowser> db, CefRefPtr<CefDownloadItem> item, const CefString& name, CefRefPtr<CefBeforeDownloadCallback> cb) override {
    bool handled = true;
    if (Shell::Tab* dt = shell_->ByBrowser(db)) if (dt->untrusted) { shell_->Notice("Download blocked", UntrustedDownloadNote(HostOf(dt->url)), true); shell_->LogEvent("download", HostOf(dt->url), "blocked: untrusted-site sandbox"); return true; }
    shell_->OnDownloadStarted(item, cb, name, &handled);
    return handled;
  }
  void OnDownloadUpdated(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> cb) override { shell_->OnDownloadChanged(item, cb); }
  bool OnBeforePopup(CefRefPtr<CefBrowser> pb, CefRefPtr<CefFrame> pframe, int, const CefString& target_url, const CefString&, cef_window_open_disposition_t disp, bool gesture,
                     const CefPopupFeatures& feat, CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&, CefRefPtr<CefDictionaryValue>& extra,
                     bool*) override {
    { Shell::Tab* opener = shell_->ByBrowser(pb); extra = shell_->ExtraInfoFor("", opener && opener->priv); }
    if (Shell::Tab* pt = shell_->ByBrowser(pb)) {
      if (pt->untrusted) return true;   // untrusted-site sandbox: no pop-ups at all
      // The Chrome Web Store's own "Add to Chrome" button opens a bare engine window that cannot install anything: install into this browser instead
      // (the store opens it after its own network call, so the click's "user gesture" may already be gone: do not require it)
      if (shell_->InstallFromStorePage(pt->url)) return true;
      if (pframe && shell_->InstallFromStorePage(pframe->GetURL().ToString())) return true;
      {   // any other bare window opened by a Web Store page (its own add/remove dialog) is useless here: do not show an engine window
        std::string pu = pt->url;
        for (auto& ch : pu) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string tu = target_url.ToString();
        if ((pu.find("chromewebstore.google.com") != std::string::npos || pu.find("chrome.google.com/webstore") != std::string::npos) &&
            (tu.empty() || tu == "about:blank")) return true;
      }
    }
    const bool blocked = !gesture && shell_->Setting("block_popups", true);  // pop-up blocker: only user-initiated windows open
    if (!blocked) {
      // a window.open() with a size, or a known sign-in address, is a login pop-up: it gets its own window
      std::string tl = target_url.ToString();
      for (char& ch : tl) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      static const char* kAuth[] = {"accounts.google.com/", "login.microsoftonline.com/", "login.live.com/", "appleid.apple.com/auth", "github.com/login/oauth", "facebook.com/dialog/oauth", "facebook.com/v", "discord.com/oauth2", "discord.com/api/oauth2", "api.twitter.com/oauth", "twitter.com/i/oauth", "x.com/i/oauth", "id.twitch.tv/oauth2", "slack.com/oauth", "auth0.com/authorize", "/oauth2/authorize", "/oauth/authorize"};
      bool auth = false;
      for (const char* k : kAuth) if (tl.find(k) != std::string::npos) { auth = true; break; }
      const bool sized = disp == CEF_WOD_NEW_POPUP || feat.widthSet || feat.heightSet;
      if ((sized || auth) && IsWeb(tl)) {
        shell_->next_popup_.window = true;
        shell_->next_popup_.w = feat.widthSet && feat.width >= 360 && feat.width <= 1100 ? feat.width : 500;
        shell_->next_popup_.h = feat.heightSet && feat.height >= 400 && feat.height <= 1000 ? feat.height : 700;
      }
    }
    return blocked;
  }

 private:
  CefRefPtr<Shell> shell_;   // keeps the window object alive while its browsers are still closing (a raw pointer here crashed when the last tab was closed)
  std::vector<std::string> allowed_;
  IMPLEMENT_REFCOUNTING(Client);
};

}  // namespace

// ───────────────────────── Shell ─────────────────────────
namespace {
std::function<void(const std::string&)> g_after_pick;      // what to do once a profile was picked at start-up
std::vector<Shell*> g_shells;               // every open window (UI thread only)

std::vector<CefRefPtr<Shell>> g_keep;       // owns the extra windows
}  // namespace

Shell::Shell(const std::string& start_url, const std::string& v, const std::string& exe_dir, const std::string& data_dir, int cdp_port, std::shared_ptr<Store> shared)
    : start_url_(start_url), app_version_(v), exe_dir_(exe_dir), data_dir_(data_dir), ui_prefix_(platform::FileUrl(exe_dir + "/ui/")),
      cdp_port_(cdp_port), store_sp_(shared ? shared : std::make_shared<Store>()), store_(*store_sp_) {
  sibling_ = shared != nullptr;
}

std::string Shell::EngineText() const {
  return std::string("Chromium ") + std::to_string(CHROME_VERSION_MAJOR) + "." + std::to_string(CHROME_VERSION_MINOR) + "." +
         std::to_string(CHROME_VERSION_BUILD) + "." + std::to_string(CHROME_VERSION_PATCH) + " (CEF " + CEF_VERSION + ", Safety core " + SafetyVersion() + ")";
}

void Shell::SetWindow(CefRefPtr<CefWindow> w) {
  window_ = w;
  platform::StyleWindow(reinterpret_cast<void*>(w->GetWindowHandle()));
  CefRefPtr<CefImage> icon = CefImage::CreateImage();
  std::ifstream f(exe_dir_ + "/assets/logo_256.png", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string png = ss.str();
  if (!png.empty() && icon->AddPNG(1.0f, png.data(), png.size())) { w->SetWindowIcon(icon); w->SetWindowAppIcon(icon); }
}

class OverlayContextHandler : public CefRequestContextHandler {
 public:
  void OnRequestContextInitialized(CefRefPtr<CefRequestContext> ctx) override {
    if (!ctx) return;
    CefString err;
    auto b = [](bool v) { auto x = CefValue::Create(); x->SetBool(v); return x; };
    ctx->SetPreference("webkit.webprefs.allow_file_access_from_file_urls", b(true), err);
    ctx->SetPreference("webkit.webprefs.allow_universal_access_from_file_urls", b(true), err);
    ctx->SetPreference("webkit.webprefs.local_storage_enabled", b(true), err);
  }
  IMPLEMENT_REFCOUNTING(OverlayContextHandler);
};

void Shell::Create() {
  CEF_REQUIRE_UI_THREAD();
  g_shells.push_back(this);
  if (!sibling_) {
    const std::string key = (profile_.empty() || profile_ == "Default") ? "" : profile_;
    const std::string pdir = ProfileDataDir();
    std::error_code ec;
    fs::create_directories(pdir, ec);
    store_.Load(pdir + "/store.json");
    GlobalProfileStores()[key] = store_sp_;
    if (!key.empty()) (void)StoreForProfile("");
  }
  client_ = new Client(this);
  CefMessageRouterConfig cfg;
  router_ = CefMessageRouterBrowserSide::Create(cfg);
  router_->AddHandler(this, false);
  session_seed_ = static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff) | 1u;
  if (!sibling_) { SyncLockdown(); FilterLoadBuiltin(); ReloadFilters(); LoadExtensions(); VpnStartup(); }   // VPN first: the proxy preference below needs the gateway port
  ApplyPreferences();

  CefBrowserSettings bs;
  bs.background_color = CefColorSetARGB(255, 233, 236, 242);
  chrome_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "chrome.html", bs, nullptr, nullptr, new UiViewDel(this, 100, 90, true));
  CefRequestContextSettings ov_rs;
  CefRefPtr<CefRequestContext> ov_ctx = CefRequestContext::CreateContext(ov_rs, new OverlayContextHandler());
  overlay_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "overlay.html", bs, nullptr, ov_ctx, new UiViewDel(this, 400, 400));
  overlay_view_->SetVisible(false);
  panel_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "panel.html", bs, nullptr, nullptr, new UiViewDel(this, 392, 100));
  wp_view_ = CefBrowserView::CreateBrowserView(client_, "about:blank", bs, nullptr, nullptr, new UiViewDel(this, 420, 100));
  wp_view_->SetVisible(false);
  side_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "side.html", bs, nullptr, nullptr, new UiViewDel(this, -1, 100));
  side_fly_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "side.html#fly", bs, nullptr, nullptr, new UiViewDel(this, 230, 100));
  side_fly_view_->SetVisible(false);
  status_view_ = CefBrowserView::CreateBrowserView(client_, ui_prefix_ + "status.html", bs, nullptr, nullptr, new UiViewDel(this, 100, 26));
  content_ = CefPanel::CreatePanel(nullptr);
  CefBoxLayoutSettings crow;
  crow.horizontal = true;
  content_layout_ = content_->SetToBoxLayout(crow);

  CefBoxLayoutSettings col;
  col.horizontal = false;
  root_ = CefPanel::CreatePanel(nullptr);
  CefBoxLayoutSettings row;
  row.horizontal = true;
  body_ = CefPanel::CreatePanel(nullptr);
  auto row_layout = body_->SetToBoxLayout(row);
  devtools_panel_ = CefPanel::CreatePanel(new DevToolsPanelDel());
  CefBoxLayoutSettings dtlay;
  dtlay.horizontal = false;
  devtools_panel_->SetToBoxLayout(dtlay);
  devtools_panel_->SetVisible(false);
  body_->AddChildView(side_view_);
  body_->AddChildView(content_);
  body_->AddChildView(devtools_panel_);
  body_->AddChildView(panel_view_);
  body_->AddChildView(wp_view_);
  row_layout->SetFlexForView(content_, 1);
  panel_view_->SetVisible(false);
  side_view_->SetVisible(!app_mode_ && !picker_ && SettingBool("sidebar_visible") && SettingBool("vertical_tabs"));
  auto col_layout = root_->SetToBoxLayout(col);
  root_->AddChildView(chrome_view_);
  root_->AddChildView(body_);
  root_->AddChildView(status_view_);
  if (app_mode_ || picker_) {
    chrome_view_->SetVisible(false);
    status_view_->SetVisible(false);
  }
  col_layout->SetFlexForView(body_, 1);
  CefWindow::CreateTopLevelWindow(new WindowDel(this, root_));
}

void Shell::CheckUpdates(bool manual) {
  auto again = [this, manual]() {
    if (!manual) CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->CheckUpdates(); }, CefRefPtr<Shell>(this)), 6 * 60 * 60 * 1000);
  };
  if (!manual && !Setting("check_for_updates", true)) { again(); return; }
  const std::string update_url = UpdateNoticeUrl(SettingStr("update_channel") == "beta");   // the beta list is signed like the stable one
  CefRefPtr<Shell> self(this);
  CheckForUpdates(update_url, app_version_, [self, manual](const std::string& json) {
    if (self->gone_) return;
    CefRefPtr<CefValue> v = CefParseJSON(json, JSON_PARSER_RFC);
    const bool good = v && v->GetType() == VTYPE_DICTIONARY && v->GetDictionary()->GetBool("ok");
    const std::string why = v && v->GetType() == VTYPE_DICTIONARY && v->GetDictionary()->HasKey("error") ? v->GetDictionary()->GetString("error").ToString() : std::string();
    {   // what the About page shows: it never stays on "Checking"
      CefRefPtr<CefDictionaryValue> c = CefDictionaryValue::Create();
      c->SetString("state", good ? "available" : (why == "no newer signed update" ? "latest" : "error"));
      c->SetString("error", good ? "" : why);
      c->SetDouble("at", static_cast<double>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()));
      CefRefPtr<CefValue> cv = CefValue::Create(); cv->SetDictionary(c);
      self->store_.Set("update_check", cv);
    }
    if (good) {
      self->store_.Set("update", v);
      self->store_.Save();
      CefRefPtr<CefDictionaryValue> d = v->GetDictionary();
      if (self->SettingBool("auto_update_install")) {   // downloaded and checked in the background; installs when the browser is closed
        self->Notice("Update " + d->GetString("version").ToString() + " is coming", "It downloads now and installs by itself when you close the browser.", false);
        self->FetchInstaller(d->GetString("url"), d->GetString("sha256"), static_cast<long long>(d->GetDouble("size")), d->GetString("version"), false, false);
      } else {
        self->Notice("Update " + d->GetString("version").ToString() + " available", "Open the menu to download it. The notice is signed by the SPS maintainer.", false);
      }
    } else if (why == "no newer signed update") {
      self->ClearStaleUpdates();
    }
    (void)manual;
  });
  again();
}

void Shell::Start() {
  ApplyExtShortcuts();
  if (sibling_ || app_mode_) {   // extra window, or a site app / floating window: one tab, no restore
    if (sibling_) VaultOpen();
    OpenTab(start_url_);
    if (app_mode_ && window_) {
      window_->SetTitle(app_name_);
      if (picker_) window_->CenterWindow(CefSize(620, 720));
      if (app_pip_) { window_->SetAlwaysOnTop(true); window_->SetSize(CefSize(480, 320)); }
    }
    ApplyLayout();
    return;
  }
  VaultStartup();
  BlockerLoadBuiltin();
  RefreshLists(false);
  StartSandboxMonitor();
  PerfInit();
  bool opened = false;
  const bool picker = false;   // the profile picker is its own small window (App::OnContextInitialized), never a tab
  bool wd_restart = false;   // the memory watchdog restarted the browser: the same tabs come back
  { CefRefPtr<CefValue> wv = store_.Get("watchdog_restart"); wd_restart = wv && wv->GetType() == VTYPE_BOOL && wv->GetBool(); if (wd_restart && !sibling_) { store_.Set("watchdog_restart", CefValue::Create()); store_.Save(); } }
  const std::string startup = SettingStr("startup_page");   // home | last | blank
  if (!picker && (wd_restart || Setting("restore_tabs", false) || startup == "last" || (crashed_last_run_ && SettingBool("tab_restore_on_crash")))) {
    CefRefPtr<CefValue> v = store_.Get("session");
    if (v && v->GetType() == VTYPE_LIST) {
      // Many pages loading at the same moment make the browser lag and the window flicker, and after a crash they can bring the crash back:
      // the first page opens now, the others follow one by one in the background, and after a crash only the first few come back.
      const size_t cap = crashed_last_run_ ? (sandbox::CurrentStage() >= 1 ? 3 : 8) : 30;
      std::vector<std::string> urls;
      for (size_t i = 0; i < v->GetList()->GetSize() && urls.size() < cap; ++i) { const std::string u = v->GetList()->GetString(i); if (IsWeb(u)) urls.push_back(u); }
      for (size_t i = 0; i < urls.size(); ++i) {
        opened = true;
        if (i == 0) { OpenTab(urls[i], true); continue; }
        CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> sh, std::string u) { if (!sh->gone_) sh->OpenTab(u, false); }, CefRefPtr<Shell>(this), urls[i]), static_cast<int64_t>(i) * 700);
      }
      if (opened) ActivateTab(tabs_.front().id);
    }
  }
  if (!picker && !opened && SettingBool("restore_last_workspace")) {   // the workspace saved when the browser last closed
    CefRefPtr<CefDictionaryValue> w = store_.Dict("workspaces");
    if (w->HasKey("Last session") && w->GetType("Last session") == VTYPE_LIST) {
      CefRefPtr<CefListValue> l = w->GetList("Last session");
      for (size_t i = 0; i < l->GetSize(); ++i) { const std::string u = l->GetString(i); if (IsWeb(u)) { OpenTab(u, !opened); opened = true; } }
      if (opened) ActivateTab(tabs_.front().id);
    }
  }
  if (!opened) {
    CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
    std::string home = st->HasKey("homepage") ? st->GetString("homepage").ToString() : "";
    OpenTab(start_url_.empty() && IsWeb(home) ? home : start_url_);
  } else if (!start_url_.empty()) {
    OpenTab(start_url_, true);   // a link or file from the OS opens next to the restored tabs
  }
  if (window_ && SettingBool("always_on_top")) window_->SetAlwaysOnTop(true);
  VpnAutoConnect();
  {   // first start ever: the welcome tour (once; replay from Help > Take the tour)
    CefRefPtr<CefValue> done = store_.Get("tour_done");
    if (!picker && !(done && done->GetType() == VTYPE_BOOL && done->GetBool()))
      CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->OpenInternal("sps://tour"); }, CefRefPtr<Shell>(this)), 1200);
  }
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->ThreatWatchRun(false); }, CefRefPtr<Shell>(this)), 90000);
  ClearStaleUpdates();
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) {
    s->ClearStaleUpdates();
    CefRefPtr<CefValue> r = s->store_.Get("update_ready");
    if (r && r->GetType() == VTYPE_DICTIONARY) {
      const bool repair = r->GetDictionary()->GetBool("repair");
      const std::string ver = r->GetDictionary()->GetString("version").ToString();
      if (repair || Shell::IsVersionNewer(ver, s->app_version_))
        s->EmitBar("updready", "perm", "SPS Browser " + ver + " is ready. It installs by itself when you close the browser, or now.", {"Restart and update", "Later"});
    }
  }, CefRefPtr<Shell>(this)), 15000);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->DefaultBrowserPrompt(); }, CefRefPtr<Shell>(this)), 3000);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) {
    if (!s->SettingBool("extensions_enabled") || !s->SettingBool("extensions_auto_update")) return;
    s->CheckExtensionUpdates([s](int, int updated, const std::string& names, const std::string&) {
      if (updated > 0) s->Notice("Extensions updated", names, false);
    });
  }, CefRefPtr<Shell>(this)), 60000);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->CheckUpdates(); }, CefRefPtr<Shell>(this)), 25000);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->Sleepers(); }, CefRefPtr<Shell>(this)), 60000);
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->PollZoom(); }, CefRefPtr<Shell>(this)), 400);
}

void Shell::PollZoom() {
  if (gone_) return;
  if (Tab* t = Active()) {
    if (auto b = BrowserOf(t)) {
      if (auto host = b->GetHost()) {
        const double cur = host->GetZoomLevel();
        if (last_zoom_tab_id_ != t->id) {
          last_zoom_tab_id_ = t->id;
          t->zoom = cur;
        } else if (std::fabs(cur - t->zoom) > 0.005) {
          t->zoom = cur;
          CefRefPtr<CefDictionaryValue> zd = store_.Dict("zoom");
          if (!t->priv) { if (std::fabs(cur - DefaultZoomLevel()) < 0.01) zd->Remove(HostOf(t->url)); else zd->SetDouble(HostOf(t->url), cur); store_.Save(); }
          const int zpct = static_cast<int>(100.0 * std::pow(1.2, cur) + 0.5);
          if (chrome_view_) EmitTo(chrome_view_, "zoomChanged", "{\"pct\":" + std::to_string(zpct) + "}");
        }
      }
    }
  }
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->PollZoom(); }, CefRefPtr<Shell>(this)), 200);
}

bool Shell::Setting(const std::string& key, bool dflt) {
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  return s->HasKey(key) && s->GetType(key) == VTYPE_BOOL ? s->GetBool(key) : dflt;
}

void Shell::ApplyPreferences() {
  std::vector<std::pair<CefRefPtr<CefRequestContext>, bool>> all = {{CefRequestContext::GetGlobalContext(), false}};   // (context, is private)
  for (auto& kv : contexts_) all.push_back({kv.second, kv.first == "private"});
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  const std::string mode = st->HasKey("proxy_mode") ? st->GetString("proxy_mode").ToString() : "system";
  const std::string server = st->HasKey("proxy_server") ? st->GetString("proxy_server").ToString() : "";
  // Browser-only VPN: every context goes through the local gateway (overrides proxy_mode). If the gateway cannot start and the kill switch is on, the
  // proxy points at a closed port, so nothing leaves the computer unprotected.
  const bool vpn_browser = SettingStr("vpn_mode") == "browser";
  const int vpn_port = vpn_browser ? VpnBrowserPort() : 0;
  const bool vpn_proxy = vpn_browser && (vpn_port > 0 || SettingBool("vpn_kill_switch"));
  for (auto& cp : all) {
    CefRefPtr<CefRequestContext> ctx = cp.first;
    const bool ctx_private = cp.second;
    auto setb = [&](const char* name, bool v) {
      CefRefPtr<CefValue> val = CefValue::Create();
      val->SetBool(v);
      CefString err;
      if (ctx->CanSetPreference(name)) ctx->SetPreference(name, val, err);
    };
    setb("enable_do_not_track", Setting("do_not_track", true));
    setb("profile.block_third_party_cookies", Setting("block_third_cookies", true) || (ctx_private && Setting("block_third_cookies_incognito", true)));
    // proxy: "fixed_servers" never falls back to a direct connection, so a dead proxy/Tor means no traffic (kill switch)
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    if (vpn_proxy) { p->SetString("mode", "fixed_servers"); p->SetString("server", "socks5://127.0.0.1:" + std::to_string(vpn_port > 0 ? vpn_port : 1)); }
    else if (mode == "manual" || mode == "tor") { p->SetString("mode", "fixed_servers"); p->SetString("server", mode == "tor" ? "socks5://127.0.0.1:9050" : server); }
    else if (mode == "direct") p->SetString("mode", "direct");
    else p->SetString("mode", "system");
    CefRefPtr<CefValue> pv = CefValue::Create();
    pv->SetDictionary(p);
    CefString err;
    if (ctx->CanSetPreference("proxy")) ctx->SetPreference("proxy", pv, err);
    // secure DNS (DNS over HTTPS) - applied only if this CEF build allows the preference
    CefRefPtr<CefValue> dm = CefValue::Create();
    dm->SetString(Setting("secure_dns", false) ? "secure" : "automatic");
    if (ctx->CanSetPreference("dns_over_https.mode")) ctx->SetPreference("dns_over_https.mode", dm, err);
    CefRefPtr<CefValue> dt = CefValue::Create();
    dt->SetString("https://cloudflare-dns.com/dns-query");
    if (ctx->CanSetPreference("dns_over_https.templates")) ctx->SetPreference("dns_over_https.templates", dt, err);
    ApplyExtraPreferences(ctx);
  }
}

Shell::Tab* Shell::ById(int id) { for (auto& t : tabs_) if (t.id == id) return &t; return nullptr; }
Shell::Tab* Shell::Active() { return ById(active_); }
CefRefPtr<CefBrowser> Shell::BrowserOf(Tab* t) { return t && t->view ? t->view->GetBrowser() : nullptr; }
Shell::Tab* Shell::ByBrowser(CefRefPtr<CefBrowser> b) {
  for (auto& t : tabs_) { auto tb = t.view ? t.view->GetBrowser() : nullptr; if (tb && b && tb->IsSame(b)) return &t; }
  return nullptr;
}
bool Shell::IsTrusted(CefRefPtr<CefBrowser> b) {
  for (auto v : {chrome_view_, overlay_view_, panel_view_, side_view_, side_fly_view_, status_view_}) { auto ub = v ? v->GetBrowser() : nullptr; if (ub && b && ub->IsSame(b)) return true; }
  return false;
}

int Shell::OpenTab(const std::string& url, bool activate, bool priv) {
  // "sps://name" is not a scheme Chromium can load (ERR_UNKNOWN_URL_SCHEME): open our own page instead
  if (!url.empty() && internal::IsSpsUrl(url)) { OpenInternal(url); return active_; }
  const bool blank = url.empty();
  CefBrowserSettings bs;
  if (!Setting("load_images", true)) bs.image_loading = STATE_DISABLED;
  if (!blank && !Setting("javascript", true)) bs.javascript = STATE_DISABLED;  // our own new-tab page needs scripts
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  const std::string profile = priv ? "" : (profile_set_ ? profile_ : (st->HasKey("profile") ? st->GetString("profile").ToString() : ""));
  auto ctx = ContextFor(priv, profile);
  auto view = CefBrowserView::CreateBrowserView(client_, blank ? ui_prefix_ + "newtab.html" : url, bs, blank ? nullptr : ExtraInfoFor(url, priv), ctx, new UiViewDel(this, 0, 0));
  const int id = OpenTabWithView(view, activate);
  Tab* t = ById(id);
  t->priv = priv;
  t->profile = profile;
  if (blank) { t->internal = "newtab"; t->url = ui_prefix_ + "newtab.html"; if (priv) t->title = "Private tab"; }
  return id;
}

void Shell::InheritFromOpener(int new_id, CefRefPtr<CefBrowserView> opener) {
  Tab* n = ById(new_id);
  if (!n || !opener) return;
  CefRefPtr<CefBrowser> ob = opener->GetBrowser();
  Tab* o = ob ? ByBrowser(ob) : nullptr;
  if (!o || o->id == new_id) return;
  // The pop-up already shares the opener's (in-memory) browsing data; it also has to be handled as private: no history, no restore, private look.
  n->priv = o->priv; n->profile = o->profile; n->untrusted = o->untrusted;
  PushState();
}

int Shell::OpenTabWithView(CefRefPtr<CefBrowserView> view, bool activate) {
  Tab t;
  t.id = next_id_++;
  t.view = view;
  AddContentView(view);
  view->SetVisible(false);
  tabs_.push_back(t);
  if (activate) ActivateTab(t.id); else PushState();
  return t.id;
}

void Shell::ActivateTab(int id) {
  Tab* t = ById(id);
  if (!t) return;
  if (t->sleeping) {  // wake a sleeping tab: build a fresh view with the saved address
    CefBrowserSettings bs;
    auto view = CefBrowserView::CreateBrowserView(client_, t->url, bs, ExtraInfoFor(t->url, t->priv), ContextFor(t->priv, t->profile), new UiViewDel(this, 0, 0));
    AddContentView(view);
    t->view = view;
    t->sleeping = false;
    t->loading = true;
  }
  if (split_id_ == id) split_id_ = active_ != id ? active_ : 0;   // clicking the other half swaps the halves
  active_ = id;
  t->last_active = NowMs();
  for (auto& x : tabs_) if (x.view) x.view->SetVisible(x.id == id || (split_id_ && x.id == split_id_ && SettingBool("split_view_enabled")));
  content_->Layout();
  PushState();
  t->view->RequestFocus();
}

void Shell::DetachAndClose(CefRefPtr<CefBrowserView> view) {
  if (!view) return;
  no_window_close_until_ms_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 5000;
  // Hide immediately and retain a strong ref in retired_views_ so CEF Views never crashes with
  // 0xc0000005 inside RemoveChildView / UnderlyingRelease while tearing down a tab.
  view->SetVisible(false);
  retired_views_.push_back(view);
  CefRefPtr<CefBrowser> b = view->GetBrowser();
  if (b) {
    // DoClose returns true when closing a single tab (to prevent CEF Views from closing/crashing the whole window),
    // which keeps the CefBrowser alive until quit. Silence and tear down the page immediately so audio/video stops.
    b->GetHost()->SetAudioMuted(true);
    b->StopLoad();
    if (auto f = b->GetMainFrame()) {
      f->ExecuteJavaScript(
          "try{window.onbeforeunload=null;document.querySelectorAll('video,audio').forEach(function(m){"
          "try{m.muted=true;m.pause();m.removeAttribute('src');m.srcObject=null;m.load();}catch(e){}});"
          "if(navigator.mediaSession)navigator.mediaSession.playbackState='none';}catch(e){}",
          f->GetURL(), 0);
      f->LoadURL("about:blank");
    }
  }
  CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, CefRefPtr<CefBrowserView> v) {
    if (!s || s->gone_ || !v) return;
    if (s->content_ && v->GetParentView()) {
      s->content_->RemoveChildView(v);
      s->content_->Layout();
    }
    if (auto br = v->GetBrowser()) br->GetHost()->CloseBrowser(true);
  }, CefRefPtr<Shell>(this), view));
}

void Shell::CloseTab(int id) {
  if (devtools_tab_id_ == id) CloseDevToolsPanel();
  auto it = std::find_if(tabs_.begin(), tabs_.end(), [&](const Tab& t) { return t.id == id; });
  if (it == tabs_.end()) return;
  const size_t idx = static_cast<size_t>(it - tabs_.begin());
  if (!it->priv && IsWeb(it->url)) { closed_urls_.push_back(it->url); closed_info_.emplace_back(it->title, it->url); if (closed_urls_.size() > 20) closed_urls_.erase(closed_urls_.begin()); if (closed_info_.size() > 20) closed_info_.erase(closed_info_.begin()); }
  if (it->view) DetachAndClose(it->view);
  if (id == split_id_) split_id_ = 0;
  tabs_.erase(it);
  if (tabs_.empty()) { no_window_close_until_ms_ = 0; if (window_) window_->Close(); return; }
  if (id == active_) ActivateTab(tabs_[std::min(idx, tabs_.size() - 1)].id); else PushState();
}

void Shell::Navigate(const std::string& text) {
  if (internal::IsSpsUrl(text)) { OpenInternal(text); return; }
  Tab* t = Active();
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  std::string engine = (st->HasKey("search_engine") && st->GetType("search_engine") == VTYPE_STRING) ? st->GetString("search_engine").ToString() : "";
  if (engine.empty()) engine = "https://www.google.com/search?q=";
  const std::vector<std::string> many = SplitMultiSearch(text);
  if (!many.empty()) {   // multi_search: "cats | dogs" searches both, the second one in a new tab
    for (size_t i = 1; i < many.size(); ++i) { std::string k = ResolveKeyword(many[i]); OpenTab(k.empty() ? ToUrl(many[i], engine) : k, false, t && t->priv); }
    Navigate(many[0]);
    return;
  }
  std::string url;
  if (text.rfind("? ", 0) == 0) {   // "Paste and search": always a search, even when the text looks like an address
    std::string q = text.substr(2), enc;
    for (unsigned char c : q) { char buf[4]; if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') enc.push_back(static_cast<char>(c)); else { snprintf(buf, sizeof buf, "%%%02X", c); enc += buf; } }
    url = engine + enc;
  } else if (text.rfind("ipfs://", 0) == 0 || text.rfind("ipns://", 0) == 0) {   // decentralised addresses open through a public gateway
    url = "https://ipfs.io/" + text.substr(0, 4) + "/" + text.substr(7);
  } else {
    url = ResolveKeyword(text);
    if (url.empty()) url = ToUrl(text, engine);
  }
  if (!t || url.empty()) return;
  user_nav_until_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 2500;   // a typed address is not a "redirect"
  if (auto b = BrowserOf(t)) { b->GetMainFrame()->LoadURL(url); t->view->RequestFocus(); }
}

void Shell::ShowInternalPage(Tab* t, const std::string& kind, const std::string& title, const std::string& html) {
  t->internal = kind; t->title = title; t->check = PageCheck(); t->favicon.clear();
  if (auto b = BrowserOf(t)) b->GetMainFrame()->LoadURL(DataUrl(html));
  PushState();
}
void Shell::ShowWarning(Tab* t, const std::string& url) {
  const PageCheck pc = CheckPage(url);
  t->pending_url = url;
  ShowInternalPage(t, "warning", "Possible fake site", WarningHtml(url, pc));
  t->check = pc;
  PushState();
}

void Shell::ShowPanel(const std::string& name) {
  panel_name_ = name;
  panel_open_ = !name.empty();
  panel_view_->SetVisible(panel_open_);
  body_->Layout();
  if (panel_open_) EmitTo(panel_view_, "panel", JsonEscape(name));
  PushState();
}

void Shell::Notice(const std::string& text, const std::string& tip, bool bad) {
  notice_ = text; notice_tip_ = tip; notice_bad_ = bad;
  PushState();
  CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->Notice("", "", false); }, CefRefPtr<Shell>(this)), 9000);
}

void Shell::RecordVisit(Tab* t) {
  if (!IsWeb(t->url) || t->priv) return;
  CefRefPtr<CefValue> v = store_.Get("history");
  CefRefPtr<CefListValue> list = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
  CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
  e->SetString("url", t->url);
  e->SetString("title", t->title);
  e->SetDouble("ts", static_cast<double>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()));
  if (list->GetSize() > 0 && list->GetDictionary(list->GetSize() - 1)->GetString("url") == t->url) return;
  list->SetDictionary(list->GetSize(), e);
  while (list->GetSize() > 1000) list->Remove(0);
  CefRefPtr<CefValue> nv = CefValue::Create();
  nv->SetList(list);
  store_.Set("history", nv);
}

std::string Shell::StateJson() {
  Tab* a = Active();
  std::ostringstream o;
  o << "{\"extRev\":" << ext_rev_ << ",\"tabs\":[";
  for (size_t i = 0; i < tabs_.size(); ++i) {
    const Tab& t = tabs_[i];
    o << (i ? "," : "") << "{\"id\":" << t.id << ",\"title\":" << JsonEscape(t.title) << ",\"favicon\":" << JsonEscape(t.favicon) << ",\"loading\":" << (t.loading ? "true" : "false")
      << ",\"active\":" << (t.id == active_ ? "true" : "false") << ",\"internal\":" << (t.internal.empty() ? "false" : "true")
      << ",\"priv\":" << (t.priv ? "true" : "false") << ",\"pinned\":" << (t.pinned ? "true" : "false") << ",\"muted\":" << (t.muted ? "true" : "false")
      << ",\"audible\":" << (t.audible ? "true" : "false") << ",\"sleeping\":" << (t.sleeping ? "true" : "false") << ",\"profile\":" << JsonEscape(t.profile) << ",\"group\":" << JsonEscape(t.group) << "}";
  }
  o << "],\"groups\":" << CefWriteJSON([&] { CefRefPtr<CefValue> gv = CefValue::Create(); gv->SetDictionary(store_.Dict("groups")->Copy(false)); return gv; }(), JSON_WRITER_DEFAULT).ToString() << ",";
  std::string shown, address;
  bool bookmarked = false;
  if (a) {
    shown = a->internal == "warning" ? a->pending_url : a->internal.empty() ? a->url : "";
    if (a->internal != "warning" && !a->internal.empty()) address = internal::DisplayUrl(ui_prefix_, a->url);  // our own pages show as sps://name
    else address = shown;
    CefRefPtr<CefValue> bv = store_.Get("bookmarks");
    if (bv && bv->GetType() == VTYPE_LIST && !shown.empty())
      for (size_t i = 0; i < bv->GetList()->GetSize(); ++i) if (bv->GetList()->GetDictionary(i)->GetString("url") == shown) bookmarked = true;
  }
  o << "\"nav\":{\"back\":" << (a && a->can_back ? "true" : "false") << ",\"fwd\":" << (a && a->can_fwd ? "true" : "false") << ",\"loading\":" << (a && a->loading ? "true" : "false")
    << "},\"vertPinned\":" << (vert_pinned_ ? "true" : "false") << ",\"address\":" << JsonEscape(address) << ",\"bookmarked\":" << (bookmarked ? "true" : "false") << ",\"panel\":" << JsonEscape(panel_open_ ? panel_name_ : "") << ",\"blocked\":" << (a ? a->blocked : 0) << ",\"priv\":" << (a && a->priv ? "true" : "false")
    << ",\"lockdown\":" << (Setting("lockdown_mode", false) ? "true" : "false") << ",\"lockReason\":" << JsonEscape(Setting("lockdown_mode", false) && store_.Dict("settings")->HasKey("lockdown_reason") ? store_.Dict("settings")->GetString("lockdown_reason").ToString() : "")
    << ",\"siteBlocker\":" << (a && AdBlockEnabledFor(HostOf(a->url)) ? "true" : "false") << ",\"downloads\":" << downloads_.size() << ",\"chip\":";
  if (!notice_.empty()) {
    o << "{\"level\":\"" << (notice_bad_ ? "high" : "medium") << "\",\"text\":" << JsonEscape(notice_) << ",\"tip\":" << JsonEscape(notice_tip_) << "}";
  } else if (a && a->check.level != Level::kNone) {
    const PageCheck& c = a->check;
    std::string txt = "Secure", lvl = "ok";
    if (c.level == Level::kOk && c.financial) txt = "Bank site: checks passed";
    else if (c.level == Level::kMedium) { txt = "Be careful"; lvl = "medium"; }
    else if (c.level == Level::kHigh) { txt = "DANGER: possible fake site"; lvl = "high"; }
    o << "{\"level\":\"" << lvl << "\",\"text\":" << JsonEscape(txt) << ",\"tip\":" << JsonEscape(c.first_line) << ",\"bank\":" << (c.financial ? "true" : "false") << "}";
  } else {
    o << "null";
  }
  o << "}";
  return o.str();
}

void Shell::EmitTo(CefRefPtr<CefBrowserView> v, const std::string& event, const std::string& json) {
  auto b = v ? v->GetBrowser() : nullptr;
  if (!b) return;
  b->GetMainFrame()->ExecuteJavaScript("window.sps&&sps.emit(" + JsonEscape(event) + "," + json + ")", "", 0);
}
void Shell::PushState() {
  if (!ui_ready_ || gone_) return;
  const std::string s = StateJson();
  EmitTo(chrome_view_, "state", s);
  if (overlay_ready_) EmitTo(overlay_view_, "state", s);
  EmitTo(side_view_, "state", s);
  if (side_fly_view_) EmitTo(side_fly_view_, "state", s);
  EmitTo(status_view_, "state", s);
  if (panel_open_ && panel_ready_) EmitTo(panel_view_, "state", s);
  UpdateWindowTitle();
}

std::string Shell::TrustInfoJson() {
  Tab* t = Active();
  std::string url = t ? (t->internal == "warning" ? t->pending_url : t->internal.empty() ? t->url : "") : "";
  std::string kv;
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  const std::string rec = RecommendedSettings();
  std::stringstream ss(rec);
  std::string item;
  while (std::getline(ss, item, ';')) {
    const std::string key = item.substr(0, item.find('='));
    const bool dflt = key == "block_credential_harvesting" || key == "threat_warnings" || key == "check_for_updates";
    kv += key + "=" + (Setting(key, dflt) ? "1" : "0") + ";";
  }
  return "{\"url\":" + JsonEscape(url) + ",\"check\":" + PageCheckJson(url.empty() ? "about:blank" : url) + ",\"audit\":" + AuditJson(kv) + ",\"engine\":" + JsonEscape(EngineText()) + "}";
}

void Shell::EnsureAgent() {
  if (agent_.running() || !Setting("agent_enabled", false)) return;
  CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
  const std::string url = s->HasKey("ai_url") ? s->GetString("ai_url").ToString() : "http://127.0.0.1:11434/v1";
  const std::string model = s->HasKey("ai_model") ? s->GetString("ai_model").ToString() : "llama3.2";
  agent_.Start(exe_dir_, data_dir_, cdp_port_, url, model, &agent_error_);
}

void Shell::DevCall(Tab* t, const std::string& method, CefRefPtr<CefDictionaryValue> params, DevCb cb) {
  auto b = BrowserOf(t);
  if (!b) { cb(false, "{}"); return; }
  if (!t->dev_reg) t->dev_reg = b->GetHost()->AddDevToolsMessageObserver(new DevObserver(this));
  const int id = ++dev_id_;
  dev_pending_[id] = cb;
  if (b->GetHost()->ExecuteDevToolsMethod(id, method, params) == 0) { dev_pending_.erase(id); cb(false, "{}"); }
}
void Shell::Evaluate(Tab* t, const std::string& expr, DevCb cb) {
  CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
  p->SetString("expression", expr);
  p->SetBool("returnByValue", true);
  p->SetBool("awaitPromise", false);
  DevCall(t, "Runtime.evaluate", p, cb);
}
void Shell::OnDevResult(int id, bool ok, const std::string& json) {
  auto it = dev_pending_.find(id);
  if (it == dev_pending_.end()) return;
  DevCb cb = it->second;
  dev_pending_.erase(it);
  cb(ok, json);
}

bool Shell::OnQuery(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int64_t, const CefString& request, bool, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  CefRefPtr<CefValue> v = CefParseJSON(request, JSON_PARSER_RFC);
  if (!v || v->GetType() != VTYPE_DICTIONARY) { cb->Failure(400, "bad request"); return true; }
  CefRefPtr<CefDictionaryValue> m = v->GetDictionary();
  const std::string cmd = Str(m, "cmd");
  Tab* page_tab = ByBrowser(browser);
  const std::string fu = frame ? frame->GetURL().ToString() : "";
  const bool own_page = page_tab && (page_tab->internal == "settings" || page_tab->internal == "print") && fu.rfind(ui_prefix_ + page_tab->internal + ".html", 0) == 0;
  const bool trusted = IsTrusted(browser) || own_page;
  // Our other pages (sps://support, ...) are NOT trusted: each may call only the bridge commands listed for it in internal_pages.cc.
  const bool page_cmd = page_tab && !page_tab->internal.empty() && internal::PageNameFromUrl(ui_prefix_, fu) == page_tab->internal && internal::BridgeAllows(page_tab->internal, cmd);
  // The new-tab page (also from our ui/ folder) may only read bookmarks.
  Tab* from_tab = ByBrowser(browser);
  const bool newtab = from_tab && from_tab->internal == "newtab" && frame && frame->GetURL().ToString().rfind(ui_prefix_ + "newtab.html", 0) == 0;
  if (newtab && !trusted && !page_cmd) {
    // The new-tab page may only ask for its own data, edit its tiles, and use the same search helpers as the address bar (from the tab that is showing it).
    static const char* kNewTabCmds[] = {"newtabWallpaper", "wallpaperSave", "newtabData", "newtabPin", "newtabUnpin", "newtabHide", "newtabCustom", "newtabOpen", "newtabWeatherCity", "newsFeed", "suggest", "weather", "omniKeywords", "navigate", "panel", "openSettings"};
    bool listed = false;
    for (const char* c : kNewTabCmds) if (cmd == c) listed = true;
    if (!listed) { cb->Failure(403, "not allowed"); return true; }
    if (cmd == "newtabData" || cmd == "newtabPin" || cmd == "newtabUnpin" || cmd == "newtabHide" || cmd == "newtabOpen" || cmd == "newtabWeatherCity" || cmd == "newsFeed") return NewTabCommand(cmd, m, from_tab, cb);
    if (cmd == "newtabWallpaper" || cmd == "wallpaperSave") return HandleExtrasCommand(cmd, m, cb, false);
    if (cmd == "newtabCustom") { cb->Success("{\"html\":" + JsonEscape(from_tab->priv ? "" : CustomNewTabHtml()) + "}"); return true; }
    if (cmd == "omniKeywords") { cb->Success(from_tab->priv ? "[]" : OmniKeywordsJson()); return true; }
    if (cmd == "suggest") return OmniSuggest(Str(m, "q"), from_tab->priv, cb);
    if (cmd == "weather") { const bool asked_by_box = m->GetType("omni") == VTYPE_BOOL && m->GetBool("omni");   // typed in the search box: sends text to a third party, so it follows search_suggestions
      if (from_tab->priv || (asked_by_box && !SettingBool("search_suggestions"))) { cb->Success("{\"ok\":false}"); return true; } return WeatherLookup(Str(m, "city").substr(0, 80), cb); }
    if (from_tab != Active()) { cb->Success("{}"); return true; }   // typing in a tab that is not in front does nothing
    if (cmd == "navigate") { Navigate(Str(m, "text")); cb->Success("{}"); return true; }
    if (cmd == "openSettings" && Str(m, "page") == "newtab") { OpenSettingsTab("newtab"); cb->Success("{}"); return true; }
    if (cmd == "panel" && Str(m, "name") == "privacy") { ShowPanel("privacy"); cb->Success("{}"); return true; }
    cb->Failure(403, "not allowed");
    return true;
  }
  if (!(trusted || page_cmd)) { cb->Failure(403, "not allowed"); return true; }
  if (!trusted && from_tab->priv && from_tab->internal != "images") { cb->Success("{}"); return true; }  // private/guest tabs never see the user's bookmarks

  auto ok = [&](const std::string& json = "{}") { cb->Success(json); };
  if ((trusted || page_cmd) && HandleSettingsCommand(cmd, m, cb)) return true;
  if ((trusted || page_cmd) && HandleToolsCommand(cmd, m, cb, Active())) return true;
  if ((trusted || page_cmd) && HandlePerfCommand(cmd, m, cb)) return true;
  if (HandleSiteCommand(cmd, m, cb, trusted)) return true;
  if (HandleExtrasCommand(cmd, m, cb, trusted || (page_cmd && cmd == "closeBlank"))) return true;
  if (!trusted && cmd.rfind("ext", 0) == 0 && HandleExtCommand(cmd, m, cb)) return true;   // the sps://extensions page
  if (!trusted && (cmd == "taskList" || cmd == "taskSleep" || cmd == "taskClose" || cmd == "taskWake" || cmd == "errorLog") && HandlePerfCommand(cmd, m, cb)) return true;   // the sps://tasks page
  if (trusted && HandleAiCommand(cmd, m, cb, Active())) return true;
  if (cmd == "uiReady") { ui_ready_ = true; if (side_view_ && side_view_->IsVisible() && body_ && root_) { side_view_->InvalidateLayout(); body_->InvalidateLayout(); root_->Layout(); } PushState(); ok("{\"overlay\":true}"); }
  else if (cmd == "overlayReady") {
    overlay_ready_ = true;
    PushState();
    CefRefPtr<CefValue> sv = CefValue::Create();
    sv->SetDictionary(AllSettings());
    EmitTo(overlay_view_, "settings", CefWriteJSON(sv, JSON_WRITER_DEFAULT).ToString());
    ok();
  }
  else if (cmd == "openOverlay") {
    ShowOverlay(
      Str(m, "kind"),
      Str(m, "html"),
      m->HasKey("x") ? m->GetInt("x") : 0,
      m->HasKey("y") ? m->GetInt("y") : 0,
      m->HasKey("w") ? m->GetInt("w") : 400,
      m->HasKey("h") ? m->GetInt("h") : 400,
      Str(m, "align"),
      !(m->HasKey("focus") && m->GetType("focus") == VTYPE_BOOL && !m->GetBool("focus")),
      Str(m, "cls"));
    ok();
  }
  else if (cmd == "resizeOverlay") {
    ResizeOverlay(m->HasKey("w") ? m->GetInt("w") : ov_w_, m->HasKey("h") ? m->GetInt("h") : ov_h_);
    ok();
  }
  else if (cmd == "webPanel") {
    const std::string op = Str(m, "op");
    if (op == "close") ShowWebPanel("");
    else if (op == "openTab") {
      const std::string u = Str(m, "url");
      const std::string go = u.empty() ? wp_url_ : u;
      ShowWebPanel("");
      HideOverlay(true);
      if (!go.empty() && IsWeb(go)) OpenTab(go);
    } else {
      ShowWebPanel(Str(m, "url"));
    }
    ok();
  }
  else if (cmd == "closeOverlay") { HideOverlay(true); ok(); }
  else if (cmd == "focusOverlay") {
    if (overlay_open_ && overlay_view_) {
      overlay_view_->RequestFocus();
      if (auto ob = overlay_view_->GetBrowser()) if (auto oh = ob->GetHost()) oh->SetFocus(true);
    }
    ok();
  }
  else if (cmd == "patchOverlay") {
    CefRefPtr<CefValue> mv = CefValue::Create();
    mv->SetDictionary(m->Copy(false));
    if (overlay_ready_) EmitTo(overlay_view_, "overlayPatch", CefWriteJSON(mv, JSON_WRITER_DEFAULT).ToString());
    ok();
  }
  else if (cmd == "overlayAction") {
    CefRefPtr<CefValue> mv = CefValue::Create();
    mv->SetDictionary(m->Copy(false));
    EmitTo(chrome_view_, "overlayAction", CefWriteJSON(mv, JSON_WRITER_DEFAULT).ToString());
    ok();
  }
  else if (cmd == "panelReady") { panel_ready_ = true; PushState(); ok(); }
  else if (cmd == "newTab") { OpenTab(""); ok(); }
  else if (cmd == "activate") { ActivateTab(m->GetInt("id")); ok(); }
  else if (cmd == "close") { RequestCloseTab(m->GetInt("id")); ok(); }
  else if (cmd == "navigate") { Navigate(Str(m, "text")); ok(); }
  else if (cmd == "openUrl") { const std::string u = Str(m, "url"); if (IsWeb(u)) { OpenTab(u, !(m->GetType("bg") == VTYPE_BOOL && m->GetBool("bg"))); } ok(); }
  else if (cmd == "back") { Command(kBack); ok(); }
  else if (cmd == "forward") { Command(kForward); ok(); }
  else if (cmd == "reload") { Command(kReload); ok(); }
  else if (cmd == "stop") { if (auto b = BrowserOf(Active())) b->StopLoad(); ok(); }
  else if (cmd == "home") { if (auto b = BrowserOf(Active())) b->GetMainFrame()->LoadURL(ui_prefix_ + "newtab.html"); ok(); }
  else if (cmd == "panel") { ShowPanel(Str(m, "name")); ok(); }
  else if (cmd == "bookmark") { Command(kBookmark); ok(); }
  else if (cmd == "devtools") { HideOverlay(true); CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { if (s && !s->gone_) s->Command(kDevTools); }, CefRefPtr<Shell>(this))); ok(); }
  else if (cmd == "print") { Command(kPrint); ok(); }
  else if (cmd == "updateInfo") {
    ClearStaleUpdates();
    CefRefPtr<CefValue> u = store_.Get("update"), c = store_.Get("update_check");
    std::string uj = u && u->GetType() == VTYPE_DICTIONARY ? CefWriteJSON(u, JSON_WRITER_DEFAULT).ToString() : "{}";
    const std::string cj = c && c->GetType() == VTYPE_DICTIONARY ? CefWriteJSON(c, JSON_WRITER_DEFAULT).ToString() : "{}";
    if (uj.size() >= 2 && uj.back() == '}') { uj.pop_back(); uj += std::string(uj.size() > 1 && uj.find(':') != std::string::npos ? "," : "") + "\"check\":" + cj + "}"; }
    ok(uj);
  }
  else if (cmd == "checkUpdate") { CheckUpdates(true); ok(); }
  else if (cmd == "about") { OpenInternal("sps://version"); ok(); }
  else if (cmd == "openInternal") { OpenInternal(Str(m, "url")); ok(); }   // trusted pages only (the side panel menu)
  else if (cmd == "supportInfo") { ok(SupportInfoJson()); }
  else if (cmd == "appVersion") { ok("{\"version\":" + JsonEscape(app_version_) + "}"); }
  else if (cmd == "uiSettings") { ok(UiSettingsJson()); }
  else if (cmd == "storeGet") {
    CefRefPtr<CefValue> val = store_.Get(Str(m, "key"));
    ok(val ? "{\"value\":" + CefWriteJSON(val, JSON_WRITER_DEFAULT).ToString() + "}" : "{}");
  } else if (cmd == "storeSet") {
    CefRefPtr<CefValue> val = m->GetValue("value");
    if (val && store_.Set(Str(m, "key"), val)) { PushState(); ok(); } else cb->Failure(400, "bad value");
  } else if (cmd == "trustInfo") { ok(TrustInfoJson()); }
  else if (cmd == "getSettings") {
    CefRefPtr<CefValue> sv = CefValue::Create();
    CefRefPtr<CefDictionaryValue> d = store_.Dict("settings")->Copy(false);
    for (const char* k : {"https_only", "block_popups", "block_third_cookies", "do_not_track", "block_credential_harvesting", "warn_executable_downloads", "block_double_extension_downloads", "check_for_updates"})
      d->SetBool(k, Setting(k, true));
    d->SetBool("agent_enabled", Setting("agent_enabled", false));
    for (const char* k : {"adblock", "threat_protection", "autofill", "save_passwords", "youtube_shield", "load_images", "javascript", "scan_downloads"})
      d->SetBool(k, Setting(k, true));
    for (const char* k : {"ask_download_location", "clear_on_exit", "secure_dns", "restore_tabs"}) d->SetBool(k, Setting(k, false));
    if (!d->HasKey("search_engine") || d->GetType("search_engine") != VTYPE_STRING || d->GetString("search_engine").empty()) d->SetString("search_engine", "https://www.google.com/search?q=");
    if (!d->HasKey("homepage")) d->SetString("homepage", "");
    if (!d->HasKey("proxy_mode")) d->SetString("proxy_mode", "system");
    if (!d->HasKey("proxy_server")) d->SetString("proxy_server", "");
    if (!d->HasKey("tab_sleep_minutes") || d->GetType("tab_sleep_minutes") != VTYPE_INT) d->SetInt("tab_sleep_minutes", 0);
    sv->SetDictionary(d);
    ok(CefWriteJSON(sv, JSON_WRITER_DEFAULT).ToString());
  } else if (cmd == "setSetting") {
    const std::string key = Str(m, "key");
    static const char* known[] = {"https_only", "block_popups", "block_third_cookies", "do_not_track", "block_credential_harvesting", "warn_executable_downloads",
                                  "block_double_extension_downloads", "check_for_updates", "agent_enabled", "ai_url", "ai_model",
                                  "search_engine", "homepage", "restore_tabs", "clear_on_exit", "ask_download_location", "autofill", "tab_sleep_minutes", "adblock", "threat_protection",
                                  "youtube_shield", "secure_dns", "scan_downloads", "load_images", "javascript", "proxy_mode", "proxy_server", "save_passwords"};
    if (std::find_if(std::begin(known), std::end(known), [&](const char* k) { return key == k; }) == std::end(known)) { cb->Failure(400, "unknown setting"); return true; }
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    CefRefPtr<CefValue> val = m->GetValue("value");
    if (val->GetType() == VTYPE_BOOL) s->SetBool(key, val->GetBool());
    else if (val->GetType() == VTYPE_INT) s->SetInt(key, std::max(0, std::min(100000, val->GetInt())));
    else if (val->GetType() == VTYPE_DOUBLE) s->SetInt(key, std::max(0, std::min(100000, static_cast<int>(val->GetDouble()))));
    else if (val->GetType() == VTYPE_STRING && val->GetString().size() < 300) {
      std::string sv2 = val->GetString();
      static const char* engines[] = {"https://www.google.com/search?q=", "https://duckduckgo.com/?q=", "https://www.bing.com/search?q=", "https://search.brave.com/search?q=", "https://www.startpage.com/do/search?q=", "https://www.ecosia.org/search?q="};
      if (key == "search_engine" && std::none_of(std::begin(engines), std::end(engines), [&](const char* e) { return sv2 == e; })) { cb->Failure(400, "bad value"); return true; }
      if (key == "proxy_mode" && sv2 != "system" && sv2 != "direct" && sv2 != "manual" && sv2 != "tor") { cb->Failure(400, "bad value"); return true; }
      s->SetString(key, sv2);
    }
    store_.Save();
    ApplyPreferences();
    if (key == "agent_enabled" && !Setting("agent_enabled", false)) agent_.Stop();
    ok();
  } else if (cmd == "harden") {
    CefRefPtr<CefDictionaryValue> s = store_.Dict("settings");
    std::stringstream ss(RecommendedSettings());
    std::string item;
    while (std::getline(ss, item, ';')) { const size_t e = item.find('='); if (e != std::string::npos) s->SetBool(item.substr(0, e), item.substr(e + 1) == "1"); }
    store_.Save();
    ApplyPreferences();
    ok();
  } else if (cmd == "agentInfo") {
    EnsureAgent();
    ok("{\"enabled\":" + std::string(agent_.running() ? "true" : "false") + ",\"port\":" + std::to_string(agent_.port()) + ",\"token\":" + JsonEscape(agent_.token()) +
       ",\"error\":" + JsonEscape(agent_error_) + "}");
  } else if (cmd == "runJs" || cmd == "pageText") {
    Tab* t = Active();
    if (!t || !t->internal.empty() || !IsWeb(t->url)) { ok("{\"error\":\"Open a web page first.\"}"); return true; }
    if (SettingBool("banking_block_ai_read") && IsBankingUrl(t->url) && (cmd == "pageText" || m->GetBool("ai"))) { ok("{\"error\":\"Banking shield: the AI may not read the page of a bank.\"}"); return true; }
    const std::string expr = cmd == "pageText" ? "document.body?document.body.innerText.slice(0,20000):''" : Str(m, "code");
    const std::string url = t->url;
    const bool text = cmd == "pageText";
    Evaluate(t, expr, [cb, text, url](bool good, const std::string& json) {
      CefRefPtr<CefValue> r = CefParseJSON(json, JSON_PARSER_RFC);
      std::string val, err;
      if (good && r && r->GetType() == VTYPE_DICTIONARY) {
        CefRefPtr<CefDictionaryValue> d = r->GetDictionary();
        if (d->HasKey("exceptionDetails")) err = "The page script raised an error.";
        else if (d->HasKey("result") && d->GetType("result") == VTYPE_DICTIONARY) {
          CefRefPtr<CefValue> x = d->GetDictionary("result")->GetValue("value");
          if (x) val = x->GetType() == VTYPE_STRING ? x->GetString().ToString() : CefWriteJSON(x, JSON_WRITER_DEFAULT).ToString();
        }
      } else err = "Could not run on this page.";
      cb->Success(text ? "{\"text\":" + JsonEscape(val) + ",\"url\":" + JsonEscape(url) + "}" : "{\"value\":" + JsonEscape(val) + ",\"error\":" + JsonEscape(err) + "}");
    });
  } else if (HandleFeatureCommand(cmd, m, cb, Active())) {
  } else { cb->Failure(404, "unknown command"); }
  return true;
}

void Shell::Command(int cmd) {
  if (IsExtShortcutId(cmd)) { RunExtShortcut(cmd); return; }
  Tab* t = Active();
  auto b = BrowserOf(t);
  switch (cmd) {
    case kNewTab: OpenTab(""); break;
    case kNewWindow: NewWindow(""); break;
    case kCloseTab: if (t) RequestCloseTab(t->id); break;
    case kFocusMode: ToggleFocusMode(); break;
    case kHelpPage: OpenTab("sps://help", true, false); break;
    case kChromeMv3Win: OpenChromeMv3TestWindow(); break;
    case kFocusAddress: if (chrome_view_) { chrome_view_->RequestFocus(); EmitTo(chrome_view_, "focusAddress", "null"); } break;
    case kReload: if (b) { if (t->loading) b->StopLoad(); else b->Reload(); } break;
    case kBack: if (b && b->CanGoBack()) b->GoBack(); break;
    case kForward: if (b && b->CanGoForward()) b->GoForward(); break;
    case kDevTools:
      if (b && b->GetHost() && t) {
        if (devtools_view_ && devtools_tab_id_ == t->id) { CloseDevToolsPanel(); }
        else {
          if (devtools_view_) CloseDevToolsPanel();
          devtools_tab_id_ = t->id;
          ApplyDevToolsLook(b);
          CefWindowInfo wi;
          wi.bounds = CefRect(120, 80, 1100, 720);
          b->GetHost()->ShowDevTools(wi, new DevToolsClient(this), CefBrowserSettings(), CefPoint());
        }
      }
      break;
    case kPrint: OpenPrintTab(); break;
    case kTrust: ShowPanel(panel_name_ == "trust" && panel_open_ ? "" : "trust"); break;
    case kHistory: ShowPanel(panel_name_ == "history" && panel_open_ ? "" : "history"); break;
    case kLab: ShowPanel(panel_name_ == "lab" && panel_open_ ? "" : "lab"); break;
    case kAi: ShowPanel(panel_name_ == "ai" && panel_open_ ? "" : "ai"); break;
    case kBookmark: {
      if (!t || !t->internal.empty() || !IsWeb(t->url)) break;
      CefRefPtr<CefValue> v = store_.Get("bookmarks");
      CefRefPtr<CefListValue> list = v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create();
      CefRefPtr<CefListValue> out = CefListValue::Create();
      bool had = false;
      for (size_t i = 0; i < list->GetSize(); ++i) {
        if (list->GetDictionary(i)->GetString("url") == t->url) { had = true; continue; }
        out->SetDictionary(out->GetSize(), list->GetDictionary(i)->Copy(false));
      }
      if (!had) { CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create(); e->SetString("url", t->url); e->SetString("title", t->title); out->SetDictionary(out->GetSize(), e); }
      CefRefPtr<CefValue> nv = CefValue::Create();
      nv->SetList(out);
      store_.Set("bookmarks", nv);
      PushState();
      break;
    }
    case kReopen: if (!closed_urls_.empty()) { std::string u = closed_urls_.back(); closed_urls_.pop_back(); if (!closed_info_.empty()) closed_info_.pop_back(); OpenTab(u); } break;
    case kPrivate: OpenTab("", true, true); break;
    case kFind: if (chrome_view_) { chrome_view_->RequestFocus(); EmitTo(chrome_view_, "openFind", "null"); } break;
    case kZoomIn: case kZoomOut: case kZoomReset: if (b && t) {
      const double step = std::max(1.0, std::min(50.0, SettingNum("page_zoom_step"))) / 100.0;   // page_zoom_step: percent per press
      double z;
      if (cmd == kZoomReset) z = DefaultZoomLevel();
      else z = std::log(std::max(0.25, std::min(5.0, std::pow(1.2, t->zoom) + (cmd == kZoomIn ? step : -step)))) / std::log(1.2);
      z = std::max(-7.6, std::min(8.8, z));
      t->zoom = z; b->GetHost()->SetZoomLevel(z);
      CefRefPtr<CefDictionaryValue> zd = store_.Dict("zoom");
      if (!t->priv) { if (std::fabs(z - DefaultZoomLevel()) < 0.01) zd->Remove(HostOf(t->url)); else zd->SetDouble(HostOf(t->url), z); store_.Save(); }
      const int zpct = static_cast<int>(100 * std::pow(1.2, z) + 0.5);
      if (chrome_view_) EmitTo(chrome_view_, "zoomChanged", "{\"pct\":" + std::to_string(zpct) + "}");
    } break;
    case kClearData: ShowPanel("privacy"); break;
    case kDownloads: if (chrome_view_) EmitTo(chrome_view_, "openDownloadsDrop", "null"); break;
    case kFullscreen: if (window_) { window_->SetFullscreen(!window_->IsFullscreen()); ApplyLayout(); CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->ApplyLayout(); }, CefRefPtr<Shell>(this)), 250); } break;
    case kPalette: if (chrome_view_) { chrome_view_->RequestFocus(); EmitTo(chrome_view_, "openPalette", "null"); } break;
    case kNextTab: case kPrevTab: {
      if (tabs_.size() < 2) break;
      size_t i = 0;
      for (; i < tabs_.size(); ++i) if (tabs_[i].id == active_) break;
      i = cmd == kNextTab ? (i + 1) % tabs_.size() : (i + tabs_.size() - 1) % tabs_.size();
      ActivateTab(tabs_[i].id);
      break;
    }
    default:
      if (cmd >= kTab1 && cmd < kTab1 + 9 && !tabs_.empty()) {
        const size_t i = cmd == kTab1 + 8 ? tabs_.size() - 1 : static_cast<size_t>(cmd - kTab1);
        if (i < tabs_.size()) ActivateTab(tabs_[i].id);
      }
  }
}

bool Shell::CanCloseAll() {
  // a window-close request that arrives right after a tab was closed comes from the tab, not from the person: ignore it
  if (!tabs_.empty() && std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() < no_window_close_until_ms_) return false;
  if (!close_confirmed_ && tabs_.size() > 1 && SettingBool("confirm_before_close")) {
    EmitBar("quit", "quit", "Close the browser? " + std::to_string(tabs_.size()) + " tabs are open.", {"Close", "Stay"});
    return false;
  }
  window_close_until_ms_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 20000;   // the person asked to close the window: DoClose must let CEF finish that close
  for (auto& t : tabs_) { auto b = BrowserOf(&t); if (b && !b->GetHost()->TryCloseBrowser()) return false; }
  return true;
}

std::vector<Shell*> Shell::ShellsOpen() { return g_shells; }

void Shell::OnWindowGone() {
  if (picker_ && g_after_pick) { auto go = std::move(g_after_pick); g_after_pick = nullptr; go(ProfileName()); }   // the picker was closed without a choice: start with the profile that was in use
  gone_ = true;   // callbacks that still arrive while the tabs close must not touch the UI or the store
  { std::ofstream tr(data_dir_ + "/crash_trace.txt", std::ios::app); tr << "window closed (" << g_shells.size() << " window(s) open before)\n"; }
  if (g_shells.size() > 1 && !app_mode_) RememberClosedWindow();
  if (g_shells.size() <= 1) InstallReadyUpdateOnQuit();   // a downloaded update installs silently when the last window closes
  g_shells.erase(std::remove(g_shells.begin(), g_shells.end(), this), g_shells.end());
  const bool last = g_shells.empty();
  sbx_monitor_.Stop();
  if (last) { Quit_Cleanup(); AiShutdown(); }
  agent_.Stop();
  tabs_.clear();
  retired_views_.clear();
  dev_pending_.clear();
  window_ = nullptr; root_ = nullptr; body_ = nullptr; content_ = nullptr; chrome_view_ = nullptr; overlay_view_ = nullptr; overlay_ctrl_ = nullptr; panel_view_ = nullptr; wp_view_ = nullptr; side_view_ = nullptr; side_fly_view_ = nullptr; side_fly_ctrl_ = nullptr; status_view_ = nullptr; content_layout_ = nullptr; client_ = nullptr; router_ = nullptr;
  if (last) { sync_pass_.assign(sync_pass_.size(), '\0'); CefQuitMessageLoop(); }
  else if (sibling_) CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> self) { g_keep.erase(std::remove(g_keep.begin(), g_keep.end(), self), g_keep.end()); }, CefRefPtr<Shell>(this)));
}

// ───────────────────────── windows ─────────────────────────

bool Shell::PreparePicker() {
  store_.Load(data_dir_ + "/store.json");
  CefRefPtr<CefValue> pv = store_.Get("profiles");
  CefRefPtr<CefValue> wv = store_.Get("watchdog_restart");
  if (wv && wv->GetType() == VTYPE_BOOL && wv->GetBool()) return false;   // restarted by the memory watchdog: straight back into the same profile
  return Setting("profile_picker_on_start", true) && start_url_.empty();
}
std::map<std::string, std::shared_ptr<Store>>& Shell::GlobalProfileStores() {
  static std::map<std::string, std::shared_ptr<Store>> m;
  return m;
}
std::string Shell::ProfileDataDir() {
  const std::string n = ProfileName();
  if (n.empty() || n == "Default") return data_dir_;
  return data_dir_ + "/profiles/" + n;
}
std::shared_ptr<Store> Shell::StoreForProfile(const std::string& profile) {
  const std::string key = (profile.empty() || profile == "Default") ? "" : profile;
  auto& m = GlobalProfileStores();
  auto it = m.find(key);
  if (it != m.end() && it->second) return it->second;
  auto st = std::make_shared<Store>();
  if (key.empty()) {
    st->Load(data_dir_ + "/store.json");
  } else {
    std::error_code ec;
    const std::string pdir = data_dir_ + "/profiles/" + key;
    fs::create_directories(pdir, ec);
    st->Load(pdir + "/store.json");
  }
  m[key] = st;
  return st;
}
Store& Shell::GlobalStore() {
  return *StoreForProfile("");
}
void Shell::StartPickerThen(std::function<void(const std::string&)> go) {
  g_after_pick = std::move(go);
  CefRefPtr<Shell> s = new Shell("sps://profiles", app_version_, exe_dir_, data_dir_, 0, StoreForProfile(""));
  s->SetAppMode("Choose a profile - SPS Browser", false);
  s->picker_ = true;
  g_keep.push_back(s);
  s->Create();
}
std::string Shell::LastProfileName() {
  Store& gs = GlobalStore();
  std::string p = gs.Dict("settings")->HasKey("profile") ? gs.Dict("settings")->GetString("profile").ToString() : std::string();
  return p.empty() ? "Default" : p;
}
std::string Shell::ProfileName() {
  if (profile_set_) return profile_.empty() ? "Default" : profile_;
  return LastProfileName();
}
std::vector<std::string> Shell::OpenProfiles() {
  std::vector<std::string> out;
  for (Shell* x : g_shells) if (!x->picker_ && !x->app_mode_ && x->window_) {
    const std::string n = x->ProfileName();
    if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
  }
  return out;
}
bool Shell::FocusProfileWindow(const std::string& name) {
  for (Shell* x : g_shells) if (!x->picker_ && !x->app_mode_ && x->window_ && x->ProfileName() == name) { x->window_->Show(); x->window_->Activate(); return true; }
  return false;
}
void Shell::OpenProfileWindow(const std::string& n, bool force_new, const std::string& start_url) {
  for (Shell* x : g_shells) if (!x->picker_ && !x->profile_set_) x->SetProfile(x->ProfileName());
  Store& gs = GlobalStore();
  gs.Dict("settings")->SetString("profile", n == "Default" ? "" : n);
  gs.Save();
  if (!force_new) {
    for (Shell* x : g_shells) if (!x->picker_ && !x->app_mode_ && x->window_ && x->ProfileName() == n) {
      if (!start_url.empty()) x->OpenTab(start_url, true, false);
      x->window_->Show();
      x->window_->Activate();
      return;
    }
  }
  CefRefPtr<Shell> s = new Shell(start_url, app_version_, exe_dir_, data_dir_, 0, StoreForProfile(n));
  s->SetProfile(n);
  g_keep.push_back(s);
  s->Create();
}
void Shell::OpenFromOsInLastProfile(const std::string& target) {
  const std::string last = LastProfileName();
  // Prefer an already-open window of the last opened profile.
  for (Shell* x : g_shells) {
    if (!x->picker_ && !x->app_mode_ && x->window_ && x->ProfileName() == last) {
      x->OpenFromOs(target);
      return;
    }
  }
  // If that profile's window is closed, open the file/link directly in that last profile.
  const std::string url = target.empty() ? std::string() : NormalizeOsTarget(target);
  if (!target.empty() && url.empty()) {
    OpenFromOs(target);
    return;
  }
  OpenProfileWindow(last, true, url);
}
bool Shell::HasMultipleProfiles() {
  CefRefPtr<CefValue> pv = GlobalStore().Get("profiles");
  const size_t total = 1 + (pv && pv->GetType() == VTYPE_LIST ? pv->GetList()->GetSize() : 0);
  return total > 1;
}
bool Shell::ProfilesLeftToOpen() {
  CefRefPtr<CefValue> pv = GlobalStore().Get("profiles");
  const size_t total = 1 + (pv && pv->GetType() == VTYPE_LIST ? pv->GetList()->GetSize() : 0);
  return total > 1 && total > OpenProfiles().size();
}
// A profile was chosen in the picker window: at start-up the first window is created in it, later a new window opens (windows of different profiles run side by side).
void Shell::PickerDone(const std::string& profile, bool force_new) {
  CefRefPtr<CefWindow> pw = window_;
  // windows that followed the stored default keep their profile from now on
  for (Shell* x : g_shells) if (!x->picker_ && !x->profile_set_) x->SetProfile(x->ProfileName());
  Store& gs = GlobalStore();
  gs.Dict("settings")->SetString("profile", profile == "Default" ? "" : profile);
  gs.Save();
  auto go = std::move(g_after_pick);
  g_after_pick = nullptr;
  if (go) go(profile);
  else if (force_new || !FocusProfileWindow(profile)) {
    CefRefPtr<Shell> s = new Shell(std::string(), app_version_, exe_dir_, data_dir_, 0, StoreForProfile(profile));
    s->SetProfile(profile);
    g_keep.push_back(s);
    s->Create();
  }
  CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefWindow> w) { if (w) w->Close(); }, pw));
}
void Shell::ShowOverlay(const std::string& kind, const std::string& html, int x, int y, int w, int h, const std::string& align, bool focus, const std::string& cls) {
  if (!overlay_ctrl_ || !overlay_view_ || !root_) return;
  const bool same_omni = overlay_open_ && ov_kind_ == "omni" && kind == "omni";
  ov_kind_ = kind;
  ov_x_ = x;
  ov_y_ = y;
  ov_align_ = align;
  overlay_open_ = true;
  if (!same_omni) {
    ResizeOverlay(w, h);
    overlay_ctrl_->SetVisible(true);
    overlay_view_->SetVisible(true);
  }
  EmitTo(overlay_view_, "overlayOpen", "{\"kind\":" + JsonEscape(kind) + ",\"html\":" + JsonEscape(html) + ",\"cls\":" + JsonEscape(cls) + "}");
  if (focus) {
    overlay_view_->RequestFocus();
    if (auto ob = overlay_view_->GetBrowser()) if (auto oh = ob->GetHost()) oh->SetFocus(true);
    auto focus_ov = [](CefRefPtr<Shell> s, std::string k) {
      if (!s || s->gone_ || !s->overlay_open_ || s->ov_kind_ != k || !s->overlay_view_) return;
      s->overlay_view_->RequestFocus();
      if (auto ob = s->overlay_view_->GetBrowser()) if (auto oh = ob->GetHost()) oh->SetFocus(true);
    };
    CefPostTask(TID_UI, base::BindOnce(focus_ov, CefRefPtr<Shell>(this), kind));
    CefPostDelayedTask(TID_UI, base::BindOnce(focus_ov, CefRefPtr<Shell>(this), kind), 35);
  } else if (!same_omni && chrome_view_) {
    chrome_view_->RequestFocus();
    if (kind == "omni") {
      EmitTo(chrome_view_, "keepOmniFocus", "{}");
      auto restore = [](CefRefPtr<Shell> s) {
        if (!s || s->gone_ || !s->overlay_open_ || s->ov_kind_ != "omni" || !s->chrome_view_) return;
        s->chrome_view_->RequestFocus();
        s->EmitTo(s->chrome_view_, "keepOmniFocus", "{}");
      };
      CefPostTask(TID_UI, base::BindOnce(restore, CefRefPtr<Shell>(this)));
      CefPostDelayedTask(TID_UI, base::BindOnce(restore, CefRefPtr<Shell>(this)), 45);
      CefPostDelayedTask(TID_UI, base::BindOnce(restore, CefRefPtr<Shell>(this)), 120);
    }
  }
}
void Shell::ResizeOverlay(int w, int h) {
  if (!overlay_ctrl_ || !root_) return;
  const CefRect rb = root_->GetBounds();
  const CefRect cb = chrome_view_ ? chrome_view_->GetBounds() : CefRect(0, 0, rb.width, 90);
  const int top_y = ov_y_ > 0 ? ov_y_ : (cb.y + cb.height);
  const int max_w = std::max(240, rb.width - 16);
  const int max_h = std::max(180, rb.height - top_y - 12);
  ov_w_ = std::max(220, std::min(w > 0 ? w : 420, max_w));
  ov_h_ = std::max(60, std::min(h > 0 ? h : 360, max_h));
  int ox = ov_x_;
  if (ov_align_ == "right") ox = std::max(8, rb.width - ov_w_ - 8);
  else if (ov_align_ == "center") ox = std::max(8, (rb.width - ov_w_) / 2);
  else ox = std::max(8, std::min(ov_x_, rb.width - ov_w_ - 8));
  overlay_ctrl_->SetBounds(CefRect(ox, top_y, ov_w_, ov_h_));
}
void Shell::HideOverlay(bool notify_chrome) {
  if (!overlay_open_) return;
  overlay_open_ = false;
  const std::string k = ov_kind_;
  ov_kind_.clear();
  if (overlay_ctrl_) overlay_ctrl_->SetVisible(false);
  if (overlay_view_) overlay_view_->SetVisible(false);
  EmitTo(overlay_view_, "overlayClear", "{}");
  if (notify_chrome && chrome_view_) EmitTo(chrome_view_, "overlayClosed", "{\"kind\":" + JsonEscape(k) + "}");
}
void Shell::ShowSideFlyout(bool on) {
  if (!side_fly_ctrl_ || !side_fly_view_ || !root_ || !body_) return;
  const bool allow = on && SettingBool("vertical_tabs") && SettingBool("sidebar_visible") && !vert_pinned_ && !sidebar_open_ && !app_mode_;
  side_fly_open_ = allow;
  if (allow) {
    ResizeSideFlyout();
    side_fly_ctrl_->SetVisible(true);
    side_fly_view_->SetVisible(true);
    EmitTo(side_fly_view_, "sideFly", "true");
  } else {
    EmitTo(side_fly_view_, "sideFly", "false");
    side_fly_ctrl_->SetVisible(false);
    side_fly_view_->SetVisible(false);
  }
}
void Shell::ResizeSideFlyout() {
  if (!side_fly_ctrl_ || !root_ || !body_) return;
  const CefRect bb = body_->GetBounds();
  const int w = SideExpandedWidth();
  const int h = std::max(120, bb.height);
  side_fly_ctrl_->SetBounds(CefRect(bb.x, bb.y, w, h));
}
void Shell::OpenPopupWindow(CefRefPtr<CefBrowserView> popup) {
  CefRefPtr<CefBrowser> b = popup->GetBrowser();
  CefRefPtr<CefWindow> w = CefWindow::CreateTopLevelWindow(new PopupWinDel(this, popup, next_popup_.w, next_popup_.h));
  if (b) popup_wins_[b->GetIdentifier()] = w;
}
void Shell::OpenChromeMv3TestWindow() {
  // Use native top-level Chrome-runtime window creation (never CefWindow::AddChildView inside
  // PopupWinDel, which triggered a fatal 0x80000003 CHECK in libcef.dll).
  CefWindowInfo wi;
  wi.runtime_style = CEF_RUNTIME_STYLE_CHROME;
#if defined(_WIN32)
  wi.SetAsPopup(nullptr, "SPS Browser — Extensions (MV3)");
#endif
  wi.bounds = CefRect(120, 80, 1200, 780);
  CefBrowserSettings bs;
  CefRefPtr<CefClient> client = new ChromeMv3Client(this);
  const bool started = CefBrowserHost::CreateBrowser(wi, client, "chrome://extensions", bs, nullptr, nullptr);
  if (started) {
    Notice("SPS Extensions Window",
           "Normal SPS Browser tabs cannot run native Chrome MV3 extensions yet, so this opened in a dedicated SPS Extensions window.",
           false);
    LogEvent("extensions", "sps-mv3", "opened dedicated SPS Extensions (MV3) window");
  } else {
    Notice("SPS Extensions Window",
           "Could not open the dedicated MV3 extensions window; showing SPS Extensions instead.",
           false);
    OpenInternal("sps://extensions");
  }
}
void Shell::PopupBrowserClosed(CefRefPtr<CefBrowser> b) {
  auto it = popup_wins_.find(b->GetIdentifier());
  if (it == popup_wins_.end()) return;
  CefRefPtr<CefWindow> w = it->second;
  popup_wins_.erase(it);
  CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefWindow> x) { if (x) x->Close(); }, w));
}
bool Shell::Frameless() {
#if defined(__APPLE__)
  return false;
#else
  return !app_mode_ && !picker_ && SettingBool("custom_titlebar");
#endif
}
void Shell::SetDragRegions(CefRefPtr<CefBrowser> b, const std::vector<CefDraggableRegion>& regions) {
  if (!window_ || !chrome_view_ || !b) return;
  auto cb = chrome_view_->GetBrowser();
  if (!cb || !cb->IsSame(b)) return;
  const CefRect r = chrome_view_->GetBounds();
  std::vector<CefDraggableRegion> out;
  for (CefDraggableRegion d : regions) { d.bounds.x += r.x; d.bounds.y += r.y; out.push_back(d); }
  window_->SetDraggableRegions(out);
}
std::string Shell::WindowCtl(const std::string& op) {
  if (window_) {
    if (op == "min") window_->Minimize();
    else if (op == "max") { if (window_->IsMaximized()) window_->Restore(); else window_->Maximize(); }
    else if (op == "close") window_->Close();
  }
  return std::string("{\"ok\":true,\"frameless\":") + (Frameless() ? "true" : "false") + ",\"max\":" + (window_ && window_->IsMaximized() ? "true" : "false") + "}";
}
void Shell::OpenSearchTab(const std::string& text) {
  CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
  std::string engine = (st->HasKey("search_engine") && st->GetType("search_engine") == VTYPE_STRING) ? st->GetString("search_engine").ToString() : "";
  if (engine.empty()) engine = "https://www.google.com/search?q=";
  Tab* t = Active();
  OpenTab(engine + CefURIEncode(text, false).ToString(), true, t && t->priv);
}
void Shell::InspectAt(CefRefPtr<CefBrowser> b, int x, int y) {
  if (!b || !b->GetHost() || gone_) return;
  HideOverlay(true);
  CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, CefRefPtr<CefBrowser> br, int ix, int iy) {
    if (!s || s->gone_ || !br || !br->GetHost()) return;
    Tab* t = s->ByBrowser(br);
    const int tid = t ? t->id : 0;
    if (s->devtools_view_ && s->devtools_tab_id_ != tid) s->CloseDevToolsPanel();
    s->devtools_tab_id_ = tid;
    s->ApplyDevToolsLook(br);
    CefWindowInfo wi;
    wi.bounds = CefRect(120, 80, 1100, 720);
    br->GetHost()->ShowDevTools(wi, new DevToolsClient(s), CefBrowserSettings(), CefPoint(ix, iy));
  }, CefRefPtr<Shell>(this), b, x, y));
}
void Shell::AttachDevToolsView(CefRefPtr<CefBrowserView> opener, CefRefPtr<CefBrowserView> popup) {
  if (!popup || gone_) return;
  if (devtools_view_ && devtools_view_.get() != popup.get()) {
    CefRefPtr<CefBrowserView> prev_v = devtools_view_;
    devtools_view_ = nullptr;
    if (auto prev_b = prev_v->GetBrowser()) {
      auto it = popup_wins_.find(prev_b->GetIdentifier());
      if (it != popup_wins_.end()) {
        CefRefPtr<CefWindow> old_w = it->second;
        popup_wins_.erase(it);
        if (old_w) CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefWindow> x) { if (x) x->Close(); }, old_w));
      }
    }
  }
  devtools_view_ = popup;
  if (opener && opener->GetBrowser()) {
    if (Tab* ot = ByBrowser(opener->GetBrowser())) devtools_tab_id_ = ot->id;
  }
  // CEF Views only supports Chrome runtime style for DevTools popups; host it in a
  // matching Chrome-style CefWindow so DevTools opens cleanly without crashing.
  if (!popup->GetWindow()) {
    CefRefPtr<CefWindow> w = CefWindow::CreateTopLevelWindow(
        new PopupWinDel(this, popup, 1100, 720, "DevTools - SPS Browser", CEF_RUNTIME_STYLE_CHROME));
    if (auto b = popup->GetBrowser(); b && w) popup_wins_[b->GetIdentifier()] = w;
  } else if (auto b = popup->GetBrowser()) {
    popup_wins_[b->GetIdentifier()] = popup->GetWindow();
  }
}
bool Shell::IsDevToolsBrowser(CefRefPtr<CefBrowser> b) {
  if (!b || !devtools_view_) return false;
  auto db = devtools_view_->GetBrowser();
  return db && db->IsSame(b);
}
void Shell::DevToolsClosed(CefRefPtr<CefBrowser> b) {
  if (!IsDevToolsBrowser(b)) return;
  devtools_view_ = nullptr;
  devtools_tab_id_ = 0;
}
void Shell::CloseDevToolsPanel() {
  CefRefPtr<CefBrowserView> dv = devtools_view_;
  const int tid = devtools_tab_id_;
  devtools_view_ = nullptr;
  devtools_tab_id_ = 0;
  if (devtools_panel_) devtools_panel_->SetVisible(false);
  CefRefPtr<CefWindow> win;
  if (dv) {
    if (auto db = dv->GetBrowser()) {
      auto it = popup_wins_.find(db->GetIdentifier());
      if (it != popup_wins_.end()) {
        win = it->second;
        popup_wins_.erase(it);
      }
    }
  }
  if (win) {
    CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefWindow> x) { if (x) x->Close(); }, win));
  } else if (tid) {
    if (Tab* dt = ById(tid)) {
      if (auto db = BrowserOf(dt); db && db->GetHost()) db->GetHost()->CloseDevTools();
    }
  }
}
void Shell::ShowWebPanel(const std::string& url) {
  if (!wp_view_ || gone_) return;
  if (url.empty()) {
    wp_open_ = false;
    wp_view_->SetVisible(false);
    ApplyLayout();
    return;
  }
  if (!IsWeb(url)) return;
  wp_open_ = true;
  if (wp_url_ != url) {
    wp_url_ = url;
    if (auto b = wp_view_->GetBrowser()) b->GetMainFrame()->LoadURL(url);
  }
  ApplyLayout();
  wp_view_->RequestFocus();
}
void Shell::OpenProfilePicker() {
  for (Shell* x : g_shells) if (x->picker_) { if (x->window_) { x->window_->Show(); x->window_->Activate(); } return; }
  g_after_pick = nullptr;
  CefRefPtr<Shell> s = new Shell("sps://profiles", app_version_, exe_dir_, data_dir_, 0, StoreForProfile(""));
  s->SetAppMode("Choose a profile - SPS Browser", false);
  s->picker_ = true;
  g_keep.push_back(s);
  s->Create();
}

void Shell::NewWindow(const std::string& url) {
  const std::string pn = ProfileName();
  CefRefPtr<Shell> s = new Shell(url, app_version_, exe_dir_, data_dir_, 0, StoreForProfile(pn));
  s->SetProfile(pn);
  g_keep.push_back(s);
  s->Create();
}
void Shell::NewAppWindow(const std::string& url, const std::string& name, bool pip) {
  const std::string pn = ProfileName();
  CefRefPtr<Shell> s = new Shell(url, app_version_, exe_dir_, data_dir_, 0, StoreForProfile(pn));
  s->SetProfile(pn);
  s->SetAppMode(name, pip);
  g_keep.push_back(s);
  s->Create();
}
void Shell::MoveTabToNewWindow(int id) {
  Tab* t = ById(id);
  if (!t) return;
  std::string url = t->internal.empty() || t->internal == "settings" ? t->url : "";
  if (t->internal == "warning") url = "";
  const bool priv = t->priv;
  if (tabs_.size() <= 1 && !priv) return;  // moving the only tab would just leave an empty window behind
  NewWindow(url);
  if (priv && !g_keep.empty()) { /* a private tab keeps no state anyway: the new window starts a fresh private tab */ g_keep.back()->OpenTab("", true, true); }
  CloseTab(id);
}
void Shell::OnSettingChanged(const std::string& key) {
  for (Shell* s : std::vector<Shell*>(g_shells)) s->OnSettingChangedLocal(key);
}

}  // namespace sps
