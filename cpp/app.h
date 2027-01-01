#pragma once
#include <map>
#include <string>

#include "include/cef_app.h"
#include "include/wrapper/cef_message_router.h"
#include "shell.h"

namespace sps {
class App : public CefApp, public CefBrowserProcessHandler, public CefRenderProcessHandler {
 public:
  App(const std::string& version, const std::string& data_dir, int cdp_port) : version_(version), data_dir_(data_dir), cdp_port_(cdp_port) {}
  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
  CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return this; }
  void OnBeforeCommandLineProcessing(const CefString& process_type, CefRefPtr<CefCommandLine> cl) override;
  void OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) override;
  void OnContextInitialized() override;
  CefRefPtr<CefClient> GetDefaultClient() override;   // windows the engine opens on its own (extension pages, store dialogs): they become tabs or are closed
  bool OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> command_line, const CefString& current_directory) override;
  // renderer side of the bridge: only pages loaded from our own ui/ folder (file://) get window.cefQuery
  void OnWebKitInitialized() override;
  void OnContextCreated(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefV8Context> c) override;
  void OnContextReleased(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefV8Context> c) override;
  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefProcessId s, CefRefPtr<CefProcessMessage> m) override;
  void OnBrowserCreated(CefRefPtr<CefBrowser> b, CefRefPtr<CefDictionaryValue> extra_info) override;
  void OnBrowserDestroyed(CefRefPtr<CefBrowser> b) override;
 private:
  std::string version_, data_dir_;
  int cdp_port_;
  CefRefPtr<Shell> shell_;
  CefRefPtr<CefMessageRouterRendererSide> renderer_router_;
  std::map<int, std::string> guard_cfg_;   // renderer side: browser id -> JSON settings for guard.js
  std::string guard_src_;                  // guard.js text (read once)
  bool guard_loaded_ = false;
  std::string yt_shield_src_;              // yt_shield.js text (read once, injected at document-start before YouTube base.js)
  bool yt_shield_loaded_ = false;
  IMPLEMENT_REFCOUNTING(App);
};

// Sandbox status JSON produced by the entry point (shown in Settings > Sandbox).
void SetSandboxStatus(const std::string& json);
const std::string& SandboxStatus();
// Settings shared by all platform entry points.
void FillSettings(CefSettings& s, const std::string& data_dir, int cdp_port);
// 15 s after start-up the "starting" marker is removed (see sandbox.h StartupBegin): a crash before that moment switches the next start to safe mode.
void ScheduleStartupDone(const std::string& data_dir);
// Reads "agent_enabled" from store.json before CEF starts (decides whether the DevTools port is opened). Returns 0 when off.
int CdpPortFromStore(const std::string& data_dir);
}  // namespace sps
