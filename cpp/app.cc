#include <cctype>
#include <cstdlib>
#include <filesystem>
#include "app.h"
#include "include/cef_task.h"
#include "sandbox.h"

#include <fstream>
#include <sstream>
#include <vector>

#include "agent.h"
#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "pages.h"
#include "platform.h"
#include "yt_json_filter.h"

namespace sps {

namespace {
// store.json is read before CEF is up, so this is a tiny key lookup, not a JSON parser.  Returns `dflt` when the key was never set.
bool StoreBool(const std::string& text, const char* key, bool dflt) {
  const size_t p = text.find(std::string("\"") + key + "\"");
  if (p == std::string::npos) return dflt;
  const size_t c = text.find(':', p);
  if (c == std::string::npos) return dflt;
  size_t i = c + 1;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\t')) ++i;
  if (text.compare(i, 4, "true") == 0) return true;
  if (text.compare(i, 5, "false") == 0) return false;
  return dflt;
}
// "key": "value" (string settings); dflt when missing or not a string.
std::string StoreStr(const std::string& text, const std::string& key, const std::string& dflt) {
  const size_t p = text.find(std::string("\"") + key + "\"");
  if (p == std::string::npos) return dflt;
  const size_t c = text.find(':', p);
  if (c == std::string::npos) return dflt;
  size_t i = c + 1;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\t')) ++i;
  if (i >= text.size() || text[i] != '"') return dflt;
  std::string out;
  for (++i; i < text.size() && text[i] != '"'; ++i) { if (text[i] == '\\' && i + 1 < text.size()) ++i; out += text[i]; }
  return out;
}
}  // namespace

void App::OnBeforeCommandLineProcessing(const CefString& process_type, CefRefPtr<CefCommandLine> cl) {
  if (!process_type.empty()) return;
  cl->AppendSwitch("disable-background-networking");
  cl->AppendSwitch("no-pings");
  // Zero-telemetry hardening (safe in both Alloy and Chrome runtime): disable Google background services, sync, and uploads.
  cl->AppendSwitch("disable-component-update");
  cl->AppendSwitch("disable-domain-reliability");
  cl->AppendSwitch("disable-sync");
  cl->AppendSwitch("disable-breakpad");
  cl->AppendSwitch("disable-client-side-phishing-detection");
  cl->AppendSwitch("disable-default-apps");
  cl->AppendSwitch("metrics-recording-only");
  cl->AppendSwitch("disable-field-trial-config");
  cl->AppendSwitch("disable-speech-api");
  cl->AppendSwitchWithValue("safebrowsing-disable-auto-update", "1");
  std::ifstream f(data_dir_ + "/store.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string st = ss.str();
  std::string enable = "EncryptedClientHello,HttpsUpgrades", disable = "AutofillServerCommunication,OptimizationHints,MediaRouter,InterestFeedContentSuggestions,Translate,LensOverlay,PrivacySandboxAdsAPIsOverride,OptimizationGuideModelDownloading";
  auto add = [](std::string& list, const char* feature) { list += (list.empty() ? "" : ","); list += feature; };
  if (StoreBool(st, "safe_graphics", false)) {   // software drawing: no GPU (driver problems, black windows)
    for (const char* sw : {"disable-gpu", "disable-gpu-compositing", "disable-gpu-rasterization", "disable-accelerated-video-decode", "disable-accelerated-2d-canvas", "disable-gpu-memory-buffer-video-frames"}) cl->AppendSwitch(sw);
  }
  {   // safe mode (the last start crashed): software drawing, so a graphics-driver problem can not stop the browser from opening
    const char* sm = std::getenv("SPS_SAFE_MODE");
    if (sandbox::StartupStage(data_dir_) >= 1 || (sm && std::string(sm) == "1")) {
      for (const char* sw : {"disable-gpu", "disable-gpu-compositing", "disable-gpu-rasterization", "disable-gpu-sandbox"}) cl->AppendSwitch(sw);
    }
  }
  if (!StoreBool(st, "hardware_accel", true)) { cl->AppendSwitch("disable-gpu"); cl->AppendSwitch("disable-gpu-compositing"); }
  if (StoreBool(st, "flags_gpu_rasterization", true)) cl->AppendSwitch("enable-gpu-rasterization");
  if (StoreBool(st, "flags_zero_copy", false)) cl->AppendSwitch("enable-zero-copy");
  if (!StoreBool(st, "flags_quic_protocol", true)) cl->AppendSwitch("disable-quic");
  if (!StoreBool(st, "flags_smooth_scrolling", true)) cl->AppendSwitch("disable-smooth-scrolling");
  if (StoreBool(st, "flags_force_dark_mode", false)) add(enable, "WebContentsForceDark");
  if (StoreBool(st, "isolate_origins", true)) cl->AppendSwitch("site-per-process");
  if (StoreBool(st, "block_local_network_access", true)) add(enable, "BlockInsecurePrivateNetworkRequests");
  if (!StoreBool(st, "flags_back_forward_cache", true)) add(disable, "BackForwardCache");
  if (!StoreBool(st, "flags_lazy_image_loading", true)) { add(disable, "LazyImageLoading"); add(disable, "LazyFrameLoading"); }
  if (!StoreBool(st, "flags_network_quality_estimator", true)) add(disable, "NetworkQualityEstimator");
  // security / media / accessibility settings that Chromium reads at start (they work after a restart)
  if (StoreBool(st, "block_autoplay_video", true) || StoreBool(st, "block_autoplay_audio", true)) cl->AppendSwitchWithValue("autoplay-policy", "document-user-activation-required");
  if (StoreBool(st, "total_cookie_protection", true)) { add(enable, "ThirdPartyStoragePartitioning"); add(enable, "PartitionedCookies"); }
  else add(disable, "ThirdPartyStoragePartitioning");
  if (StoreBool(st, "caret_browsing", false)) cl->AppendSwitch("enable-caret-browsing");
  if (StoreBool(st, "screen_reader_mode", false)) cl->AppendSwitch("force-renderer-accessibility");
  if (StoreBool(st, "flags_webrtc_h264", true)) add(enable, "WebRtcH264WithOpenH264FFmpeg"); else add(disable, "WebRtcH264WithOpenH264FFmpeg");
  const std::string widevine = StoreStr(st, "widevine_cdm_path", "");
  if (!widevine.empty() && widevine.find("..") == std::string::npos) cl->AppendSwitchWithValue("widevine-cdm-path", widevine);
  else if (StoreBool(st, "widevine_auto", true)) {   // protected video (Netflix ...): use the Widevine that Chrome / Edge / Brave already keep on this computer
    std::string wv_version;
    const std::string wv = platform::FindWidevineCdm(&wv_version);
    if (!wv.empty()) {
      cl->AppendSwitchWithValue("widevine-cdm-path", wv);
      if (!wv_version.empty()) cl->AppendSwitchWithValue("widevine-cdm-version", wv_version);
      cl->AppendSwitch("enable-widevine-cdm");
      add(enable, "EncryptedMedia");
    }
  }
  if (StoreBool(st, "threat_jitless", false)) cl->AppendSwitchWithValue("js-flags", "--jitless");   // set by the threat watch while an attack on the script engine is active
  add(enable, "HardwareMediaKeyHandling");   // keyboard play/pause/next keys control the video or music of the page
  add(enable, "PdfInk2");   // drawing and highlighting in the PDF viewer
  cl->AppendSwitchWithValue("enable-features", enable);
  if (!disable.empty()) cl->AppendSwitchWithValue("disable-features", disable);
}

namespace {
// A browser the engine created without asking us (an extension opening its welcome page, the Web Store's own dialog).
// Left alone it becomes a stray engine window with its own tab strip, and closing it can take the whole application down.
// Web addresses are opened as a normal tab of the browser window; engine-internal addresses are simply closed.
class StrayClient : public CefClient, public CefLifeSpanHandler, public CefDisplayHandler {
 public:
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString& target_url, const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool,
                     const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) override {
    Adopt(target_url.ToString());
    return true;   // never another engine window
  }
  void OnAddressChange(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, const CefString& url) override {
    if (!f || !f->IsMain()) return;
    const std::string u = url.ToString();
    if (u.empty() || u == "about:blank") return;
    CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<CefBrowser> br, std::string uu) {
      if (Shell::ShellsOpen().empty()) return;   // no browser window to hand the page to: leave it alone
      Adopt(uu);
      if (br) br->GetHost()->CloseBrowser(true);
    }, b, u), 150);
  }
  static void Adopt(const std::string& url) {
    std::string l = url;
    for (auto& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (l.rfind("http://", 0) != 0 && l.rfind("https://", 0) != 0) return;   // chrome://, chrome-extension:// ...: not shown
    auto all = Shell::ShellsOpen();
    if (!all.empty()) all.front()->OpenTab(url);
  }
 private:
  IMPLEMENT_REFCOUNTING(StrayClient);
};
}  // namespace

