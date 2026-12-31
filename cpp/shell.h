// SPS Browser window. The chrome (tabs, toolbar, side panel) is HTML/CSS in ui/ shown in CEF views; the C++ side owns tabs, safety
// checks, storage and the bridge. Web pages never get the bridge: only our own ui/ browsers (checked by browser identity).
#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <map>
#include <set>
#include <chrono>
#include <string>
#include <vector>

#include "agent.h"
#include "include/cef_client.h"
#include "include/cef_cookie.h"
#include "include/cef_download_handler.h"
#include "include/cef_permission_handler.h"
#include "include/wrapper/cef_message_router.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_overlay_controller.h"
#include "include/views/cef_panel.h"
#include "include/views/cef_window.h"
#include "safety.h"
#include "sandbox.h"

namespace sps {

bool AiEngineRunning();   // the local model server is up (localai.cc)
void AiShutdown();   // stops the local model server (localai.cc)

class Store {  // tiny JSON key/value file (bookmarks, history, settings)
 public:
  void Load(const std::string& path);
  CefRefPtr<CefValue> Get(const std::string& key);
  bool Set(const std::string& key, CefRefPtr<CefValue> v);
  CefRefPtr<CefDictionaryValue> Dict(const std::string& key);  // creates when missing
  void Save();
  std::recursive_mutex& Mutex() const { return mu_; }
 private:
  mutable std::recursive_mutex mu_;
  std::string path_;
  CefRefPtr<CefDictionaryValue> root_;
};

class Shell : public CefBaseRefCounted, public CefMessageRouterBrowserSide::Handler {
 public:
  Shell(const std::string& start_url, const std::string& app_version, const std::string& exe_dir, const std::string& data_dir, int cdp_port, std::shared_ptr<Store> shared = nullptr);
  void Create();
  void SetWindow(CefRefPtr<CefWindow> w);
  void Start();
  void CheckUpdates(bool manual = false);   // manual: the person pressed the button (result is stored for the page; no second timer)

  struct Tab {
    int id = 0;
    CefRefPtr<CefBrowserView> view;
    std::string title = "New tab", url, favicon, internal, pending_url;
    bool loading = false, can_back = false, can_fwd = false;
    bool priv = false, pinned = false, muted = false, sleeping = false, dark = false, no_images = false;
    std::string profile;     // empty = Default
    std::string group;       // tab group name, empty = none
    int blocked = 0;         // ads/trackers blocked on this page
    bool audible = false;          // playing sound (audio indicator)
    bool dirty = false;            // the page has typed-in form text that was not sent (confirm_on_form_close)
    bool block_notified = false;   // notify_blocked: the one message for this page was shown
    double zoom = 0.0;
    long long last_active = 0;
    int crash_count = 0;
    long long last_crash_ms = 0;
    PageCheck check;
    std::string upgraded_from;   // plain-http address that was upgraded to https (to explain a failed upgrade)
    bool upgrade_strict = false, untrusted = false;   // untrusted: looks like an imitation site (setting sandbox_untrusted_sites)
    CefRefPtr<CefRegistration> dev_reg;
  };