CefRefPtr<CefClient> App::GetDefaultClient() {
  static CefRefPtr<CefClient> c = new StrayClient();
  return c;
}

void App::OnContextInitialized() {
  CEF_REQUIRE_UI_THREAD();
  CefRefPtr<CefCommandLine> cl = CefCommandLine::GetGlobalCommandLine();
  // "SPS Browser.exe <link or file>" (the OS passes it for "Open with" and when SPS Browser is the default browser); --url= still works
  std::vector<std::string> targets;
  const std::string sw = cl->GetSwitchValue("url").ToString();
  if (!sw.empty()) targets.push_back(sw);
  std::vector<CefString> args;
  cl->GetArguments(args);
  for (const CefString& a : args) { const std::string t = NormalizeOsTarget(a.ToString()); if (!t.empty() && targets.size() < 20) targets.push_back(t); }
  const std::string app_url = NormalizeOsTarget(cl->GetSwitchValue("app-url").ToString());
  shell_ = new Shell(!app_url.empty() ? app_url : (targets.empty() ? std::string() : targets[0]), version_, platform::ExeDir(), data_dir_, cdp_port_);
  if (!app_url.empty()) { shell_->SetAppMode(cl->GetSwitchValue("app-name").ToString(), false); targets.clear(); }
  if (app_url.empty() && !targets.empty()) {
    // Opened as default browser for a file or link: always use the last opened profile.
    const std::string last = shell_->LastProfileName();
    shell_ = new Shell(targets[0], version_, platform::ExeDir(), data_dir_, cdp_port_, shell_->StoreForProfile(last));
    shell_->SetProfile(last);
  }
  if (app_url.empty() && targets.empty() && shell_->PreparePicker()) {   // several profiles: a small picker window first, like Chrome
    CefRefPtr<Shell> main = shell_;
    shell_->StartPickerThen([main](const std::string& p) { main->SetProfile(p); main->Create(); });
    return;
  }
  shell_->Create();
  for (size_t i = 1; i < targets.size(); ++i)
    CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s, std::string t) { s->OpenFromOsInLastProfile(t); }, shell_, targets[i]), 600);
}

// A second start ("Open with", a link clicked in another program) while SPS Browser runs: CEF hands the command line to the first process.
bool App::OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> cl, const CefString&) {
  if (!shell_) return false;
  std::vector<CefString> args;
  cl->GetArguments(args);
  bool any = false;
  const std::string app_url = NormalizeOsTarget(cl->GetSwitchValue("app-url").ToString());
  if (!app_url.empty()) { shell_->NewAppWindow(app_url, cl->GetSwitchValue("app-name").ToString(), false); return true; }
  const std::string sw = cl->GetSwitchValue("url").ToString();
  if (!sw.empty()) { shell_->OpenFromOsInLastProfile(sw); any = true; }
  for (const CefString& a : args) { shell_->OpenFromOsInLastProfile(a.ToString()); any = true; }
  if (!any) {
    // plain second start: with several profiles show the profile picker window (like Chrome); otherwise bring the window forward
    if (shell_->HasMultipleProfiles() || shell_->ProfilesLeftToOpen()) shell_->OpenProfilePicker();
    else shell_->OpenFromOs("");
  }
  return true;
}

void App::OnWebKitInitialized() {
  CefMessageRouterConfig cfg;
  renderer_router_ = CefMessageRouterRendererSide::Create(cfg);
}
static bool IsOwnUi(CefRefPtr<CefFrame> f) {
  if (!f) return false;
  std::string u = f->GetURL();
  const size_t q = u.find_first_of("?#");
  if (q != std::string::npos) u.resize(q);
  const std::string prefix = platform::FileUrl(platform::ExeDir() + "/ui/");
  if (prefix.empty()) return false;
  // Decode both sides so spaces (%20), parentheses, or Unicode in the install path match Chromium's file:/// URL.
  std::string du = PctDecode(u);
  std::string dp = PctDecode(prefix);
  if (du.size() <= dp.size()) return false;
#if defined(_WIN32)
  // On Windows, Chromium may normalize drive letter case (file:///c:/ vs file:///C:/).
  for (size_t i = 0; i < dp.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(du[i])) != std::tolower(static_cast<unsigned char>(dp[i]))) return false;
  }