  bool WindowCloseRequested() const { return window_close_until_ms_ > 0 && static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()) < window_close_until_ms_; }
  int OpenTab(const std::string& url, bool activate = true, bool priv = false);
  // Closes a tab's page. The view must leave the window FIRST: while it is still inside the window, closing a Views-hosted browser closes the whole
  // browser window (that is why closing one tab closed everything).
  void DetachAndClose(CefRefPtr<CefBrowserView> view);
  int OpenTabWithView(CefRefPtr<CefBrowserView> view, bool activate = true);
  void InheritFromOpener(int new_id, CefRefPtr<CefBrowserView> opener);   // private / profile / untrusted flags of a tab opened by a page
  void CloseTab(int id);
  void ActivateTab(int id);
  void Navigate(const std::string& text);
  void VaultStartup();                                   // load the lock record; open the vault at once when there is no lock
  bool VaultOpen(bool reload = false);                   // entries loaded? (false while locked or unreadable)
  void VaultClose();
  bool VaultSave();
  bool VaultKeyLoad(std::string* key_b64, bool allow_create);
  bool KeyFileLoad(const std::string& path, std::string* key_b64, bool allow_create);   // data key file shared by vault.key and vpn/store.key
  bool VpnStoreKey(std::string* key_b64);                  // key that seals the passwords / WireGuard keys of the VPN server list
  bool HandleVaultCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  bool HandlePinCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  void OpenInternal(const std::string& sps_url);   // sps://name: own page, settings section, side-panel tab or action (see internal_pages.h)
  std::string SupportInfoJson();                   // diagnostics + validated support-form link for sps://support
  std::string UiSettingsJson();                    // appearance keys only: the settings that low-privilege pages may read
  void Command(int cmd);
  Tab* ByBrowser(CefRefPtr<CefBrowser> b);
  Tab* ById(int id);
  Tab* Active();
  CefRefPtr<CefBrowser> BrowserOf(Tab* t);
  void PushState();
  void ShowWarning(Tab* t, const std::string& url);
  void ShowInternalPage(Tab* t, const std::string& kind, const std::string& title, const std::string& html);
  void ShowPanel(const std::string& name);
  void Notice(const std::string& text, const std::string& tip, bool bad);
  void RecordVisit(Tab* t);
  bool CanCloseAll();
  // ---- features (shell_features.cc) ----
  CefRefPtr<CefRequestContext> ContextFor(bool priv, const std::string& profile);
  bool AdBlockEnabledFor(const std::string& top_host);
  void CountBlocked(CefRefPtr<CefBrowser> b, const std::string& url = std::string());
  bool ThreatCheck(const std::string& url) ;
  void OnDownloadStarted(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefBeforeDownloadCallback> cb, const std::string& name, bool* handled);
  void OnDownloadChanged(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> cb);
  void OnPasswordSeen(CefRefPtr<CefBrowser> b, const std::string& url, const std::string& user, const std::string& pass);
  void AfterLoad(Tab* t);
  bool OnPermission(CefRefPtr<CefBrowser> b, const std::string& origin, uint32_t mask, bool media, std::function<void(bool)> decide);
  void OnFind(int count, int active);
  void RefreshLists(bool force);
  std::string DownloadsDir();
  void Quit_Cleanup();
  // shell_perf.cc: performance, recovery, housekeeping
  void PerfInit();
  void PerfShutdown();
  void PerfTick();
  void SaveSessionNow();
  void MemoryWatchdog();                // restarts the browser (same profile, same tabs) when it uses too much memory
  void WatchdogRestart(const std::string& why);
  void LogError(const std::string& what);
  // shell_site.cc: all images, SPS Lens, site information
  bool HandleSiteCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome);
  void LensSubmit();
  // shell_extras.cc: journeys, history export, price tracker, media hub, backup, browser import, internals, small tab tools
  void CheckExtensionUpdates(std::function<void(int checked, int updated, const std::string& names, const std::string& problem)> done);   // shell_ext.cc
  void NewAppWindow(const std::string& url, const std::string& name, bool pip);   // own window without toolbar: installed site apps and the floating Document Picture-in-Picture
  void SetAppMode(const std::string& name, bool pip) { app_mode_ = true; app_name_ = name; app_pip_ = pip; }
  bool HandleParityCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome);   // shell_parity.cc
  void ApplyExtShortcuts();
  void RunExtShortcut(int accelerator_id);
  void RememberClosedWindow();
  static bool IsExtShortcutId(int id);
  void CloseWindowNow();
  bool IsBankingUrl(const std::string& url);        // bank / payment site: the banking shield rules apply (shell_guard.cc)
  void BankingNote(const std::string& url);
  void ThreatWatchRun(bool manual);                 // daily look at the Chrome security news; protective switches when an attack is active
  void FetchInstaller(const std::string& url, const std::string& sha, long long size, const std::string& version, bool repair, bool install_now);
  static bool IsVersionNewer(const std::string& candidate, const std::string& current);
  void ClearStaleUpdates();
  bool LaunchReadyInstaller(bool close_browser = true);
  std::string UpdateNoticeUrl(bool beta);          // signed notice of THIS platform: SPS_UPDATE_<platform>.txt
  void RestartBrowser();                           // starts the same program again and closes every window (after an in-place update)
  void InstallReadyUpdateOnQuit();
  bool HandleGuardCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  void ScanUserFile(const std::string& path);   // manual "Scan a file" (shell_parity.cc)
  static void ApplyAllExtShortcuts();
  static void OpenInNewestWindow(const std::string& url);
  static std::vector<Shell*> ShellsOpen();
  void OpenFromOs(const std::string& target);   // a link or file handed over by the OS ("Open with", default browser): new tab + window to the front
  void OpenFromOsInLastProfile(const std::string& target);   // routes OS-opened links/files to the last opened profile window
  void DefaultBrowserPrompt();       // first start: slim bar "SPS Browser is not your default browser" (shell_extras.cc)
  void DefaultBrowserSeen();
  bool DefaultBrowserWasSeen();
  bool HandleExtrasCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome);
  void OnTabCrashed(CefRefPtr<CefBrowser> b, int status, const std::string& why);
  void ApplyDevToolsLook(CefRefPtr<CefBrowser> b);
  bool HandlePerfCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  bool HandleFeatureCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* active);
  void EmitBar(const std::string& id, const std::string& kind, const std::string& text, const std::vector<std::string>& buttons);
  void Toast(const std::string& text) { Notice(text, "", false); }
  int Sleepers();
  void OnWindowGone();
  bool Setting(const std::string& key, bool dflt);
  void ApplyPreferences();
  // ---- security settings applied to requests / navigations / certificates / page reports (shell_policy.cc) ----
  bool RequestPolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefRequest> req);   // true = cancel
  void ResponsePolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefRequest> req, CefRefPtr<CefResponse> resp);
  bool NavigationPolicy(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, const std::string& url, bool gesture, bool redirect, bool allowed);   // true = handled
  bool OnLoadFailed(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, int code, const std::string& text, const std::string& url);
  bool CertificateDecision(CefRefPtr<CefBrowser> b, int err, const std::string& url, bool allowed);   // true = continue
  void CspViolation(CefRefPtr<CefBrowser> b, const std::string& what);
  bool HstsKnown(const std::string& host);
  void HstsRemember(const std::string& host, const std::string& header);
  void LogEvent(const std::string& kind, const std::string& host, const std::string& detail);
  std::string SecLogJson(const std::string& kind);
  // ---- settings engine (shell_settings.cc) ----
  enum class RequestVerdict { kAllow, kBlock, kUpgrade };
  bool SettingBool(const std::string& key);
  double SettingNum(const std::string& key);
  std::string SettingStr(const std::string& key);
  CefRefPtr<CefDictionaryValue> AllSettings();
  CefRefPtr<CefDictionaryValue> SiteRuleFor(const std::string& host);
  std::string SiteMode(const std::string& host, const char* key);
  void ApplySiteRules(const std::string& host);
  RequestVerdict FilterRequest(const std::string& url, const std::string& top_host, int resource_type, bool main_frame, bool priv, std::string* reason);
  std::string GuardConfigJson(const std::string& host);
  CefRefPtr<CefDictionaryValue> ExtraInfoFor(const std::string& url, bool priv);
  void PushGuardConfig();
  void ApplyExtraPreferences(CefRefPtr<CefRequestContext> ctx);
  bool HandleSettingsCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  bool NeedsRestart(const std::string& key);
  void OnSettingChanged(const std::string& key);
  void SyncLockdown();
  // ---- tools (shell_tools.cc): windows, bulk tab actions, VPN, sync, extensions, print ----
  bool HandleToolsCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* t);
  bool HandleAiCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* t);
  void NewWindow(const std::string& url);
  bool PreparePicker();                                  // loads the store; true when the profile picker window must come first
  void StartPickerThen(std::function<void(const std::string&)> go);
  void SetProfile(const std::string& p) { profile_ = p == "Default" ? "" : p; profile_set_ = true; }
  std::string ProfileName();                             // "Default" or the profile of this window
  std::string LastProfileName();                         // last opened/switched profile stored globally
  std::string ProfileDataDir();                          // root data_dir_ for Default, data_dir_/profiles/<name> for others
  static std::map<std::string, std::shared_ptr<Store>>& GlobalProfileStores();
  std::shared_ptr<Store> StoreForProfile(const std::string& profile);
  Store& GlobalStore();                                  // root store.json (shared profile list, last-active profile)
  static std::vector<std::string> OpenProfiles();        // profiles that already have a window
  void OpenProfileWindow(const std::string& name, bool force_new = false, const std::string& start_url = "");       // that profile in its own window (forward when already open)
  bool ProfilesLeftToOpen();                             // more than one profile exists and one of them has no window
  bool HasMultipleProfiles();                            // more than one profile exists
  CefRefPtr<CefBrowserView> overlay_view() { return overlay_view_; }
  void SetOverlayController(CefRefPtr<CefOverlayController> c) { overlay_ctrl_ = c; if (overlay_ctrl_) overlay_ctrl_->SetVisible(false); }
  CefRefPtr<CefBrowserView> side_fly_view() { return side_fly_view_; }
  void SetSideFlyController(CefRefPtr<CefOverlayController> c) { side_fly_ctrl_ = c; if (side_fly_ctrl_) side_fly_ctrl_->SetVisible(false); }
  void ShowSideFlyout(bool on);
  void ResizeSideFlyout();
  void ShowOverlay(const std::string& kind, const std::string& html, int x, int y, int w, int h, const std::string& align, bool focus, const std::string& cls = "");
  void ResizeOverlay(int w, int h);
  void HideOverlay(bool notify_chrome = true);
  bool OverlayOpen() const { return overlay_open_; }
  const std::string& OverlayKind() const { return ov_kind_; }
  bool ShowInDropdown(const std::string& file_url, const std::string& title, const std::string& tab_url);   // false = open a tab instead
  bool force_tab_ = false;
  void OpenSearchTab(const std::string& text);
  void InspectAt(CefRefPtr<CefBrowser> b, int x, int y);   // DevTools, with that element selected
  void AttachDevToolsView(CefRefPtr<CefBrowserView> opener, CefRefPtr<CefBrowserView> popup);
  bool IsDevToolsBrowser(CefRefPtr<CefBrowser> b);
  void DevToolsClosed(CefRefPtr<CefBrowser> b);
  void CloseDevToolsPanel();
  void ShowWebPanel(const std::string& url);
  bool Frameless();                                      // custom title bar: the tab strip carries the window buttons
  void SetDragRegions(CefRefPtr<CefBrowser> b, const std::vector<CefDraggableRegion>& regions);
  std::string WindowCtl(const std::string& op);
  void OpenPopupWindow(CefRefPtr<CefBrowserView> popup);
  void OpenChromeMv3TestWindow();
  bool IsPopupWinBrowser(CefRefPtr<CefBrowser> b) { return b && popup_wins_.count(b->GetIdentifier()) > 0; }
  void PopupBrowserClosed(CefRefPtr<CefBrowser> b);
  bool FocusProfileWindow(const std::string& name);      // brings the window of that profile forward; false when none        // shows the picker window, then runs |go| (creates the main window in the chosen profile)
  void PickerDone(const std::string& profile, bool force_new = false);
  void AiHttpEmit(const std::string& json) { EmitTo(panel_view_, "aihttp", json); }   // answers of the local AI engine reach the panel here
  void OpenProfilePicker();                              // "Switch profile": the picker window again, a tab opens in the chosen profile
  void MoveTabToNewWindow(int id);
  void OpenSettingsTab(const std::string& page);
  void OpenPrintTab();
  void LoadExtensions();
  bool HandleExtCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);   // shell_ext.cc
  std::string InstallExtensionFolder(const std::string& src, const std::string& id, const std::string& source, const std::string& store_id);
  std::string SaveCustomExtension(CefRefPtr<CefDictionaryValue> m);
  std::string InstallExtensionData(const std::string& data, const std::string& source);
  // Installs a Chrome Web Store extension from a store page address (used when the store's own "Add to Chrome" button is clicked).
  bool InstallFromStorePage(const std::string& page_url);
  void PushStoreState();   // tells open Web Store pages whether their extension is installed here (the button reads "Add to Chrome" / "Remove from Chrome")
  void RemoveExtension(const std::string& id);   // delete an extension and refresh the toolbar
  bool ExtensionInstalled(const std::string& id);
  void OnFrameLoadEnd(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f);
  void InjectExtensions(Tab* t, CefRefPtr<CefFrame> f, bool start);
  // ---- browser-only SPS VPN (shell_vpn.cc) ----
  void VpnAutoConnect();                                   // after the first tab: connect when "auto connect" is on (browser or whole-PC mode)
  void VpnStartup();                                       // primary window, before the first context preference: configure the Rust manager, start the gateway
  void VpnSync(bool startup);                              // push the vpn_* settings into the Rust manager
  void VpnSettingChanged(const std::string& key);          // follow a changed vpn_* setting
  int VpnBrowserPort();                                    // > 0 while the browser sends all traffic to the local gateway
  bool VpnBrowserAuto(std::string* error);                 // try every stored server, fastest first
  // ---- Safe video player (shell_features.cc) ----
  bool SafePlayerOn();                                      // setting safe_player_on
  bool SafePlayerLocked();                                  // on AND protected by a PIN: switching it off / resetting needs the PIN
  bool SafePinOk(const std::string& pin, int* wait_seconds);   // true when no PIN is set or the PIN is right; 5 wrong tries pause further tries (30 s, doubling)
  bool HandleVpnbCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  void OnSettingChangedLocal(const std::string& key);
  void StartSandboxMonitor();
  void OnSandboxFile(const std::string& path);
  bool SandboxBarAction(const std::string& act);
  void OnFrameLoadStart(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f);
  void ShowLockdownPage(Tab* t, const std::string& url, const std::string& why_json);
  void ReloadFilters();
  void OnPageCommand(CefRefPtr<CefBrowser> b, const std::string& name);
  void OnDevResult(int id, bool ok, const std::string& json);
  bool IsTrusted(CefRefPtr<CefBrowser> b);
  std::string EngineText() const;
  const std::string& ui_prefix() const { return ui_prefix_; }
  CefRefPtr<CefClient> client() { return client_; }
  CefRefPtr<CefMessageRouterBrowserSide> router() { return router_; }

  // CefMessageRouterBrowserSide::Handler
  bool OnQuery(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int64_t query_id, const CefString& request, bool persistent,
               CefRefPtr<CefMessageRouterBrowserSide::Callback> callback) override;

  enum Cmd { kNewTab = 1, kCloseTab, kFocusAddress, kReload, kBack, kForward, kDevTools, kTrust, kNextTab, kPrevTab, kBookmark, kPrint,
             kHistory, kLab, kAi, kReopen, kPrivate, kFind, kZoomIn, kZoomOut, kZoomReset, kClearData, kDownloads, kFullscreen, kPalette, kNewWindow, kFocusMode, kHelpPage, kChromeMv3Win, kTab1 = 100 };

 private:
  using DevCb = std::function<void(bool ok, const std::string& json)>;
  void Evaluate(Tab* t, const std::string& expr, DevCb cb);
  void DevCall(Tab* t, const std::string& method, CefRefPtr<CefDictionaryValue> params, DevCb cb);
  std::string StateJson();
  void EmitTo(CefRefPtr<CefBrowserView> v, const std::string& event, const std::string& json);
  std::string TrustInfoJson();
  void EnsureAgent();

  std::string start_url_, app_version_, exe_dir_, data_dir_, ui_prefix_;
 public:
  void SetChromeHeight(int h);
  bool HandleMoreCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, Tab* t);
  bool OnJsDialog(CefRefPtr<CefBrowser> b, const std::string& origin, int type, const std::string& text, const std::string& def, CefRefPtr<CefJSDialogCallback> cb);
  void ScanDownload(uint32_t id, const std::string& path);
  int chrome_height() const { return chrome_h_; }
 private:
  int cdp_port_;
  CefRefPtr<CefWindow> window_;
  CefRefPtr<CefPanel> root_, body_, content_, devtools_panel_;
  CefRefPtr<CefBrowserView> chrome_view_, overlay_view_, panel_view_, wp_view_, side_view_, side_fly_view_, status_view_, devtools_view_;
  bool wp_open_ = false;
  std::string wp_url_;
  int devtools_tab_id_ = 0;
  CefRefPtr<CefOverlayController> overlay_ctrl_, side_fly_ctrl_;
  CefRefPtr<CefBoxLayout> content_layout_;
  bool sidebar_open_ = false, vert_pinned_ = false, side_fly_open_ = false, html_fs_ = false, close_confirmed_ = false;
  int split_id_ = 0, pending_close_id_ = 0;
  CefRefPtr<CefClient> client_;
  CefRefPtr<CefMessageRouterBrowserSide> router_;
  std::shared_ptr<Store> store_sp_;   // shared by every window of this process
  Store& store_;
  Agent agent_;
  std::string agent_error_;
  std::vector<Tab> tabs_;
  std::vector<CefRefPtr<CefBrowserView>> retired_views_;   // kept alive until OnWindowGone so RemoveChildView never UAFs
  std::map<int, DevCb> dev_pending_;
  // sign-in pop-ups (OAuth) open as their own small window, like in Chrome
 public:
  struct NextPopup { bool window = false; int w = 520, h = 680; } next_popup_;
 private:
  std::map<int, CefRefPtr<CefWindow>> popup_wins_;   // browser id -> its window
  std::string profile_;                   // profile of this window (empty = Default); profile_set_ false = follow the stored default
  bool profile_set_ = false;
  bool picker_ = false;                   // this window is the small "Who is using SPS Browser?" window
  long long window_close_until_ms_ = 0;   // set while the whole window is being closed (see Client::DoClose)
  long long no_window_close_until_ms_ = 0;   // closing a tab must never close the window (see DetachAndClose)
  long long last_store_install_ms_ = -100000;
  int ext_rev_ = 0;     // grows whenever an extension is added from the native side (the toolbar re-reads its list)
  bool gone_ = false;   // OnWindowGone() ran
  int active_ = -1, next_id_ = 1, dev_id_ = 1000;
  bool ui_ready_ = false, overlay_ready_ = false, overlay_open_ = false, panel_ready_ = false, panel_open_ = false;
  int ov_x_ = 0, ov_y_ = 90, ov_w_ = 400, ov_h_ = 400;
  std::string ov_align_ = "left", ov_kind_;
  std::string panel_name_, notice_, notice_tip_;
  bool notice_bad_ = false;
  // features
 public:
  struct Dl { uint32_t id = 0; std::string name, url, path, state = "progress"; int percent = 0; long long bytes = 0, total = 0, prev_bytes = 0, prev_ms = 0, speed_bps = 0, eta_sec = -1; CefRefPtr<CefDownloadItemCallback> cb; std::string scan; bool trusted = false, held = false, queued = false, user_paused = false, auto_open = false; long long op_until_ms = 0; std::string want_state; std::string verdict, why; };
  std::vector<Dl> downloads_;
  std::set<std::string> dl_retry_;               // urls retried once through the native Save-as box after a failed automatic save
  std::set<std::string> dl_fast_skip_;           // urls that fell back to normal single-stream Chromium download
  std::string target_for_;
  // shell_downloads.cc
  struct BigDl { CefRefPtr<CefBeforeDownloadCallback> cb; Dl dl; std::string path; bool ask = false; };
  void DownloadBegin(BigDl b);
  void EmitDownloads();                    // limits, location, queue; called once the download is allowed
  void DownloadBigAnswer(const std::string& action);
  void FinishDownload(uint32_t id);               // after the scan: open folder / open file / start queued ones
  void ResumeQueued();
  void FastDlProgress(uint32_t id, long long bytes, long long total, const std::string& why);
  void FastDlComplete(uint32_t id, const std::string& target, long long total);
  void FastDlFallbackToBrowser(uint32_t id, const std::string& url, const std::string& reason);
  bool FastDlPause(uint32_t id);
  bool FastDlResume(uint32_t id);
  bool FastDlCancel(uint32_t id);
  bool IsFastDlActive(uint32_t id);
  void RemovePartialDownloadFiles(const std::string& path, const std::string& why);
  void UpdateWindowTitle();
  std::vector<std::string> SettingList(const std::string& key);
  bool TrustedDownloadHost(const std::string& host);
  // layout and tab behaviour (shell_ui.cc)
  void SetAudible(CefRefPtr<CefBrowser> b, bool on);
  bool IsActiveBrowser(CefRefPtr<CefBrowser> b);
  void AutoGroup(Tab* t);
  void ApplyLayout();                      // side bar, status bar, focus mode, full screen, split view
  int SideWidth() const;
  int SideExpandedWidth() const;
  void AddContentView(CefRefPtr<CefBrowserView> v);
  void OnHtmlFullscreen(CefRefPtr<CefBrowser> b, bool on);
  void OnLinkHover(const std::string& text);
  void SetSplit(int id);
  void ToggleFocusMode();
  void RequestCloseTab(int id, bool force = false);
  double ZoomFor(const std::string& host, bool priv);
  double DefaultZoomLevel();
  void PollZoom();
  int last_zoom_tab_id_ = -1;
  bool HandleUiCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  // forms (shell_omni.cc)
  void FormSeen(Tab* t, const std::string& json);
  std::string FormsFor(const std::string& host);
  void LangSeen(Tab* t, const std::string& arg);
  // shell_omni.cc
  std::string ResolveKeyword(const std::string& text);
  std::vector<std::string> SplitMultiSearch(const std::string& text);
  std::string CustomNewTabHtml();
  bool WeatherLookup(const std::string& city, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  bool OmniSuggest(const std::string& q, bool priv, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  std::string OmniKeywordsJson();
  bool NewsFeed(bool priv, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
  bool NewTabCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, Tab* from, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb);
 private:
  std::string vault_key_;                    // data key of the saved passwords (base64), only while the vault is open; wiped on lock/exit
  CefRefPtr<CefListValue> vault_;            // decrypted entries [{host,user,pass,ts}]; null while locked or unreadable
  bool vault_problem_ = false;               // key file or sealed data cannot be read (made for another Windows user, damaged, missing)
  bool vault_lock_damaged_ = false;          // the stored lock record is damaged: the vault stays locked until the forgot-password code flow
  struct SecEvent { long long ms; std::string kind, host, detail; };
  std::vector<SecEvent> seclog_;
  long long user_nav_until_ = 0;            // typed / clicked navigations are never "redirects" before this time (ms)
  bool hsts_dirty_ = false;
  std::vector<BigDl> big_pending_;          // large downloads waiting for the user's answer
  int dl_title_pct_ = -1;
  int wd_bad_ = 0;                       // memory checks in a row that were over the limit
  long long wd_last_ms_ = 0;
  std::set<std::string> translate_offered_;   // hosts already offered a translation this session
  std::string pending_translate_;             // address the "Translate" button of the bar will open
  long long autosignin_at_ = 0; std::string autosignin_host_;
  std::string weather_json_, weather_city_, news_json_, news_key_;
  long long news_at_ = 0;
  long long weather_at_ = 0;
  std::shared_ptr<struct CheckupRun> checkup_;   // password checkup in progress or finished (shell_features.cc)
  struct PendingPw { std::string host, user, pass; bool update = false; } pending_pw_;
  bool pw_pending_ = false;
  struct PendingPerm { std::string origin, label; bool media = false, priv = false; std::function<void(bool)> decide; } pending_perm_;
  bool perm_pending_ = false;
  static std::map<std::string, CefRefPtr<CefRequestContext>>& GlobalContexts();
  std::map<std::string, CefRefPtr<CefRequestContext>>& contexts_ = GlobalContexts();   // one context per profile for the whole process, shared by every window
  std::vector<std::string> closed_urls_;
  std::vector<std::pair<std::string, std::string>> closed_info_;   // (title, url) of the same closed tabs, for the Recently closed list
  std::map<std::string, bool> bank_cache_;
  std::set<std::string> bank_noted_;
  bool game_mode_on_ = false;
  bool update_busy_ = false, quit_install_done_ = false;
  std::string last_scan_;                     // JSON of the last manual file scan
  std::vector<std::string> ext_key_ids_;                              // extension id of each registered extension shortcut
  long long blocked_total_ = 0;
  long long blocked_by_kind_[5] = {0, 0, 0, 0, 0};   // ads, trackers, crypto miners, social trackers, other (sorted by the address of the blocked request)
  int chrome_h_ = 90;
  unsigned session_seed_ = 0;
  bool sibling_ = false;
  bool app_mode_ = false, app_pip_ = false;
  std::string app_name_;
  int print_source_ = 0;                // tab id the print page is working on
  bool print_area_pending_ = false;
  std::string print_area_;              // "x,y,w,h" of a selected area (CSS px) or empty
  std::string window_name_;
  int tools_src_ = 0;   // the web tab sps://tools was opened from (price tracker "add" reads its price)
  int images_src_ = 0, lens_tab_ = 0, lens_tries_ = 0;
  std::string lens_pending_b64_;
  bool crashed_last_run_ = false, wake_on_ = false, ping_pending_ = false;
  int ping_tab_ = 0, lag_strikes_ = 0;
  long long ping_sent_ms_ = 0, perf_minute_ = 0, last_sync_ms_ = 0;
  std::set<int> frozen_;
  std::string last_session_, work_notice_host_;
  std::string sync_pass_;               // kept in memory only (auto-sync); wiped on exit
  struct ExtScript { std::vector<std::string> matches, exclude; std::string js, css, run_at; bool all_frames = false; std::string id, name, version; };
  std::vector<ExtScript> ext_scripts_;
  sandbox::FileMonitor sbx_monitor_;
  std::vector<std::string> sbx_pending_;
  bool shield_js_loaded_ = false;
  std::string shield_js_;
  bool lists_loading_ = false;
  struct PendingDialog { CefRefPtr<CefJSDialogCallback> cb; std::string def; bool prompt = false; } pending_dialog_;
  bool dialog_pending_ = false;
  CefRefPtr<CefView> chrome_view_ref_;
  friend class UiViewDelAccess;
  IMPLEMENT_REFCOUNTING(Shell);
};

// Turns one command-line argument the OS passes ("SPS Browser.exe" "C:\\x\\a.pdf" / a link) into an address a tab can load, or "" when it must not be opened
// (unknown file types, programs, scripts).  Links: http, https, ftp, sps.  Files: only document, image, audio and video types.
std::string NormalizeOsTarget(const std::string& arg);
}  // namespace sps