#else
  if (du.compare(0, dp.size(), dp) != 0) return false;
#endif
  // Block traversal ("..", backslashes, NUL bytes, or encoded slashes) inside ui/.
  if (du.find('\0') != std::string::npos) return false;
  const std::string rel = du.substr(dp.size());
  if (rel.find("..") != std::string::npos || rel.find('\\') != std::string::npos) return false;
  return true;
}
namespace {
// Called by the page hook below; forwards (url, user, pass) to the browser process.
class PwHandler : public CefV8Handler {
 public:
  bool Execute(const CefString& name, CefRefPtr<CefV8Value>, const CefV8ValueList& args, CefRefPtr<CefV8Value>&, CefString&) override {
    if (name != "__spsPw" || args.size() != 2 || !args[0]->IsString() || !args[1]->IsString()) return true;
    CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
    CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("sps_pw");
    CefRefPtr<CefListValue> l = m->GetArgumentList();
    l->SetString(0, ctx->GetFrame()->GetURL());
    l->SetString(1, args[0]->GetStringValue());
    l->SetString(2, args[1]->GetStringValue());
    ctx->GetFrame()->SendProcessMessage(PID_BROWSER, m);
    return true;
  }
  IMPLEMENT_REFCOUNTING(PwHandler);
};
// window.__spsCmd(name): used by the guard script for mouse gestures. The browser process only accepts a fixed list of names.
class CmdHandler : public CefV8Handler {
 public:
  bool Execute(const CefString& name, CefRefPtr<CefV8Value>, const CefV8ValueList& args, CefRefPtr<CefV8Value>&, CefString&) override {
    if ((name != "__spsCmd" && name != "__spsStoreCmd") || args.size() != 1 || !args[0]->IsString()) return true;
    CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
    if (!ctx->GetFrame()->IsMain()) return true;
    CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("sps_cmd");
    m->GetArgumentList()->SetString(0, args[0]->GetStringValue());
    ctx->GetFrame()->SendProcessMessage(PID_BROWSER, m);
    return true;
  }
  IMPLEMENT_REFCOUNTING(CmdHandler);
};
const char* kPwHook = R"JS((function(){if(window.__spsHooked)return;window.__spsHooked=1;
function grab(root){try{var pw=(root||document).querySelector('input[type=password]');if(!pw||!pw.value)return;
var ins=[].slice.call(document.querySelectorAll('input')),i=ins.indexOf(pw),u='';
for(var j=i-1;j>=0;j--){var t=(ins[j].type||'text').toLowerCase();if(['text','email','tel'].indexOf(t)>=0){u=ins[j].value;break}}
window.__spsPw(u,pw.value)}catch(e){}}
document.addEventListener('submit',function(e){grab(e.target)},true);
document.addEventListener('click',function(e){var b=e.target&&e.target.closest&&e.target.closest('button,input[type=submit]');if(b)grab(b.form||document)},true);
document.addEventListener('keydown',function(e){if(e.key==='Enter'&&e.target&&e.target.type==='password')grab(e.target.form||document)},true)})();)JS";
const char* kStoreHook = R"JS((function(){if(window.__spsStoreHook)return;window.__spsStoreHook=1;var inst=null,tm=0,lastTrig=0;
var WORDS=/^\s*(add to|remove from)\s+(chrome|sps browser)\s*$/i;
function txt(n){var s=(n.innerText||n.textContent||'').replace(/\s+/g,' ').trim();if(WORDS.test(s))return s;var al=(n.getAttribute&&n.getAttribute('aria-label'))||'';return al.replace(/\s+/g,' ').trim()}
function btnOf(e){var p=e.composedPath?e.composedPath():[];for(var i=0;i<p.length;i++){var n=p[i];if(n&&n.nodeType===1){var t=n.tagName||'';if(t==='BUTTON'||t==='A'||(n.getAttribute&&n.getAttribute('role')==='button')){if(WORDS.test(txt(n)))return n}}}return null}
function fireStore(){var now=Date.now();if(now-lastTrig<500)return;lastTrig=now;if(window.__spsStoreCmd)window.__spsStoreCmd('store:toggle')}
['click','keydown'].forEach(function(t){window.addEventListener(t,function(e){
  if(t==='keydown'&&e.key!=='Enter'&&e.key!==' ')return;var b=btnOf(e);if(!b)return;
  e.preventDefault();e.stopImmediatePropagation();e.stopPropagation();
  fireStore()},true)});
function all(root,out,d){if(d>12)return;var els=root.querySelectorAll('*');for(var i=0;i<els.length;i++){out.push(els[i]);if(els[i].shadowRoot)all(els[i].shadowRoot,out,d+1)}}
function paint(){if(!document.body)return;var els=[];all(document,els,0);
  var want=inst===null?null:(inst?'Remove from Chrome':'Add to Chrome');
  els.forEach(function(el){var tg=el.tagName;
    if(want&&(tg==='BUTTON'||tg==='A'||(el.getAttribute&&el.getAttribute('role')==='button'))){var t=txt(el);if(WORDS.test(t)&&t!==want){var leaf=el;while(leaf.children.length===1)leaf=leaf.children[0];if(leaf.children.length===0)leaf.textContent=want;else{var ws=[],tw=document.createTreeWalker(el,NodeFilter.SHOW_TEXT);while(tw.nextNode())ws.push(tw.currentNode);ws.forEach(function(n){if(WORDS.test(n.nodeValue||''))n.nodeValue=want})}el.removeAttribute('disabled');el.removeAttribute('aria-disabled')}}
    if(el.children.length===0){var x=(el.textContent||'').trim();if(x.length<160&&/switch to chrome to install/i.test(x)){var c=el,k=0;while(c.parentElement&&k++<4&&(c.parentElement.textContent||'').length<260)c=c.parentElement;c.style.display='none'}}})}
function later(){clearTimeout(tm);tm=setTimeout(paint,60)}
window.__spsStore=function(v){inst=!!v;paint()};setInterval(paint,900);
function start(){try{new MutationObserver(later).observe(document.documentElement,{childList:true,subtree:true,characterData:true})}catch(e){}if(window.__spsStoreCmd)window.__spsStoreCmd('store:ready');var last=location.href;setInterval(function(){if(location.href!==last){last=location.href;inst=null;if(window.__spsStoreCmd)window.__spsStoreCmd('store:ready')}},700)}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',start);else start()})();)JS";
}  // namespace

void App::OnContextCreated(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefV8Context> c) {
  if (renderer_router_ && IsOwnUi(f)) { renderer_router_->OnContextCreated(b, f, c); return; }
  const std::string u = f->GetURL();
  if (f->IsMain() && (u.rfind("https://", 0) == 0 || u.rfind("http://", 0) == 0)) {
    CefRefPtr<CefV8Value> fn = CefV8Value::CreateFunction("__spsPw", new PwHandler());
    c->GetGlobal()->SetValue("__spsPw", fn, static_cast<CefV8Value::PropertyAttribute>(V8_PROPERTY_ATTRIBUTE_READONLY | V8_PROPERTY_ATTRIBUTE_DONTENUM | V8_PROPERTY_ATTRIBUTE_DONTDELETE));
    f->ExecuteJavaScript(kPwHook, "", 0);
    { std::string lu = u; for (char& ch : lu) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (lu.rfind("https://chromewebstore.google.com/", 0) == 0 || lu.rfind("https://chrome.google.com/webstore", 0) == 0) { c->GetGlobal()->SetValue("__spsStoreCmd", CefV8Value::CreateFunction("__spsStoreCmd", new CmdHandler()), static_cast<CefV8Value::PropertyAttribute>(V8_PROPERTY_ATTRIBUTE_READONLY | V8_PROPERTY_ATTRIBUTE_DONTENUM | V8_PROPERTY_ATTRIBUTE_DONTDELETE)); f->ExecuteJavaScript(kStoreHook, "", 0); } }   // the Web Store button installs into this browser itself
  }
  // Page guard: fingerprint shims, web-API blocks, page looks, gestures. Runs in every web frame before any page script.
  if (u.rfind("https://", 0) == 0 || u.rfind("http://", 0) == 0 || u.rfind("about:", 0) == 0) {
    if (!guard_loaded_) {
      std::ifstream gf(platform::ExeDir() + "/ui/assets/guard.js", std::ios::binary);
      std::stringstream gs;
      gs << gf.rdbuf();
      guard_src_ = gs.str();
      guard_loaded_ = true;
    }
    auto it = guard_cfg_.find(b->GetIdentifier());
    if (!guard_src_.empty() && it != guard_cfg_.end()) {
      if (f->IsMain()) c->GetGlobal()->SetValue("__spsCmd", CefV8Value::CreateFunction("__spsCmd", new CmdHandler()),
                                                static_cast<CefV8Value::PropertyAttribute>(V8_PROPERTY_ATTRIBUTE_READONLY | V8_PROPERTY_ATTRIBUTE_DONTENUM | V8_PROPERTY_ATTRIBUTE_DONTDELETE));
      std::string src = guard_src_;
      const std::string ph = "__SPS_CFG__";
      const size_t at = src.rfind(ph);
      if (at != std::string::npos) src.replace(at, ph.size(), it->second);
      f->ExecuteJavaScript(src, "sps://guard.js", 0);
    }
    // Early YouTube anti-adblock shield: runs BEFORE YouTube's inline ytInitialPlayerResponse and base.js execute
    // (also covers youtube.com/embed and youtube-nocookie.com iframes).
    if ((u.rfind("https://", 0) == 0 || u.rfind("http://", 0) == 0) && sps::yt::IsYoutubeHost(sps::yt::HostOfUrl(u))) {
      bool yt_on = true;
      if (it != guard_cfg_.end()) {
        const std::string& cfg = it->second;
        if (cfg.find("\"youtube_shield\":false") != std::string::npos || cfg.find("\"adblock\":false") != std::string::npos) yt_on = false;
      }
      if (yt_on) {
        if (!yt_shield_loaded_) {
          std::ifstream yf(platform::ExeDir() + "/ui/assets/yt_shield.js", std::ios::binary);
          std::stringstream ys;
          ys << yf.rdbuf();
          yt_shield_src_ = ys.str();
          yt_shield_loaded_ = true;
        }
        if (!yt_shield_src_.empty()) f->ExecuteJavaScript(yt_shield_src_, "sps://yt_shield.js", 0);
      }
    }
  }
}
void App::OnBrowserCreated(CefRefPtr<CefBrowser> b, CefRefPtr<CefDictionaryValue> extra) {
  if (extra && extra->HasKey("guard_cfg")) guard_cfg_[b->GetIdentifier()] = extra->GetString("guard_cfg").ToString();
}
void App::OnBrowserDestroyed(CefRefPtr<CefBrowser> b) { guard_cfg_.erase(b->GetIdentifier()); }
void App::OnContextReleased(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefRefPtr<CefV8Context> c) {
  if (renderer_router_ && IsOwnUi(f)) renderer_router_->OnContextReleased(b, f, c);
}
bool App::OnProcessMessageReceived(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> f, CefProcessId s, CefRefPtr<CefProcessMessage> m) {
  if (m->GetName() == "sps_cfg") { guard_cfg_[b->GetIdentifier()] = m->GetArgumentList()->GetString(0).ToString(); return true; }
  return renderer_router_ && renderer_router_->OnProcessMessageReceived(b, f, s, m);
}

static std::string g_sandbox_status = "{}";
void SetSandboxStatus(const std::string& j) { g_sandbox_status = j; }
const std::string& SandboxStatus() { return g_sandbox_status; }

namespace {
class StartupDoneTask : public CefTask {
 public:
  explicit StartupDoneTask(std::string d) : d_(std::move(d)) {}
  void Execute() override { sandbox::StartupDone(d_); }
 private:
  std::string d_;
  IMPLEMENT_REFCOUNTING(StartupDoneTask);
};
}  // namespace
void ScheduleStartupDone(const std::string& data_dir) { CefPostDelayedTask(TID_UI, new StartupDoneTask(data_dir), 15000); }

void FillSettings(CefSettings& s, const std::string& data_dir, int cdp_port) {
  s.persist_session_cookies = true;
  CefString(&s.root_cache_path) = data_dir;
  CefString(&s.cache_path) = data_dir + "/Default";
  // user_agent_product is NOT set: it would replace the "Chrome/<version>" token of the user agent, and Google (sign-in) and many sites then treat the browser as an unknown embedded app
  CefString(&s.resources_dir_path) = "";
  CefString(&s.log_file) = data_dir + "/debug.log";   // %LOCALAPPDATA%\\SPS Browser\\debug.log: first place to look when something does not start
  s.log_severity = LOGSEVERITY_WARNING;
  s.remote_debugging_port = cdp_port;  // 0 = off; DevTools protocol is only opened when the Python helper is enabled
}

int CdpPortFromStore(const std::string& data_dir) {
  std::ifstream f(data_dir + "/store.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string t = ss.str();
  const size_t p = t.find("\"agent_enabled\"");
  if (p == std::string::npos) return 0;
  const size_t e = t.find_first_of(",}", p);
  if (t.substr(p, e - p).find("true") == std::string::npos) return 0;
  return RandomPort();
}
}  // namespace sps

void App::OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) {
  // Register sps:// as a standard, local, secure scheme so internal UI pages resolve cleanly.
  registrar->AddCustomScheme(
      "sps",
      CEF_SCHEME_OPTION_STANDARD |
      CEF_SCHEME_OPTION_LOCAL |
      CEF_SCHEME_OPTION_SECURE |
      CEF_SCHEME_OPTION_CORS_ENABLED |
      CEF_SCHEME_OPTION_FETCH_ENABLED);
}
