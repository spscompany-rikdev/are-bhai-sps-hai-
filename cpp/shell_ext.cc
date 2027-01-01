// Extension manager of the shell: install from the Chrome Web Store (link or id), from .zip / .crx / .json packages (file, link or upload from the
// manager page) and from an unpacked folder; extensions written inside the browser (JavaScript or CSS, like the old SPS extensions); run-on-click;
// export; toggle and remove.  What runs: content scripts, styles and declarativeNetRequest block rules (see ext_core.cc).  Background workers,
// popups and options pages of store extensions are NOT run; the manager shows that as a note on the extension.
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#include "ext_core.h"
#include "include/cef_parser.h"
#include "include/cef_zip_reader.h"
#include "minijson.h"
#include "safety.h"
#include "shell.h"
#include "update_check.h"

namespace sps {
namespace fs = std::filesystem;
namespace {
std::string Str(CefRefPtr<CefDictionaryValue> d, const char* k) { return d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
bool Bool(CefRefPtr<CefDictionaryValue> d, const char* k, bool dflt) { return d->HasKey(k) && d->GetType(k) == VTYPE_BOOL ? d->GetBool(k) : dflt; }
std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string Msg(const std::string& m, bool ok = true, const std::string& extra = "") {
  return "{\"ok\":" + std::string(ok ? "true" : "false") + ",\"message\":" + JsonEscape(m) + extra + "}";
}
std::string ReadAll(const std::string& p, size_t max) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  return s.size() > max ? std::string() : s;
}
std::string JsonOf(CefRefPtr<CefValue> v) { return CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); }
std::string JsonOfDict(CefRefPtr<CefDictionaryValue> d) { CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); return JsonOf(v); }
std::string RandomHex(int n) {
  static std::mt19937_64 rng{std::random_device{}() ^ static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())};
  static const char* hex = "0123456789abcdef";
  std::string o;
  for (int i = 0; i < n; ++i) o.push_back(hex[rng() & 15]);
  return o;
}
const char* kPopupShim1 = R"SHIM((function () {
  if (window.__spsShim) return; window.__spsShim = 1;
  var ID = @ID@, MAN = @MAN@, MSG = @MSG@, BASE = @BASE@, pending = {}, seq = 0, lastErr;
  function memStore() { var m = {}; return { getItem: function (k) { return Object.prototype.hasOwnProperty.call(m, k) ? m[k] : null; }, setItem: function (k, v) { m[k] = String(v); }, removeItem: function (k) { delete m[k]; }, clear: function () { m = {}; }, key: function (i) { return Object.keys(m)[i] || null; }, get length() { return Object.keys(m).length; } }; }
  try { void window.localStorage.length; } catch (e) { try { Object.defineProperty(window, 'localStorage', { value: memStore(), configurable: true }); } catch (x) { } }
  try { void window.sessionStorage.length; } catch (e) { try { Object.defineProperty(window, 'sessionStorage', { value: memStore(), configurable: true }); } catch (x) { } }
  try { var _ps = history.pushState, _rs = history.replaceState; history.pushState = function () { try { return _ps.apply(history, arguments); } catch (e) { } }; history.replaceState = function () { try { return _rs.apply(history, arguments); } catch (e) { } }; } catch (e) { }
  function call(op, args) { return new Promise(function (res) { var n = ++seq; pending[n] = res; try { parent.postMessage({ sps: 1, id: ID, n: n, op: op, args: args || {} }, '*'); } catch (e) { res(undefined); } }); }
  addEventListener('message', function (e) { var d = e.data; if (d && d.spsr && pending[d.n]) { var f = pending[d.n]; delete pending[d.n]; f(d.v); } });
  function cb(p, f) { if (typeof f === 'function') { p.then(function (v) { try { f(v); } catch (e) { console.error(e); } }); return undefined; } return p; }
  function ev() { var l = []; return { addListener: function (f) { l.push(f); }, removeListener: function (f) { l = l.filter(function (x) { return x !== f; }); }, hasListener: function (f) { return l.indexOf(f) >= 0; }, _l: l, _fire: function () { var a = arguments; l.forEach(function (f) { try { f.apply(null, a); } catch (e) { } }); } }; }
  var changed = ev();
  function area(name) {
    return {
      get: function (k, f) { if (typeof k === 'function') { f = k; k = null; } return cb(call('stGet', { area: name, keys: k === undefined ? null : k }).then(function (v) { return (v && typeof v === 'object') ? v : {}; }), f); },
      set: function (o, f) { return cb(call('stSet', { area: name, items: o }).then(function (ch) { if (ch) changed._fire(ch, name); }), f); },
      remove: function (k, f) { return cb(call('stRemove', { area: name, keys: k }), f); },
      clear: function (f) { return cb(call('stClear', { area: name }), f); },
      getBytesInUse: function (k, f) { return cb(Promise.resolve(0), f); },
      setAccessLevel: function () { return Promise.resolve(); }
    };
  }
  function sub(s, subs) { if (subs === undefined) return s; if (!Array.isArray(subs)) subs = [subs]; return s.replace(/\$(\d)/g, function (m, i) { return subs[i - 1] !== undefined ? subs[i - 1] : ''; }); }
  function msg(k, subs) {
    var m = MSG[k] || MSG[(k || '').toLowerCase()]; if (!m) return '';
    var t = m.message || ''; var ph = m.placeholders || {};
    t = t.replace(/\$([a-zA-Z0-9_@]+)\$/g, function (x, n) { var p = ph[n] || ph[n.toLowerCase()]; return p ? sub(p.content, subs) : x; });
    return sub(t, subs);
  }
  var tabInfo = function () { return call('tabs').then(function (l) { return l || []; }); };
  var _act = { text: '', bg: [0, 0, 0, 0], title: (MAN.action && MAN.action.default_title) || MAN.name || '', popup: (MAN.action && MAN.action.default_popup) || '', enabled: true };
  var _alarms = {}, _alarmTimers = {}, _ctxMenus = {}, _ctxSeq = 1, _dynRules = [], _sessRules = [], _regScripts = [];
  function _hasPerm(req) {
    var ps = Array.isArray(MAN.permissions) ? MAN.permissions : [];
    var hs = [].concat(Array.isArray(MAN.host_permissions) ? MAN.host_permissions : [], Array.isArray(MAN.optional_host_permissions) ? MAN.optional_host_permissions : []);
    if (req && Array.isArray(req.permissions)) { for (var i = 0; i < req.permissions.length; i++) if (ps.indexOf(req.permissions[i]) < 0) return false; }
    if (req && Array.isArray(req.origins)) { for (var j = 0; j < req.origins.length; j++) if (hs.indexOf(req.origins[j]) < 0 && hs.indexOf('<all_urls>') < 0 && hs.indexOf('*://*/*') < 0) return false; }
    return true;
  }
  function _applyRules(list, o) {
    o = o || {};
    var rem = Array.isArray(o.removeRuleIds) ? o.removeRuleIds : [];
    var out = list.filter(function (r) { return r && rem.indexOf(r.id) < 0; });
    if (Array.isArray(o.addRules)) o.addRules.forEach(function (r) { if (r && typeof r.id === 'number') out.push(r); });
    return out;
  }
  function _clearAlarm(name) { if (_alarmTimers[name]) { clearTimeout(_alarmTimers[name]); clearInterval(_alarmTimers[name]); delete _alarmTimers[name]; } var had = Object.prototype.hasOwnProperty.call(_alarms, name); delete _alarms[name]; return had; }
  var noop = function () { var f = arguments[arguments.length - 1]; var p = Promise.resolve(); return cb(p, f); };
  var chrome = {
    runtime: {
      id: ID, getManifest: function () { return MAN; }, getURL: function (p) { return BASE + String(p || '').replace(/^\//, ''); },
      get lastError() { return lastErr; },
      sendMessage: function () {
        var a = [].slice.call(arguments), f = typeof a[a.length - 1] === 'function' ? a.pop() : null;
        var m = a[a.length > 1 && typeof a[0] === 'string' ? 1 : 0];
        if (window.__spsBgBus) {
          return cb(new Promise(function (res) {
            var done = false, r = function (v) { if (!done) { done = true; res(v); } };
            try { window.__spsBgBus.dispatch(m, { id: ID, url: location.href }, r); } catch (e) { r(undefined); }
            setTimeout(function () { r(undefined); }, 4000);
          }), f);
        }
        if (window.__spsHasBg) {
          return cb(new Promise(function (res) {
            var done = false, r = function (v) { if (!done) { done = true; res(v); } };
            window.__spsBgPending = window.__spsBgPending || [];
            window.__spsBgPending.push({ m: m, snd: { id: ID, url: location.href }, r: r });
            setTimeout(function () { if (!done) { call('msg', { m: m }).then(r, function () { r(undefined); }); } }, 2000);
          }), f);
        }
        return cb(call('msg', { m: m }), f);
      },
      onMessage: ev(), onConnect: ev(), onInstalled: ev(), onStartup: ev(), onMessageExternal: ev(),
      connect: function (info) {
        var port = { postMessage: function (m) { if (window.__spsBgBus) window.__spsBgBus.portMsg(port, m); }, disconnect: function () { port.onDisconnect._fire(port); }, onMessage: ev(), onDisconnect: ev(), name: (info && info.name) || '' };
        if (window.__spsBgBus) setTimeout(function () { window.__spsBgBus.connect(port); }, 0);
        return port;
      },
)SHIM";
const char* kPopupShim2 = R"SHIM(      openOptionsPage: function (f) { return cb(call('options'), f); }, getPlatformInfo: function (f) { return cb(Promise.resolve({ os: 'win', arch: 'x86-64' }), f); },
      setUninstallURL: noop, reload: function () { location.reload(); }, getContexts: function (o, f) { if (typeof o === 'function') { f = o; } return cb(Promise.resolve([]), f); }, onUpdateAvailable: ev(), onSuspend: ev(), requestUpdateCheck: function (f) { return cb(Promise.resolve({ status: 'no_update' }), f); }
    },
    storage: { local: area('local'), sync: area('sync'), session: area('session'), managed: area('managed'), onChanged: changed },
    i18n: { getMessage: msg, getUILanguage: function () { return navigator.language; }, getAcceptLanguages: function (f) { return cb(Promise.resolve([navigator.language]), f); }, detectLanguage: noop },
    tabs: {
      query: function (q, f) { return cb(tabInfo(), f); }, get: function (id, f) { return cb(tabInfo().then(function (l) { return l[0]; }), f); }, getCurrent: function (f) { return cb(Promise.resolve(undefined), f); }, getSelected: function (w, f) { if (typeof w === 'function') f = w; return cb(tabInfo().then(function (l) { return l[0]; }), f); }, detectLanguage: function (t, f) { if (typeof t === 'function') f = t; return cb(Promise.resolve('en'), f); }, executeScript: function (t, o, f) { if (typeof t === 'object') { f = o; o = t; t = null; } if (typeof o === 'function') { f = o; o = {}; } o = o || {}; var p = call('execScript', { tabId: t, files: o.file ? [o.file] : undefined, code: o.code }).then(function (r) { if (r && r.ok === false) { lastErr = { message: r.error || 'Failed' }; return []; } lastErr = undefined; return (r && Array.isArray(r.results)) ? r.results : []; }); return cb(p, f); }, insertCSS: function (t, o, f) { if (typeof t === 'object') { f = o; o = t; t = null; } if (typeof o === 'function') { f = o; o = {}; } o = o || {}; var p = call('insertCSS', { tabId: t, files: o.file ? [o.file] : undefined, css: o.code }).then(function (r) { lastErr = (r && r.ok === false) ? { message: r.error || 'Failed' } : undefined; }); return cb(p, f); },
      create: function (o, f) { return cb(call('tabCreate', { url: o && o.url }), f); }, update: function (id, o, f) { if (typeof id === 'object') { o = id; } if (o && o.url) call('tabCreate', { url: o.url }); return cb(tabInfo().then(function (l) { return l[0]; }), f); },
      sendMessage: function () { var a = [].slice.call(arguments), f = typeof a[a.length - 1] === 'function' ? a.pop() : null; var p = call('tabMsg', { tabId: a[0], message: a[1] }).then(function (r) { return r && r.response; }); return cb(p, f); },
      onUpdated: ev(), onActivated: ev(), onRemoved: ev(), onCreated: ev(), reload: function (t, o, f) { if (typeof t === 'function') { f = t; t = null; } if (typeof o === 'function') { f = o; o = null; } return cb(call('tabReload', { tabId: t }), f); }, remove: noop
    },
    windows: { getCurrent: function (o, f) { if (typeof o === 'function') f = o; return cb(Promise.resolve({ id: 1, focused: true, type: 'normal' }), f); }, getLastFocused: function (o, f) { if (typeof o === 'function') f = o; return cb(Promise.resolve({ id: 1, focused: true, type: 'normal' }), f); }, get: function (id, o, f) { if (typeof o === 'function') f = o; return cb(Promise.resolve({ id: 1, focused: true, type: 'normal' }), f); }, getAll: function (o, f) { if (typeof o === 'function') f = o; return cb(Promise.resolve([{ id: 1 }]), f); }, create: function (o, f) { if (o && o.url) call('tabCreate', { url: o.url }); return cb(Promise.resolve({ id: 2 }), f); }, onFocusChanged: ev(), WINDOW_ID_NONE: -1 },
    action: { setBadgeText: function (d, f) { _act.text = (d && d.text != null) ? String(d.text) : ''; return cb(Promise.resolve(), f); }, setBadgeBackgroundColor: function (d, f) { if (d && d.color != null) _act.bg = d.color; return cb(Promise.resolve(), f); }, setIcon: noop, setTitle: function (d, f) { _act.title = (d && d.title != null) ? String(d.title) : ''; return cb(Promise.resolve(), f); }, setPopup: function (d, f) { _act.popup = (d && d.popup != null) ? String(d.popup) : ''; return cb(Promise.resolve(), f); }, getTitle: function (d, f) { if (typeof d === 'function') f = d; return cb(Promise.resolve(_act.title), f); }, getPopup: function (d, f) { if (typeof d === 'function') f = d; return cb(Promise.resolve(_act.popup), f); }, isEnabled: function (d, f) { if (typeof d === 'function') f = d; return cb(Promise.resolve(_act.enabled), f); }, getBadgeText: function (d, f) { if (typeof d === 'function') f = d; return cb(Promise.resolve(_act.text), f); }, getBadgeBackgroundColor: function (d, f) { if (typeof d === 'function') f = d; return cb(Promise.resolve(_act.bg), f); }, getUserSettings: function (f) { return cb(Promise.resolve({ isOnToolbar: true }), f); }, enable: function (t, f) { if (typeof t === 'function') f = t; _act.enabled = true; return cb(Promise.resolve(), f); }, disable: function (t, f) { if (typeof t === 'function') f = t; _act.enabled = false; return cb(Promise.resolve(), f); }, onClicked: ev() },
    browserAction: { setBadgeText: noop, setBadgeBackgroundColor: noop, setIcon: noop, setTitle: noop, setPopup: noop, getBadgeText: noop, enable: noop, disable: noop, onClicked: ev() },
    pageAction: { setTitle: noop, setIcon: noop, setPopup: noop, show: noop, hide: noop, onClicked: ev() },
    permissions: { contains: function (p, f) { return cb(Promise.resolve(_hasPerm(p)), f); }, request: function (p, f) { return cb(Promise.resolve(_hasPerm(p)), f); }, getAll: function (f) { return cb(Promise.resolve({ permissions: Array.isArray(MAN.permissions) ? MAN.permissions.slice() : [], origins: Array.isArray(MAN.host_permissions) ? MAN.host_permissions.slice() : [] }), f); }, onAdded: ev(), onRemoved: ev() },
)SHIM";
const char* kPopupShim3 = R"SHIM(    scripting: { executeScript: function (o, f) { o = o || {}; var code = o.func ? '(' + o.func.toString() + ').apply(null, ' + JSON.stringify(o.args || []) + ')' : undefined; var p = call('execScript', { tabId: o.target && o.target.tabId, files: o.files, code: code }).then(function (r) { if (!r || r.ok === false) { var msg = (r && r.error) || 'Script failed'; lastErr = { message: msg }; throw new Error(msg); } lastErr = undefined; return Array.isArray(r.results) ? r.results : []; }); if (typeof f === 'function') { p.then(function (v) { try { f(v); } catch (e) {} }, function () { try { f([]); } catch (e) {} }); return undefined; } return p; }, insertCSS: function (o, f) { o = o || {}; var p = call('insertCSS', { tabId: o.target && o.target.tabId, files: o.files, css: o.css }).then(function (r) { if (!r || r.ok === false) { var msg = (r && r.error) || 'Style failed'; lastErr = { message: msg }; throw new Error(msg); } lastErr = undefined; }); if (typeof f === 'function') { p.then(function () { try { f(); } catch (e) {} }, function () { try { f(); } catch (e) {} }); return undefined; } return p; }, removeCSS: function (o, f) { o = o || {}; var p = call('removeCSS', { tabId: o.target && o.target.tabId, files: o.files, css: o.css }).then(function (r) { lastErr = (r && r.ok === false) ? { message: r.error || 'Failed' } : undefined; }); return cb(p, f); }, registerContentScripts: function (list, f) { if (Array.isArray(list)) list.forEach(function (s) { if (s && s.id) { _regScripts = _regScripts.filter(function (x) { return x.id !== s.id; }); _regScripts.push(s); } }); return cb(Promise.resolve(), f); }, unregisterContentScripts: function (q, f) { if (typeof q === 'function') { f = q; q = null; } var ids = q && Array.isArray(q.ids) ? q.ids : null; _regScripts = ids ? _regScripts.filter(function (x) { return ids.indexOf(x.id) < 0; }) : []; return cb(Promise.resolve(), f); }, getRegisteredContentScripts: function (q, f) { if (typeof q === 'function') { f = q; q = null; } var ids = q && Array.isArray(q.ids) ? q.ids : null; return cb(Promise.resolve(ids ? _regScripts.filter(function (x) { return ids.indexOf(x.id) >= 0; }) : _regScripts.slice()), f); } },
    extension: { getURL: function (p) { return BASE + String(p || '').replace(/^\//, ''); }, getBackgroundPage: function (f) { return cb(Promise.resolve(null), f); }, isAllowedIncognitoAccess: function (f) { return cb(Promise.resolve(false), f); } },
    declarativeNetRequest: { getEnabledRulesets: function (f) { return cb(Promise.resolve([]), f); }, getAvailableStaticRuleCount: function (f) { return cb(Promise.resolve(30000), f); }, getMatchedRules: function (q, f) { if (typeof q === 'function') f = q; return cb(Promise.resolve({ rulesMatchedInfo: [] }), f); }, testMatchOutcome: function (q, f) { return cb(Promise.resolve({ matchedRules: [] }), f); }, updateEnabledRulesets: noop, updateDynamicRules: function (o, f) { _dynRules = _applyRules(_dynRules, o); return cb(Promise.resolve(), f); }, updateSessionRules: function (o, f) { _sessRules = _applyRules(_sessRules, o); return cb(Promise.resolve(), f); }, getDynamicRules: function (f) { return cb(Promise.resolve(_dynRules.slice()), f); }, getSessionRules: function (f) { return cb(Promise.resolve(_sessRules.slice()), f); }, isRegexSupported: function (r, f) { return cb(Promise.resolve({ isSupported: true }), f); }, MAX_NUMBER_OF_DYNAMIC_AND_SESSION_RULES: 30000, RuleActionType: { BLOCK: 'block', ALLOW: 'allow', REDIRECT: 'redirect', MODIFY_HEADERS: 'modifyHeaders', UPGRADE_SCHEME: 'upgradeScheme' }, ResourceType: { MAIN_FRAME: 'main_frame', SUB_FRAME: 'sub_frame', SCRIPT: 'script', IMAGE: 'image', XMLHTTPREQUEST: 'xmlhttprequest', OTHER: 'other' } },
    downloads: { search: function (q, f) { return cb(Promise.resolve([]), f); }, download: function (o, f) { return cb(Promise.resolve(1), f); }, onChanged: ev() },
    bookmarks: { getTree: function (f) { return cb(Promise.resolve([]), f); }, getRecent: function (n, f) { return cb(Promise.resolve([]), f); } },
    history: { search: function (q, f) { return cb(Promise.resolve([]), f); } },
    webNavigation: { onCommitted: ev(), onCompleted: ev(), onBeforeNavigate: ev(), getAllFrames: function (o, f) { return cb(Promise.resolve([]), f); } },
    webRequest: { onBeforeRequest: ev(), onCompleted: ev(), onErrorOccurred: ev(), onHeadersReceived: ev(), onBeforeSendHeaders: ev() },
    alarms: { create: function (n, info) { if (typeof n === 'object') { info = n; n = ''; } n = n || ''; info = info || {}; _clearAlarm(n); var delayMs = info.when ? Math.max(0, info.when - Date.now()) : Math.max(0, (info.delayInMinutes != null ? info.delayInMinutes : (info.periodInMinutes || 0)) * 60000); var al = { name: n, scheduledTime: Date.now() + delayMs, periodInMinutes: info.periodInMinutes }; _alarms[n] = al; var fire = function () { chrome.alarms.onAlarm._fire(al); if (info.periodInMinutes > 0) { al.scheduledTime = Date.now() + info.periodInMinutes * 60000; _alarmTimers[n] = setTimeout(fire, Math.max(1000, info.periodInMinutes * 60000)); } else { _clearAlarm(n); } }; _alarmTimers[n] = setTimeout(fire, Math.min(delayMs, 2147483000)); }, clear: function (n, f) { if (typeof n === 'function') { f = n; n = ''; } return cb(Promise.resolve(_clearAlarm(n || '')), f); }, clearAll: function (f) { Object.keys(_alarms).forEach(_clearAlarm); return cb(Promise.resolve(true), f); }, get: function (n, f) { if (typeof n === 'function') { f = n; n = ''; } return cb(Promise.resolve(_alarms[n || '']), f); }, getAll: function (f) { return cb(Promise.resolve(Object.keys(_alarms).map(function (k) { return _alarms[k]; })), f); }, onAlarm: ev() },
    commands: { getAll: function (f) { return cb(Promise.resolve([]), f); }, onCommand: ev() },
    contextMenus: { create: function (p, f) { p = p || {}; var mid = p.id != null ? String(p.id) : String(_ctxSeq++); _ctxMenus[mid] = Object.assign({ id: mid }, p); if (typeof f === 'function') setTimeout(f, 0); return mid; }, update: function (mid, p, f) { if (_ctxMenus[mid] && p) Object.assign(_ctxMenus[mid], p); return cb(Promise.resolve(), f); }, remove: function (mid, f) { delete _ctxMenus[mid]; return cb(Promise.resolve(), f); }, removeAll: function (f) { _ctxMenus = {}; return cb(Promise.resolve(), f); }, onClicked: ev() },
    notifications: { create: noop, clear: noop, onClicked: ev() },
    cookies: { get: function (d, f) { return cb(Promise.resolve(null), f); }, getAll: function (d, f) { return cb(Promise.resolve([]), f); }, set: noop, remove: noop },
    idle: { queryState: function (s, f) { return cb(Promise.resolve('active'), f); }, onStateChanged: ev() },
    management: { getSelf: function (f) { return cb(Promise.resolve({ id: ID, name: MAN.name, version: MAN.version }), f); } },
    sidePanel: { open: noop, setOptions: noop, setPanelBehavior: noop },
    offscreen: { createDocument: noop, closeDocument: noop, hasDocument: function (f) { return cb(Promise.resolve(false), f); } },
    browsingData: { remove: noop },
)SHIM";
const char* kPopupShim4 = R"SHIM(    power: { requestKeepAwake: noop, releaseKeepAwake: noop },
    privacy: { network: {}, services: {}, websites: {} }
  };
  window.chrome = chrome; window.browser = chrome;
  window.close = function () { call('close'); };
  var errs = [];
  window.addEventListener('error', function (e) { if (e && e.message) errs.push(e.message); });
  window.addEventListener('unhandledrejection', function (e) { if (e && e.reason) errs.push(String(e.reason.message || e.reason)); });
  if (!window.__spsBgFrame && location.pathname.indexOf('__sps_bg.html') < 0) setTimeout(function () {
    try {
      if (document.readyState !== 'complete') return;
      var b = document.body;
      if (!b) return;
      var txt = (b.innerText || '').trim();
      var vis = b.querySelectorAll('img,svg,canvas,input,button,a,select,textarea,iframe,video').length;
      var rect = b.getBoundingClientRect ? b.getBoundingClientRect() : { height: 0 };
      if (!txt && vis === 0 && (rect.height || 0) < 20) {
        var opts = (MAN.options_ui && MAN.options_ui.page) || MAN.options_page || '';
        b.style.cssText = 'margin:0;padding:18px;font:13.5px/1.5 system-ui,-apple-system,Segoe UI,sans-serif;background:#f8fafc;color:#0f172a';
        b.innerHTML = '<div style="background:#fff;border:1px solid #e2e8f0;border-radius:12px;padding:16px">' +
          '<div style="font-weight:700;font-size:15px;margin-bottom:4px">' + String((/^__MSG_(.+)__$/.test(MAN.name || '') ? msg(RegExp.$1) : '') || MAN.name || ID).replace(/</g, '&lt;') + '</div>' +
          '<div style="font-size:12px;color:#64748b;margin-bottom:10px">v' + String(MAN.version || '1.0').replace(/</g, '&lt;') + '</div>' +
          '<div style="font-size:13px;color:#334155;margin-bottom:12px">' + (function () { var d = MAN.description || ''; if (/^__MSG_(.+)__$/.test(d)) d = msg(RegExp.$1) || d; return d ? String(d).replace(/</g, '&lt;') + '<br><br>' : ''; })() +
          'Extension background rules and content scripts are active in SPS Browser.</div>' +
          (errs.length ? '<div style="font-size:11.5px;color:#b91c1c;background:#fef2f2;padding:8px;border-radius:8px;margin-bottom:12px">' + String(errs[0]).replace(/</g, '&lt;') + '</div>' : '') +
          '<div style="display:flex;gap:8px">' +
          (opts ? '<button id="__sps_opt" style="padding:7px 12px;border-radius:8px;border:0;background:#1a73e8;color:#fff;font-weight:600;cursor:pointer">Open Options</button>' : '') +
          '<button id="__sps_rel" style="padding:7px 12px;border-radius:8px;border:1px solid #cbd5e1;background:#fff;color:#0f172a;cursor:pointer">Reload</button>' +
          '<button id="__sps_st" style="padding:7px 12px;border-radius:8px;border:1px solid #cbd5e1;background:#fff;color:#0f172a;cursor:pointer">Get More Extensions</button>' +
          '</div></div>';
        var ob = document.getElementById('__sps_opt'); if (ob) ob.onclick = function () { call('options'); };
        var rb = document.getElementById('__sps_rel'); if (rb) rb.onclick = function () { location.reload(); };
        var sb = document.getElementById('__sps_st'); if (sb) sb.onclick = function () { call('store'); };
      }
    } catch (e) { }
  }, 3500);
})();
)SHIM";

// "file:///C:/Users/x/SPS Browser/..." with the characters a URL cannot hold written as %XX
std::string FileUrlOf(const std::string& path) {
  static const char* hex = "0123456789ABCDEF";
  std::string o = (!path.empty() && path[0] == '/') ? "file://" : "file:///";
  for (unsigned char c : path) {
    if (std::isalnum(c) || c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~' || c == '(' || c == ')') o.push_back(static_cast<char>(c));
    else { o.push_back('%'); o.push_back(hex[c >> 4]); o.push_back(hex[c & 15]); }
  }
  return o;
}
// the page a toolbar button opens: action/browser_action default_popup, or the options page
std::string ManifestPage(CefRefPtr<CefDictionaryValue> man, bool options) {
  auto str = [](CefRefPtr<CefDictionaryValue> d, const char* k) { return d && d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : std::string(); };
  auto dict = [](CefRefPtr<CefDictionaryValue> d, const char* k) -> CefRefPtr<CefDictionaryValue> { return d && d->HasKey(k) && d->GetType(k) == VTYPE_DICTIONARY ? d->GetDictionary(k) : nullptr; };
  if (options) {
    std::string p = str(dict(man, "options_ui"), "page");
    if (p.empty()) p = str(man, "options_page");
    return p;
  }
  for (const char* k : {"action", "browser_action", "page_action"}) { std::string p = str(dict(man, k), "default_popup"); if (!p.empty()) return p; }
  return "";
}
bool PlainHttps(const std::string& u) {
  if (u.rfind("https://", 0) != 0 || u.size() > 2000) return false;
  for (unsigned char c : u) if (c <= 32 || c == 127) return false;
  return true;
}
std::string Clean(const std::string& s, size_t max) {
  std::string o;
  for (unsigned char c : s) if (c >= 32 && c != 127) o.push_back(static_cast<char>(c));
  while (!o.empty() && o.front() == ' ') o.erase(o.begin());
  while (!o.empty() && o.back() == ' ') o.pop_back();
  if (o.size() > max) { size_t n = max; while (n > 0 && (static_cast<unsigned char>(o[n]) & 0xC0) == 0x80) --n; o.resize(n); }
  return o;
}

// A Chrome Web Store id is 32 letters a-p.  Accepts the id itself or a store page address.
bool WebStoreId(const std::string& text, std::string* id) {
  auto isId = [](const std::string& s) { if (s.size() != 32) return false; for (char c : s) if (c < 'a' || c > 'p') return false; return true; };
  std::string t = Clean(text, 600);
  if (isId(Lower(t))) { *id = Lower(t); return true; }
  const std::string low = Lower(t);
  if (low.find("chromewebstore.google.com") == std::string::npos && low.find("chrome.google.com/webstore") == std::string::npos) return false;
  size_t p = 0;
  while (p < low.size()) {   // the first run of 32 id letters that stands between separators
    const size_t e = low.find_first_of("/?&=#", p);
    const std::string part = low.substr(p, e == std::string::npos ? std::string::npos : e - p);
    if (isId(part)) { *id = part; return true; }
    if (e == std::string::npos) break;
    p = e + 1;
  }
  return false;
}
std::string StoreDownloadUrl(const std::string& id) {
  return "https://clients2.google.com/service/update2/crx?response=redirect&prodversion=135.0.7049.84&acceptformat=crx2,crx3&x=id%3D" + id + "%26installsource%3Dondemand%26uc";
}
uint32_t U32(const std::string& s, size_t o) { return static_cast<uint32_t>(static_cast<unsigned char>(s[o])) | (static_cast<uint32_t>(static_cast<unsigned char>(s[o + 1])) << 8) | (static_cast<uint32_t>(static_cast<unsigned char>(s[o + 2])) << 16) | (static_cast<uint32_t>(static_cast<unsigned char>(s[o + 3])) << 24); }
// A .crx is a zip with a header in front (CRX2 and CRX3); a plain zip passes through.
bool CrxToZip(const std::string& d, std::string* zip, std::string* err) {
  if (d.size() > 4 && d.compare(0, 2, "PK") == 0) { *zip = d; return true; }
  if (d.size() < 16 || d.compare(0, 4, "Cr24") != 0) { *err = "This is not a .zip or .crx package."; return false; }
  const uint32_t ver = U32(d, 4);
  size_t start = 0;
  if (ver == 2) start = 16 + static_cast<size_t>(U32(d, 8)) + U32(d, 12);
  else if (ver == 3) start = 12 + static_cast<size_t>(U32(d, 8));
  else { *err = "Unknown .crx version " + std::to_string(ver) + "."; return false; }
  if (start >= d.size() || d.compare(start, 2, "PK") != 0) { *err = "The .crx file is damaged."; return false; }
  *zip = d.substr(start);
  return true;
}
bool ExtractZip(const std::string& zip, const std::string& dst, std::string* err) {
  CefRefPtr<CefStreamReader> sr = CefStreamReader::CreateForData(const_cast<char*>(zip.data()), zip.size());
  CefRefPtr<CefZipReader> zr = sr ? CefZipReader::Create(sr) : nullptr;
  if (!zr || !zr->MoveToFirstFile()) { *err = "The package is not a valid zip file."; return false; }
  std::error_code ec;
  fs::create_directories(dst, ec);
  unsigned long long total = 0;
  int files = 0;
  do {
    std::string name = zr->GetFileName().ToString();
    if (name.empty() || name.rfind("__MACOSX/", 0) == 0) continue;
    const bool is_dir = name.back() == '/';
    if (is_dir) name.pop_back();
    if (name.empty()) continue;
    if (!ext::SafeRelativePath(name)) { *err = "The package contains an unsafe file path and was refused."; return false; }
    const fs::path out = fs::path(dst) / fs::path(std::u8string(name.begin(), name.end()));
    if (is_dir) { fs::create_directories(out, ec); continue; }
    const long long size = zr->GetFileSize();
    if (size < 0 || size > 25ll * 1024 * 1024 || (total += static_cast<unsigned long long>(size)) > 80ull * 1024 * 1024 || ++files > 4000) { *err = "The extension is too large (40 MB or 4000 files at most)."; return false; }
    fs::create_directories(out.parent_path(), ec);
    if (!zr->OpenFile("")) { *err = "A file in the package could not be read (encrypted zip?)."; return false; }
    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    std::string buf(64 * 1024, '\0');
    long long left = size;
    while (left > 0) {
      const int n = zr->ReadFile(&buf[0], std::min<long long>(left, static_cast<long long>(buf.size())));
      if (n <= 0) break;
      f.write(buf.data(), n);
      left -= n;
    }
    zr->CloseFile();
  } while (zr->MoveToNextFile());
  return true;
}
// __MSG_name__ -> the text from _locales/<default_locale or en>/messages.json
std::string ResolveMsg(const std::string& dir, const std::string& value, const std::string& locale) {
  if (value.rfind("__MSG_", 0) != 0 || value.size() < 8 || value.compare(value.size() - 2, 2, "__") != 0) return value;
  const std::string key = Lower(value.substr(6, value.size() - 8));
  for (const std::string& loc : {locale, std::string("en"), std::string("en_US"), std::string("en_GB")}) {
    if (loc.empty()) continue;
    CefRefPtr<CefValue> v = CefParseJSON(ReadAll(dir + "/_locales/" + loc + "/messages.json", 1u << 20), JSON_PARSER_ALLOW_TRAILING_COMMAS);
    if (!v || v->GetType() != VTYPE_DICTIONARY) continue;
    CefDictionaryValue::KeyList keys;
    v->GetDictionary()->GetKeys(keys);
    for (const auto& k : keys) {
      if (Lower(k.ToString()) != key || v->GetDictionary()->GetType(k) != VTYPE_DICTIONARY) continue;
      auto e = v->GetDictionary()->GetDictionary(k);
      if (e->HasKey("message") && e->GetType("message") == VTYPE_STRING) return e->GetString("message").ToString();
    }
  }
  return "";
}
// every __MSG_x__ inside a page becomes its text
std::string LocalizeAll(const std::string& dir, std::string html, const std::string& locale) {
  size_t at = 0;
  int guard = 0;
  while ((at = html.find("__MSG_", at)) != std::string::npos && ++guard < 400) {
    const size_t e = html.find("__", at + 6);
    if (e == std::string::npos || e - at > 80) { at += 6; continue; }
    const std::string tok = html.substr(at, e + 2 - at);
    const std::string r = ResolveMsg(dir, tok, locale);
    if (r.empty()) { at = e + 2; continue; }
    html.replace(at, tok.size(), r);
    at += r.size();
  }
  return html;
}
// the toolbar icon of an extension: the biggest square png up to 64 px named in the manifest (action icon first)
std::string ExtIconPath(const std::string& dir, CefRefPtr<CefDictionaryValue> man) {
  int best = 0;
  std::string pick;
  auto scan = [&](CefRefPtr<CefValue> v) {
    if (!v) return;
    if (v->GetType() == VTYPE_STRING) { if (!best) { pick = v->GetString(); best = 1; } return; }
    if (v->GetType() != VTYPE_DICTIONARY) return;
    CefRefPtr<CefDictionaryValue> d = v->GetDictionary();
    CefDictionaryValue::KeyList keys;
    d->GetKeys(keys);
    for (const auto& k : keys) {
      const int n = std::atoi(k.ToString().c_str());
      if (n <= 0 || d->GetType(k) != VTYPE_STRING) continue;
      const int score = n <= 64 ? n : 1;
      if (score > best) { best = score; pick = d->GetString(k); }
    }
  };
  for (const char* k : {"action", "browser_action", "page_action"})
    if (man->HasKey(k) && man->GetType(k) == VTYPE_DICTIONARY && man->GetDictionary(k)->HasKey("default_icon")) { scan(man->GetDictionary(k)->GetValue("default_icon")); break; }
  if (pick.empty() && man->HasKey("icons")) { best = 0; scan(man->GetValue("icons")); }
  if (pick.empty() || !ext::SafeRelativePath(pick)) return "";
  while (!pick.empty() && pick[0] == '/') pick.erase(0, 1);
  std::error_code e2;
  return fs::is_regular_file(dir + "/" + pick, e2) ? dir + "/" + pick : "";
}
// "example.com", "*github.com*", "https://*.example.com/*", "example.com/docs/*" or "*"  ->  Chrome match patterns
std::vector<std::string> NormalizeMatches(const std::string& input) {
  std::vector<std::string> out;
  std::string tok;
  auto flush = [&]() {
    std::string t = Clean(tok, 200);
    tok.clear();
    if (t.empty() || out.size() >= 20) return;
    if (t == "*" || t == "<all_urls>") { out.push_back("<all_urls>"); return; }
    if (t.find("://") != std::string::npos) {
      const size_t a = t.find("://") + 3;
      if (t.find('/', a) == std::string::npos) t += "/*";
      out.push_back(t);
      return;
    }
    size_t a = 0;
    while (a < t.size() && t[a] == '*') ++a;
    t = t.substr(a);
    if (t.find('/') == std::string::npos) while (!t.empty() && t.back() == '*') t.pop_back();
    if (t.rfind("www.", 0) == 0) t = t.substr(4);
    if (t.empty()) return;
    const size_t sl = t.find('/');
    const std::string host = t.substr(0, sl);
    std::string path = sl == std::string::npos ? "/*" : t.substr(sl);
    if (host.empty() || host.find('*') != std::string::npos) return;
    out.push_back("*://" + host + path);
    out.push_back("*://*." + host + path);
  };
  for (char c : input) { if (c == ',' || c == ';' || c == '\n' || c == '\r' || c == ' ' || c == '\t') flush(); else tok.push_back(c); }
  flush();
  if (out.empty()) out.push_back("<all_urls>");
  return out;
}
}  // namespace

// ---------------------------------------------------------------- installing and writing extensions
namespace {
CefRefPtr<CefListValue> ListOf(CefRefPtr<CefValue> v) { return v && v->GetType() == VTYPE_LIST ? v->GetList()->Copy() : CefListValue::Create(); }

// Finds the shallowest folder containing manifest.json inside an extracted archive, skipping __MACOSX and dot-folders.
std::string FindManifestRoot(const std::string& tmp) {
  std::error_code ec;
  if (fs::is_regular_file(tmp + "/manifest.json", ec)) return tmp;
  std::string best;
  size_t best_depth = static_cast<size_t>(-1);
  for (auto it = fs::recursive_directory_iterator(tmp, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (it->is_directory(ec) && (name == "__MACOSX" || (!name.empty() && name[0] == '.'))) {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file(ec) && name == "manifest.json") {
      const size_t d = static_cast<size_t>(it.depth());
      if (d <= 4 && d < best_depth) {
        best_depth = d;
        best = it->path().parent_path().string();
        if (d == 0) break;
      }
    }
  }
  return best.empty() ? tmp : best;
}
}  // namespace

// Copies a checked extension folder into the profile, converts its block rules and records it.  Returns the reply JSON.
std::string Shell::InstallExtensionFolder(const std::string& src, const std::string& id_in, const std::string& source, const std::string& store_id) {
  std::error_code ec;
  ext::Manifest mf;
  std::string err;
  const std::string raw = ReadAll(src + "/manifest.json", 1 << 20);
  if (!ext::ParseManifest(raw, &mf, &err)) return Msg(err.empty() ? "manifest.json was not found in the package." : err, false);
  unsigned long long total = 0;
  for (auto it = fs::recursive_directory_iterator(src, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (it->is_symlink(ec)) return Msg("The extension contains a symbolic link and was refused.", false);
    if (it->is_regular_file(ec)) total += static_cast<unsigned long long>(it->file_size(ec));
    if (total > 80ull * 1024 * 1024) return Msg("The extension is larger than 80 MB.", false);
  }
  std::string name = mf.name, desc = mf.description, locale;
  CefRefPtr<CefValue> rawv = CefParseJSON(raw, JSON_PARSER_ALLOW_TRAILING_COMMAS);
  CefRefPtr<CefDictionaryValue> rd = rawv && rawv->GetType() == VTYPE_DICTIONARY ? rawv->GetDictionary() : nullptr;
  std::string note;
  if (rd) {
    locale = Str(rd, "default_locale");
    const std::string rn = Str(rd, "name"), rdsc = Str(rd, "description");
    if (rn.rfind("__MSG_", 0) == 0) { const std::string r = ResolveMsg(src, rn, locale); if (!r.empty()) name = Clean(r, 80); }
    if (rdsc.rfind("__MSG_", 0) == 0) desc = Clean(ResolveMsg(src, rdsc, locale), 200);
    const bool bg = rd->HasKey("background"), popup = (rd->HasKey("action") && rd->GetType("action") == VTYPE_DICTIONARY && rd->GetDictionary("action")->HasKey("default_popup")) ||
                    (rd->HasKey("browser_action") && rd->GetType("browser_action") == VTYPE_DICTIONARY && rd->GetDictionary("browser_action")->HasKey("default_popup"));
    if (bg || popup) note = std::string("Runs its page scripts, styles and block rules. ") + (bg ? "Its background worker " : "") + (bg && popup ? "and " : "") + (popup ? "its toolbar popup " : "") + "are not run in SPS Browser.";
  }
  if (name.empty()) name = "Extension";
  const std::string id = id_in.empty() ? ext::ExtensionId(mf.name, src) : id_in;
  const std::string dst = ProfileDataDir() + "/extensions/" + id;
  fs::remove_all(dst, ec);
  fs::create_directories(dst, ec);
  fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
  if (ec) return Msg("Could not copy the extension: " + ec.message(), false);
  int rules = 0, skipped = 0;
  std::string abp;
  for (auto& f : mf.dnr_files) { int a = 0, b2 = 0; abp += ext::DnrToAbp(ReadAll(dst + "/" + f, 8u << 20), &a, &b2); rules += a; skipped += b2; }
  fs::create_directories(ProfileDataDir() + "/lists", ec);
  const std::string lf = ProfileDataDir() + "/lists/filters-ext-" + id + ".txt";
  if (!abp.empty()) std::ofstream(lf, std::ios::binary | std::ios::trunc) << abp; else fs::remove(lf, ec);
  CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions")), nl = CefListValue::Create();
  bool was_enabled = true, is_new = true;
  for (size_t i = 0; i < list->GetSize(); ++i) {
    if (list->GetDictionary(i)->GetString("id") == id) { was_enabled = Bool(list->GetDictionary(i), "enabled", true); is_new = false; continue; }
    nl->SetDictionary(nl->GetSize(), list->GetDictionary(i)->Copy(false));
  }
  CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
  e->SetString("id", id); e->SetString("name", name); e->SetString("version", mf.version); e->SetString("description", Clean(desc, 200));
  e->SetBool("enabled", was_enabled); e->SetInt("scripts", static_cast<int>(mf.scripts.size())); e->SetInt("rules", rules);
  e->SetString("source", source); e->SetString("store_id", store_id); e->SetString("note", note);
  if (source == "folder") e->SetString("src_path", src);   // developer mode: Reload copies this folder again
  CefRefPtr<CefListValue> perms = CefListValue::Create();
  for (size_t i = 0; i < mf.permissions.size() && i < 20; ++i) perms->SetString(perms->GetSize(), mf.permissions[i]);
  e->SetList("perms", perms);
  nl->SetDictionary(nl->GetSize(), e);
  CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(nl); store_.Set("extensions", nv);
  if (is_new) {
    CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
    CefRefPtr<CefListValue> pins = ListOf(st->HasKey("pinned_extensions") ? st->GetValue("pinned_extensions") : nullptr);
    bool already = false;
    for (size_t i = 0; i < pins->GetSize(); ++i) if (pins->GetString(i) == id) { already = true; break; }
    if (!already) {
      pins->SetString(pins->GetSize(), id);
      CefRefPtr<CefValue> pv = CefValue::Create(); pv->SetList(pins);
      st->SetValue("pinned_extensions", pv);
    }
  }
  store_.Save();
  LoadExtensions(); ReloadFilters();
  ++ext_rev_;
  PushStoreState();
  return Msg(name + " was added (" + std::to_string(mf.scripts.size()) + " script group(s), " + std::to_string(rules) + " block rule(s)" + (skipped ? ", " + std::to_string(skipped) + " unsupported rule(s) skipped" : "") + ")." + (note.empty() ? "" : " " + note), true, ",\"id\":" + JsonEscape(id));
}

// Saves an extension written in the browser: a manifest.json and one script or style file are generated, so it runs exactly like an installed one.
std::string Shell::SaveCustomExtension(CefRefPtr<CefDictionaryValue> m) {
  const std::string name = Clean(Str(m, "name"), 60), type = Str(m, "type") == "css" ? "css" : "js", code = Str(m, "code");
  const std::string run = Str(m, "run") == "click" ? "click" : "page", run_at = Str(m, "run_at") == "document_start" ? "document_start" : "document_idle";
  if (name.empty()) return Msg("Give the extension a name.", false);
  if (code.find_first_not_of(" \t\r\n") == std::string::npos) return Msg("The extension has no code.", false);
  if (code.size() > 1024 * 1024) return Msg("The code is longer than 1 MB.", false);
  std::string id = Str(m, "id");
  CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions")), nl = CefListValue::Create();
  int version_n = 1;
  bool found = false, enabled = true;
  for (size_t i = 0; i < list->GetSize(); ++i) {
    auto e = list->GetDictionary(i);
    if (!id.empty() && e->GetString("id") == id) {
      if (!Bool(e, "custom", false)) return Msg("Only extensions written here can be edited.", false);
      found = true; enabled = Bool(e, "enabled", true); version_n = e->GetInt("rev") + 1;
      continue;
    }
    nl->SetDictionary(nl->GetSize(), e->Copy(false));
  }
  if (!id.empty() && !found) return Msg("That extension no longer exists.", false);
  if (id.empty()) id = "my" + RandomHex(14);
  for (char c : id) if (!(std::isalnum(static_cast<unsigned char>(c)))) return Msg("Bad extension id.", false);
  const std::vector<std::string> pats = NormalizeMatches(Str(m, "match"));
  const std::string file = type == "css" ? "content.css" : "content.js";
  const std::string version = "1." + std::to_string(version_n);
  CefRefPtr<CefDictionaryValue> mf = CefDictionaryValue::Create();
  mf->SetInt("manifest_version", 3); mf->SetString("name", name); mf->SetString("version", version); mf->SetString("description", Clean(Str(m, "description"), 200));
  if (run == "page") {
    CefRefPtr<CefListValue> cs = CefListValue::Create(), matches = CefListValue::Create(), files = CefListValue::Create();
    for (const auto& p : pats) matches->SetString(matches->GetSize(), p);
    files->SetString(0, file);
    CefRefPtr<CefDictionaryValue> c = CefDictionaryValue::Create();
    c->SetList("matches", matches); c->SetList(type == "css" ? "css" : "js", files); c->SetString("run_at", run_at); c->SetBool("all_frames", Bool(m, "all_frames", false));
    cs->SetDictionary(0, c);
    mf->SetList("content_scripts", cs);
  }
  const std::string dst = ProfileDataDir() + "/extensions/" + id;
  std::error_code ec;
  fs::create_directories(dst, ec);
  fs::remove(dst + "/content.js", ec); fs::remove(dst + "/content.css", ec);
  { std::ofstream f(dst + "/manifest.json", std::ios::binary | std::ios::trunc); f << JsonOfDict(mf); if (!f) return Msg("Could not write the extension.", false); }
  { std::ofstream f(dst + "/" + file, std::ios::binary | std::ios::trunc); f << code; if (!f) return Msg("Could not write the extension.", false); }
  CefRefPtr<CefDictionaryValue> e = CefDictionaryValue::Create();
  e->SetString("id", id); e->SetString("name", name); e->SetString("version", version); e->SetString("description", Clean(Str(m, "description"), 200));
  e->SetBool("enabled", enabled); e->SetInt("scripts", run == "page" ? 1 : 0); e->SetInt("rules", 0); e->SetString("source", "custom");
  e->SetBool("custom", true); e->SetInt("rev", version_n); e->SetString("run", run); e->SetString("type", type); e->SetString("run_at", run_at);
  e->SetString("match", Clean(Str(m, "match"), 400)); e->SetString("note", "");
  nl->SetDictionary(nl->GetSize(), e);
  CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(nl); store_.Set("extensions", nv);
  // "show in toolbar" = pinned next to the extensions button
  if (m->HasKey("toolbar")) {
    CefRefPtr<CefListValue> pins = ListOf(store_.Dict("settings")->HasKey("pinned_extensions") ? store_.Dict("settings")->GetValue("pinned_extensions") : nullptr), np = CefListValue::Create();
    for (size_t i = 0; i < pins->GetSize(); ++i) if (pins->GetType(i) == VTYPE_STRING && pins->GetString(i).ToString() != id) np->SetString(np->GetSize(), pins->GetString(i));
    if (Bool(m, "toolbar", false)) np->SetString(np->GetSize(), id);
    CefRefPtr<CefValue> pv = CefValue::Create(); pv->SetList(np);
    store_.Dict("settings")->SetValue("pinned_extensions", pv);
    store_.Save();
  }
  LoadExtensions();
  return Msg(name + (found ? " was saved." : " was created.") + (run == "page" ? " It runs on: " + Clean(Str(m, "match"), 120) + "." : " Click its toolbar button to run it on the page you are viewing."), true, ",\"id\":" + JsonEscape(id));
}

// A package in the old SPS format ({"name","code","match","type","icon","show_in_toolbar"}) becomes an extension written here.
void Shell::RemoveExtension(const std::string& id) {
  if (id.empty() || id.find_first_of("/\\.") != std::string::npos) return;
  std::error_code ec;
  CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions")), nl = CefListValue::Create();
  for (size_t i = 0; i < list->GetSize(); ++i) {
    CefRefPtr<CefDictionaryValue> e = list->GetDictionary(i)->Copy(false);
    if (e->GetString("id") == id) {
      fs::remove_all(ProfileDataDir() + "/extensions/" + id, ec);
      fs::remove(ProfileDataDir() + "/lists/filters-ext-" + id + ".txt", ec);
      fs::remove(ProfileDataDir() + "/lists/ext-disabled-" + id + ".txt", ec);
      CefRefPtr<CefDictionaryValue> st = store_.Dict("settings");
      if (st->HasKey("pinned_extensions") && st->GetType("pinned_extensions") == VTYPE_LIST) {
        CefRefPtr<CefListValue> pins = st->GetList("pinned_extensions"), np = CefListValue::Create();
        for (size_t k = 0; k < pins->GetSize(); ++k) if (pins->GetType(k) == VTYPE_STRING && pins->GetString(k).ToString() != id) np->SetString(np->GetSize(), pins->GetString(k));
        CefRefPtr<CefValue> pv = CefValue::Create(); pv->SetList(np);
        st->SetValue("pinned_extensions", pv);
      }
      continue;
    }
    nl->SetDictionary(nl->GetSize(), e);
  }
  CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(nl); store_.Set("extensions", nv);
  LoadExtensions(); ReloadFilters();
  ++ext_rev_;
  PushStoreState();
}

bool Shell::ExtensionInstalled(const std::string& id) {
  CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions"));
  for (size_t i = 0; i < list->GetSize(); ++i) if (list->GetDictionary(i)->GetString("id") == id) return true;
  return false;
}

void Shell::PushStoreState() {
  for (Tab& t : tabs_) {
    std::string id;
    if (t.priv || !WebStoreId(t.url, &id)) continue;
    CefRefPtr<CefBrowser> b = BrowserOf(&t);
    if (b && b->GetMainFrame()) b->GetMainFrame()->ExecuteJavaScript(std::string("window.__spsStore&&window.__spsStore(") + (ExtensionInstalled(id) ? "true" : "false") + ")", "", 0);
  }
}

bool Shell::InstallFromStorePage(const std::string& page_url) {
  std::string id;
  if (!WebStoreId(page_url, &id)) return false;
  const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (now - last_store_install_ms_ < 5000) return true;   // one click can open several pop-ups: install once
  last_store_install_ms_ = now;
  if (ExtensionInstalled(id)) {   // the page's button said "Remove from Chrome"
    RemoveExtension(id);
    Notice("Extension removed", "It was removed from SPS Browser.", false);
    return true;
  }
  Notice("Adding the extension …", "Downloading from the Chrome Web Store", false);
  CefRefPtr<Shell> self(this);
  FetchText(StoreDownloadUrl(id), 80u * 1024 * 1024, [self, id](bool good, const std::string& body) {
    if (self->gone_) return;
    if (!good || body.size() < 64) { self->Notice("Could not auto-install from Web Store", "Starting direct .crx download instead.", true); self->OpenTab(StoreDownloadUrl(id), false, false); return; }
    std::string zip, err;
    if (!CrxToZip(body, &zip, &err)) { self->Notice("Extension not installed", err, true); return; }
    std::error_code ec;
    const std::string tmp = self->data_dir_ + "/tmp/ext-" + RandomHex(10);
    if (!ExtractZip(zip, tmp, &err)) { fs::remove_all(tmp, ec); self->Notice("Extension not installed", err, true); return; }
    const std::string res = self->InstallExtensionFolder(FindManifestRoot(tmp), id, "store", id);
    fs::remove_all(tmp, ec);
    CefRefPtr<CefValue> rv = CefParseJSON(res, JSON_PARSER_RFC);
    const bool ok2 = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->GetBool("ok");
    const std::string msg = rv && rv->GetType() == VTYPE_DICTIONARY && rv->GetDictionary()->HasKey("message") ? rv->GetDictionary()->GetString("message").ToString() : std::string();
    if (ok2) { ++self->ext_rev_; self->PushStoreState(); }   // tells the toolbar to list the new extension without a restart
    self->Notice(ok2 ? "Extension installed" : "Extension not installed", msg, !ok2);
  });
  return true;
}

std::string Shell::InstallExtensionData(const std::string& data, const std::string& source) {
  if (!SettingBool("extensions_enabled")) return Msg("Extensions are switched off in Settings.", false);
  if (data.empty()) return Msg("The file is empty.", false);
  std::error_code ec;
  if (data[0] == '{' || data[0] == ' ' || data[0] == '\n' || data.compare(0, 3, "\xEF\xBB\xBF{") == 0) {
    CefRefPtr<CefValue> v = CefParseJSON(data.compare(0, 3, "\xEF\xBB\xBF") == 0 ? data.substr(3) : data, JSON_PARSER_ALLOW_TRAILING_COMMAS);
    if (!v || v->GetType() != VTYPE_DICTIONARY) return Msg("The file is not valid JSON.", false);
    auto d = v->GetDictionary();
    if (d->HasKey("manifest_version")) return Msg("A manifest.json alone is not an extension. Pack the whole folder as a .zip and add that.", false);
    if (!d->HasKey("name") || !d->HasKey("code")) return Msg("An extension package needs a \"name\" and a \"code\" field.", false);
    CefRefPtr<CefDictionaryValue> in = CefDictionaryValue::Create();
    in->SetString("name", Str(d, "name")); in->SetString("description", Str(d, "description")); in->SetString("code", Str(d, "code"));
    in->SetString("match", d->HasKey("match") && d->GetType("match") == VTYPE_LIST ? [&] { std::string s; auto l = d->GetList("match"); for (size_t i = 0; i < l->GetSize(); ++i) s += (i ? "," : "") + l->GetString(i).ToString(); return s; }() : Str(d, "match"));
    const std::string t = Lower(Str(d, "type"));
    in->SetString("type", t == "css" || t == "stylesheet" ? "css" : "js");
    in->SetString("run", "page");
    in->SetBool("toolbar", Bool(d, "show_in_toolbar", false));
    return SaveCustomExtension(in);
  }
  std::string zip, err;
  if (!CrxToZip(data, &zip, &err)) return Msg(err, false);
  const std::string tmp = data_dir_ + "/tmp/ext-" + RandomHex(10);
  if (!ExtractZip(zip, tmp, &err)) { fs::remove_all(tmp, ec); return Msg(err, false); }
  const std::string r = InstallExtensionFolder(FindManifestRoot(tmp), "", source, "");
  fs::remove_all(tmp, ec);
  return r;
}

// dotted version compare: "1.2.10" > "1.2.9"
static bool VersionNewer(const std::string& a, const std::string& b) {
  auto parts = [](const std::string& v) { std::vector<long> r; std::stringstream ss(v); std::string t; while (std::getline(ss, t, '.')) r.push_back(std::strtol(t.c_str(), nullptr, 10)); return r; };
  const std::vector<long> x = parts(a), y = parts(b);
  for (size_t i = 0; i < std::max(x.size(), y.size()); ++i) { const long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0; if (p != q) return p > q; }
  return false;
}

void Shell::CheckExtensionUpdates(std::function<void(int, int, const std::string&, const std::string&)> done) {
  struct Item { std::string store_id, version, name; };
  auto items = std::make_shared<std::vector<Item>>();
  CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions"));
  for (size_t i = 0; i < list->GetSize(); ++i) {
    CefRefPtr<CefDictionaryValue> e = list->GetDictionary(i);
    if (e->GetString("source") == "store" && !e->GetString("store_id").empty())
      items->push_back({e->GetString("store_id").ToString(), e->GetString("version").ToString(), e->GetString("name").ToString()});
  }
  struct State { size_t at = 0; int updated = 0; std::string names, problem; };
  auto st = std::make_shared<State>();
  auto step = std::make_shared<std::function<void()>>();
  CefRefPtr<Shell> self(this);
  std::weak_ptr<std::function<void()>> wstep = step;
  *step = [self, items, st, wstep, done]() {
    if (st->at >= items->size()) { auto fin = done; const int n = static_cast<int>(items->size()); const int u = st->updated; const std::string nm = st->names, pr = st->problem; fin(n, u, nm, pr); return; }
    std::shared_ptr<std::function<void()>> step = wstep.lock();
    if (!step) return;
    const Item it = (*items)[st->at++];
    const std::string url = "https://clients2.google.com/service/update2/crx?response=updatecheck&prodversion=130.0.6723.58&acceptformat=crx2,crx3&x=id%3D" + it.store_id + "%26v%3D" + it.version + "%26uc";
    FetchText(url, 64u * 1024, [self, it, st, step](bool good, const std::string& xml) {
      auto next = [step]() { if (step && *step) (*step)(); };
      if (!good) { st->problem = "The store could not be reached for " + it.name + "."; next(); return; }
      const size_t uc = xml.find("<updatecheck");
      const size_t vp = uc == std::string::npos ? std::string::npos : xml.find("version=\"", uc);
      if (vp == std::string::npos) { next(); return; }   // no newer version offered
      const size_t ve = xml.find('"', vp + 9);
      const std::string newer = ve == std::string::npos ? "" : xml.substr(vp + 9, ve - vp - 9);
      if (newer.empty() || !VersionNewer(newer, it.version)) { next(); return; }
      FetchText(StoreDownloadUrl(it.store_id), 80u * 1024 * 1024, [self, it, st, next](bool ok2, const std::string& body) {
        std::string zip, err;
        if (!ok2 || body.size() < 64 || !CrxToZip(body, &zip, &err)) { st->problem = "Could not download the update of " + it.name + "."; next(); return; }
        std::error_code ec2;
        const std::string tmp = self->data_dir_ + "/tmp/ext-" + RandomHex(10);
        if (!ExtractZip(zip, tmp, &err)) { fs::remove_all(tmp, ec2); st->problem = err; next(); return; }
        const std::string r = self->InstallExtensionFolder(tmp, it.store_id, "store", it.store_id);
        fs::remove_all(tmp, ec2);
        if (r.find("\"ok\":false") == std::string::npos) { st->updated++; st->names += (st->names.empty() ? "" : ", ") + it.name; }
        else st->problem = "The update of " + it.name + " was refused.";
        next();
      });
    });
  };
  (*step)();
}

bool Shell::HandleExtCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb) {
  auto ok = [&](const std::string& j) { cb->Success(j); return true; };
  std::error_code ec;
  if (cmd == "extOpenNativePopup") {   // opens an extension's real popup in a dedicated CEF_RUNTIME_STYLE_CHROME window
    const std::string id = Str(m, "id");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos || !ExtensionInstalled(id)) return ok(Msg("Extension not found.", false));
    const std::string dir = ProfileDataDir() + "/extensions/" + id;
    CefRefPtr<CefValue> mv = CefParseJSON(ReadAll(dir + "/manifest.json", 1u << 20), JSON_PARSER_ALLOW_TRAILING_COMMAS);
    if (!mv || mv->GetType() != VTYPE_DICTIONARY) return ok(Msg("This extension has no readable manifest.", false));
    const bool opt = Str(m, "page") == "options";
    std::string page = ManifestPage(mv->GetDictionary(), opt);
    if (page.empty() || !ext::SafeRelativePath(page)) return ok("{\"ok\":false,\"none\":true}");
    const std::string ext_url = "chrome-extension://" + id + "/" + page;
    OpenTab(ext_url, true, false);
    return ok("{\"ok\":true,\"url\":" + JsonEscape(ext_url) + "}");
  }
    if (cmd == "extPopup") {   // the page of the toolbar button: written next to the extension with the chrome.* helper added, and opened under the toolbar
    const std::string id = Str(m, "id");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos || !ExtensionInstalled(id)) return ok(Msg("Extension not found.", false));
    const std::string dir = ProfileDataDir() + "/extensions/" + id;
    CefRefPtr<CefValue> mv = CefParseJSON(ReadAll(dir + "/manifest.json", 1u << 20), JSON_PARSER_ALLOW_TRAILING_COMMAS);
    if (!mv || mv->GetType() != VTYPE_DICTIONARY) return ok(Msg("This extension has no readable manifest.", false));
    CefRefPtr<CefDictionaryValue> man = mv->GetDictionary();
    const bool opt = Str(m, "page") == "options";
    std::string page = ManifestPage(man, opt);
    if (page.empty() || !ext::SafeRelativePath(page)) return ok("{\"ok\":false,\"none\":true}");
    const size_t q = page.find_first_of("?#");
    const std::string query = q == std::string::npos ? "" : page.substr(q);
    if (q != std::string::npos) page.resize(q);
    std::string html = ReadAll(dir + "/" + page, 2u << 20);
    if (html.empty()) return ok(Msg("The extension's page could not be read.", false));
    std::string locale = "en";
    if (man->HasKey("default_locale") && man->GetType("default_locale") == VTYPE_STRING) locale = man->GetString("default_locale");
    html = LocalizeAll(dir, html, locale);
    std::string msgs = ReadAll(dir + "/_locales/" + locale + "/messages.json", 1u << 20);
    for (const char* fb : {"en", "en_US", "en_GB"}) { if (msgs.empty()) msgs = ReadAll(dir + "/_locales/" + std::string(fb) + "/messages.json", 1u << 20); }
    if (msgs.empty()) msgs = "{}";
    CefRefPtr<CefValue> chk = CefParseJSON(msgs, JSON_PARSER_RFC);
    if (!chk || chk->GetType() != VTYPE_DICTIONARY) msgs = "{}";
    const std::string root_base = FileUrlOf(dir) + "/";
    std::string shim = std::string(kPopupShim1) + kPopupShim2 + kPopupShim3 + kPopupShim4;
    auto put = [&](const char* k, const std::string& v) { const size_t at = shim.find(k); if (at != std::string::npos) shim.replace(at, strlen(k), v); };
    put("@ID@", JsonEscape(id));
    {
      CefRefPtr<CefDictionaryValue> lm = man->Copy(false);
      if (lm->HasKey("name") && lm->GetType("name") == VTYPE_STRING) {
        std::string rn = lm->GetString("name").ToString();
        if (rn.rfind("__MSG_", 0) == 0) { std::string r = ResolveMsg(dir, rn, locale); if (!r.empty()) lm->SetString("name", r); }
      }
      if (lm->HasKey("description") && lm->GetType("description") == VTYPE_STRING) {
        std::string rd = lm->GetString("description").ToString();
        if (rd.rfind("__MSG_", 0) == 0) { std::string r = ResolveMsg(dir, rd, locale); if (!r.empty()) lm->SetString("description", r); }
      }
      CefRefPtr<CefValue> lmv = CefValue::Create();
      lmv->SetDictionary(lm);
      put("@MAN@", CefWriteJSON(lmv, JSON_WRITER_DEFAULT).ToString());
    }
    put("@MSG@", msgs);
    put("@BASE@", JsonEscape(root_base));
    std::vector<std::string> bg_scripts;
    if (man->HasKey("background") && man->GetType("background") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> bg = man->GetDictionary("background");
      if (bg->HasKey("service_worker") && bg->GetType("service_worker") == VTYPE_STRING) {
        std::string sw = bg->GetString("service_worker").ToString();
        if (ext::SafeRelativePath(sw)) bg_scripts.push_back(sw);
      } else if (bg->HasKey("scripts") && bg->GetType("scripts") == VTYPE_LIST) {
        CefRefPtr<CefListValue> bl = bg->GetList("scripts");
        for (size_t i = 0; i < bl->GetSize(); ++i) {
          std::string sc = bl->GetString(i).ToString();
          if (ext::SafeRelativePath(sc)) bg_scripts.push_back(sc);
        }
      }
    }
    bool bg_module = false;
    if (man->HasKey("background") && man->GetType("background") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> bg = man->GetDictionary("background");
      if (bg->HasKey("type") && bg->GetType("type") == VTYPE_STRING && bg->GetString("type").ToString() == "module") bg_module = true;
    }
    if (!bg_scripts.empty()) {
      std::string bgh = "<!doctype html><html><head><meta charset=utf-8><script>window.__spsBgFrame=1;</script><script src=\"__sps_shim.js\"></script>"
                        "<script>window.self=window;window.importScripts=function(){};"
                        "if(window.parent&&window.parent!==window){window.chrome=window.parent.chrome;window.browser=window.parent.browser;"
                        "window.parent.__spsBgBus={dispatch:function(m,snd,cb){chrome.runtime.onMessage._l.forEach(function(fn){try{fn(m,snd,cb)}catch(e){}})},connect:function(p){chrome.runtime.onConnect._l.forEach(function(fn){try{fn(p)}catch(e){}})},portMsg:function(p,m){p.onMessage._fire(m)}};var _pq=window.parent.__spsBgPending||[];window.parent.__spsBgPending=[];setTimeout(function(){_pq.forEach(function(x){try{window.parent.__spsBgBus.dispatch(x.m,x.snd,x.r)}catch(e){x.r(undefined)}})},0);}"
                        "</script>";
      for (const std::string& sc : bg_scripts) bgh += std::string("<script ") + (bg_module ? "type=\"module\" " : "") + "src=\"" + sc + "\"></script>";
      bgh += "<script>try{chrome.runtime.onInstalled._fire({reason:'install'});chrome.runtime.onStartup._fire()}catch(e){}</script></head><body></body></html>";
      std::ofstream(dir + "/__sps_bg.html", std::ios::binary | std::ios::trunc) << bgh;
      shim += "\nwindow.__spsHasBg=1;;(function(){try{if(window.__spsBgFrame||location.pathname.indexOf('__sps_bg.html')>=0)return;var f=document.createElement('iframe');f.src='" + root_base + "__sps_bg.html';f.style.cssText='display:none;width:0;height:0;border:0';(document.documentElement||document.head).appendChild(f)}catch(e){}})();\n";
    }
    std::ofstream(dir + "/__sps_shim.js", std::ios::binary | std::ios::trunc) << shim;
    // Strip restrictive <meta http-equiv="Content-Security-Policy"> tags that can block local shim/assets on file://
    {
      std::string low = Lower(html);
      size_t pos = 0;
      while ((pos = low.find("content-security-policy", pos)) != std::string::npos) {
        const size_t open = low.rfind("<meta", pos);
        const size_t close = low.find('>', pos);
        if (open != std::string::npos && close != std::string::npos && (pos - open) < 200) {
          html.erase(open, close - open + 1);
          low.erase(open, close - open + 1);
          pos = open;
        } else {
          pos += 23;
        }
      }
    }
    // Rewrite root-relative asset URLs (src="/...", href="/...") to the extension root directory
    for (const std::string& attr : {std::string("src=\""), std::string("href=\""), std::string("src='"), std::string("href='")}) {
      size_t pos = 0;
      while ((pos = html.find(attr, pos)) != std::string::npos) {
        const size_t v = pos + attr.size();
        if (v < html.size() && html[v] == '/' && (v + 1 >= html.size() || html[v + 1] != '/')) {
          html.replace(v, 1, root_base);
          pos = v + root_base.size();
        } else {
          pos = v;
        }
      }
    }
    // Strip crossorigin attributes so local file:/// module/asset loads are not blocked by anonymous CORS checks
    for (const std::string& co : {std::string(" crossorigin=\"anonymous\""), std::string(" crossorigin='anonymous'"), std::string(" crossorigin=\"use-credentials\""), std::string(" crossorigin='use-credentials'"), std::string(" crossorigin=\"\""), std::string(" crossorigin=''"), std::string(" crossorigin ")}) {
      size_t cp = 0;
      while ((cp = html.find(co, cp)) != std::string::npos) {
        html.replace(cp, co.size(), co.back() == ' ' ? " " : "");
      }
    }
    const size_t slash = page.rfind('/');
    const std::string page_base = FileUrlOf(slash == std::string::npos ? dir : dir + "/" + page.substr(0, slash)) + "/";
    const std::string tag = "<script src=\"" + FileUrlOf(dir + "/__sps_shim.js") + "\"></script><base href=\"" + page_base + "\">";
    size_t at = std::string::npos;
    { std::string low = Lower(html); const size_t h = low.find("<head"); if (h != std::string::npos) { const size_t e = low.find('>', h); if (e != std::string::npos) at = e + 1; } }
    if (at == std::string::npos) at = 0;
    html.insert(at, tag);
    const std::string wrap = (slash == std::string::npos ? "" : page.substr(0, slash + 1)) + "__sps_page.html";
    std::ofstream(dir + "/" + wrap, std::ios::binary | std::ios::trunc) << html;
    std::string name = id;
    if (man->HasKey("name") && man->GetType("name") == VTYPE_STRING) name = ResolveMsg(dir, man->GetString("name"), locale);
    if (name.empty() || name.rfind("__MSG_", 0) == 0) name = id;
    return ok("{\"ok\":true,\"url\":" + JsonEscape(FileUrlOf(dir + "/" + wrap) + query) + ",\"name\":" + JsonEscape(name) + "}");
  }
  if (cmd == "extStorage") {   // chrome.storage of the extension pages: one small JSON file per extension (and area)
    const std::string id = Str(m, "id"), op = Str(m, "op"), area = Str(m, "area");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos || !ExtensionInstalled(id)) return ok("null");
    const std::string safe_area = (area == "sync" || area == "session" || area == "managed") ? area : "local";
    const std::string file = ProfileDataDir() + "/ext_storage/" + id + "-" + safe_area + ".json";
    CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
    { CefRefPtr<CefValue> v = CefParseJSON(ReadAll(file, 8u << 20), JSON_PARSER_RFC); if (v && v->GetType() == VTYPE_DICTIONARY) d = v->GetDictionary(); }
    CefRefPtr<CefValue> kv = m->HasKey("keys") ? m->GetValue("keys") : nullptr;
    auto save = [&]() { fs::create_directories(ProfileDataDir() + "/ext_storage", ec); CefRefPtr<CefValue> v = CefValue::Create(); v->SetDictionary(d); std::ofstream(file, std::ios::binary | std::ios::trunc) << CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString(); };
    if (op == "get") {
      CefRefPtr<CefDictionaryValue> out = CefDictionaryValue::Create();
      if (!kv || kv->GetType() == VTYPE_NULL) { for (const CefString& k : [&]{ CefDictionaryValue::KeyList l; d->GetKeys(l); return l; }()) out->SetValue(k, d->GetValue(k)->Copy()); }
      else if (kv->GetType() == VTYPE_STRING) { const CefString k = kv->GetString(); if (d->HasKey(k)) out->SetValue(k, d->GetValue(k)->Copy()); }
      else if (kv->GetType() == VTYPE_LIST) { CefRefPtr<CefListValue> l = kv->GetList(); for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_STRING && d->HasKey(l->GetString(i))) out->SetValue(l->GetString(i), d->GetValue(l->GetString(i))->Copy()); }
      else if (kv->GetType() == VTYPE_DICTIONARY) { CefRefPtr<CefDictionaryValue> defs = kv->GetDictionary(); CefDictionaryValue::KeyList l; defs->GetKeys(l); for (const CefString& k : l) out->SetValue(k, (d->HasKey(k) ? d->GetValue(k) : defs->GetValue(k))->Copy()); }
      CefRefPtr<CefValue> r = CefValue::Create(); r->SetDictionary(out);
      return ok(JsonOf(r));
    }
    if (op == "set" && m->HasKey("items") && m->GetType("items") == VTYPE_DICTIONARY) {
      CefRefPtr<CefDictionaryValue> items = m->GetDictionary("items"), changes = CefDictionaryValue::Create();
      CefDictionaryValue::KeyList l; items->GetKeys(l);
      for (const CefString& k : l) {
        CefRefPtr<CefDictionaryValue> c = CefDictionaryValue::Create();
        if (d->HasKey(k)) c->SetValue("oldValue", d->GetValue(k)->Copy());
        c->SetValue("newValue", items->GetValue(k)->Copy());
        changes->SetDictionary(k, c);
        d->SetValue(k, items->GetValue(k)->Copy());
      }
      save();
      CefRefPtr<CefValue> r = CefValue::Create(); r->SetDictionary(changes);
      return ok(JsonOf(r));
    }
    if (op == "remove" && kv) {
      if (kv->GetType() == VTYPE_STRING) d->Remove(kv->GetString());
      else if (kv->GetType() == VTYPE_LIST) { CefRefPtr<CefListValue> l = kv->GetList(); for (size_t i = 0; i < l->GetSize(); ++i) if (l->GetType(i) == VTYPE_STRING) d->Remove(l->GetString(i)); }
      save();
      return ok("null");
    }
    if (op == "clear") { d->Clear(); save(); return ok("null"); }
    return ok("null");
  }
  if (cmd == "extTabApi") {   // safe tab interaction for extension popups & background scripts (CSS, JS, reload)
    const std::string id = Str(m, "id"), op = Str(m, "op");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos || !ExtensionInstalled(id)) return ok("{\"ok\":false,\"error\":\"Extension not found.\"}");
    if (!SettingBool("extensions_enabled")) return ok("{\"ok\":false,\"error\":\"Extensions are switched off in Settings.\"}");
    Tab* t = Active();
    CefRefPtr<CefBrowser> b = t ? BrowserOf(t) : nullptr;
    const bool is_http = t && (t->url.rfind("http://", 0) == 0 || t->url.rfind("https://", 0) == 0);
    if (!t || !t->internal.empty() || !b || !is_http) return ok("{\"ok\":false,\"error\":\"Open a normal web page first.\"}");
    if (t->priv) return ok("{\"ok\":false,\"error\":\"Extensions do not run in private tabs.\"}");
    if (SettingBool("banking_block_extensions") && IsBankingUrl(t->url)) return ok("{\"ok\":false,\"error\":\"Banking shield: extensions are paused on bank pages.\"}");
    const std::string dir = ProfileDataDir() + "/extensions/" + id;
    if (op == "tabReload") {
      b->Reload();
      return ok("{\"ok\":true}");
    }
    if (op == "tabMsg") {
      return ok("{\"ok\":true}");
    }
    if (op == "insertCSS") {
      std::string css_text = Str(m, "css"), file_key;
      if (m->HasKey("files") && m->GetType("files") == VTYPE_LIST) {
        CefRefPtr<CefListValue> fl = m->GetList("files");
        for (size_t i = 0; i < fl->GetSize(); ++i) {
          if (fl->GetType(i) != VTYPE_STRING) continue;
          const std::string fp = fl->GetString(i).ToString();
          if (!ext::SafeRelativePath(fp)) return ok("{\"ok\":false,\"error\":\"Unsafe stylesheet path refused.\"}");
          const std::string content = ReadAll(dir + "/" + fp, 1u << 20);
          if (!content.empty()) {
            if (!css_text.empty()) css_text += "\n";
            css_text += content;
            if (file_key.empty()) file_key = fp;
          }
        }
      }
      if (css_text.empty()) return ok("{\"ok\":false,\"error\":\"Stylesheet is empty or missing.\"}");
      const std::string js = "(function(){try{var id=" + JsonEscape(id) + ",fk=" + JsonEscape(file_key) +
                             ";var old=document.querySelectorAll('style[data-sps-ext]');for(var i=0;i<old.length;i++){if(old[i].getAttribute('data-sps-ext')===id&&(!fk||old[i].getAttribute('data-sps-file')===fk))old[i].remove();}"
                             "var s=document.createElement('style');s.setAttribute('data-sps-ext',id);if(fk)s.setAttribute('data-sps-file',fk);"
                             "s.textContent=" + JsonEscape(css_text) + ";(document.head||document.documentElement).appendChild(s);return true;}catch(e){return false;}})()";
      Evaluate(t, js, [cb](bool good, const std::string&) {
        cb->Success(good ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"Could not apply stylesheet to this page.\"}");
      });
      return true;
    }
    if (op == "removeCSS") {
      std::string file_key;
      if (m->HasKey("files") && m->GetType("files") == VTYPE_LIST && m->GetList("files")->GetSize() > 0 && m->GetList("files")->GetType(0) == VTYPE_STRING) {
        const std::string fp = m->GetList("files")->GetString(0).ToString();
        if (ext::SafeRelativePath(fp)) file_key = fp;
      }
      const std::string js = "(function(){try{var id=" + JsonEscape(id) + ",fk=" + JsonEscape(file_key) +
                             ";var old=document.querySelectorAll('style[data-sps-ext]');for(var i=0;i<old.length;i++){if(old[i].getAttribute('data-sps-ext')===id&&(!fk||old[i].getAttribute('data-sps-file')===fk))old[i].remove();}return true;}catch(e){return false;}})()";
      Evaluate(t, js, [cb](bool good, const std::string&) {
        cb->Success(good ? "{\"ok\":true}" : "{\"ok\":false}");
      });
      return true;
    }
    if (op == "execScript") {
      std::string code = Str(m, "code");
      const bool has_files = m->HasKey("files") && m->GetType("files") == VTYPE_LIST;
      if (has_files) {
        std::string combined;
        CefRefPtr<CefListValue> fl = m->GetList("files");
        for (size_t i = 0; i < fl->GetSize(); ++i) {
          if (fl->GetType(i) != VTYPE_STRING) continue;
          const std::string fp = fl->GetString(i).ToString();
          if (!ext::SafeRelativePath(fp)) return ok("{\"ok\":false,\"error\":\"Unsafe script path refused.\"}");
          const std::string content = ReadAll(dir + "/" + fp, 2u << 20);
          if (content.empty()) return ok("{\"ok\":false,\"error\":\"Script file could not be read.\"}");
          combined += "(function(){\n" + content + "\n})();\n";
        }
        code = combined;
      }
      if (code.empty()) return ok("{\"ok\":false,\"error\":\"Script is empty.\"}");
      const bool is_expr = !has_files && !code.empty() && code.front() == '(' && code.find(".apply(null,") != std::string::npos;
      const std::string wrapped = is_expr
          ? "(function(){try{return (" + code + ");}catch(e){return {__spsErr:String(e)};}})()"
          : "(function(){try{" + code + "\nreturn null;}catch(e){return {__spsErr:String(e)};}})()";
      Evaluate(t, wrapped, [cb](bool good, const std::string& json) {
        if (!good) { cb->Success("{\"ok\":false,\"error\":\"Could not run script on this page.\"}"); return; }
        CefRefPtr<CefValue> rv = CefParseJSON(json, JSON_PARSER_RFC);
        if (rv && rv->GetType() == VTYPE_DICTIONARY) {
          CefRefPtr<CefDictionaryValue> rd = rv->GetDictionary();
          if (rd->HasKey("exceptionDetails")) {
            cb->Success("{\"ok\":false,\"error\":\"Script error on page.\"}");
            return;
          }
          if (rd->HasKey("result") && rd->GetType("result") == VTYPE_DICTIONARY) {
            CefRefPtr<CefDictionaryValue> r = rd->GetDictionary("result");
            if (r->HasKey("value")) {
              CefRefPtr<CefValue> val = r->GetValue("value");
              if (val->GetType() == VTYPE_DICTIONARY && val->GetDictionary()->HasKey("__spsErr")) {
                cb->Success("{\"ok\":false,\"error\":" + JsonEscape(val->GetDictionary()->GetString("__spsErr").ToString()) + "}");
                return;
              }
              cb->Success("{\"ok\":true,\"results\":[{\"result\":" + JsonOf(val) + "}]}");
              return;
            }
          }
        }
        cb->Success("{\"ok\":true,\"results\":[{\"result\":null}]}");
      });
      return true;
    }
    return ok("{\"ok\":false,\"error\":\"Unsupported tab action.\"}");
  }
  if (cmd == "extList") {
    CefRefPtr<CefListValue> l = ListOf(store_.Get("extensions"))->Copy();
    for (size_t i = 0; i < l->GetSize(); ++i) {   // the real icon of each extension, and a readable name when an old install kept the __MSG_ placeholder
      CefRefPtr<CefDictionaryValue> e = l->GetDictionary(i);
      const std::string xid = e->GetString("id");
      if (xid.empty() || xid.find_first_of("/\\.") != std::string::npos) continue;
      const std::string xd = ProfileDataDir() + "/extensions/" + xid;
      CefRefPtr<CefValue> xm = CefParseJSON(ReadAll(xd + "/manifest.json", 1u << 20), JSON_PARSER_ALLOW_TRAILING_COMMAS);
      if (!xm || xm->GetType() != VTYPE_DICTIONARY) continue;
      CefRefPtr<CefDictionaryValue> md = xm->GetDictionary();
      const std::string ip = ExtIconPath(xd, md);
      if (!ip.empty()) e->SetString("icon", FileUrlOf(ip));
      if (e->GetString("name").ToString().rfind("__MSG_", 0) == 0 && md->HasKey("default_locale")) {
        const std::string r = ResolveMsg(xd, e->GetString("name"), md->GetString("default_locale"));
        if (!r.empty()) e->SetString("name", r);
      }
      const std::string dp = ManifestPage(md, false);
      e->SetString("default_popup", dp);
      e->SetBool("has_popup", !dp.empty());
    }
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetList(l);
    return ok("{\"list\":" + JsonOf(v) + ",\"dev\":" + (SettingBool("extension_dev_mode") ? "true" : "false") + ",\"enabled\":" + (SettingBool("extensions_enabled") ? "true" : "false") + ",\"store\":" + (SettingBool("extensions_allow_store") ? "true" : "false") + ",\"unpacked\":" + (SettingBool("extensions_allow_unpacked") ? "true" : "false") + "}");
  }
  if (cmd == "extReload" || cmd == "extManifest") {   // developer mode only
    if (!SettingBool("extension_dev_mode")) return ok(Msg("Turn on Extension developer mode in Settings > Sync and extensions.", false));
    const std::string id = Str(m, "id");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos) return ok(Msg("Extension not found.", false));
    CefRefPtr<CefListValue> l = ListOf(store_.Get("extensions"));
    for (size_t i = 0; i < l->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> e = l->GetDictionary(i);
      if (e->GetString("id") != id) continue;
      if (cmd == "extManifest") {
        std::ifstream f(ProfileDataDir() + "/extensions/" + id + "/manifest.json", std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        std::string t = ss.str(); if (t.size() > 100000) t.resize(100000);
        return ok("{\"ok\":true,\"text\":" + JsonEscape(t) + "}");
      }
      const std::string from = Str(e, "src_path");
      if (from.empty() || !fs::is_directory(from, ec)) return ok(Msg("Only extensions added from a folder can be reloaded, and the folder must still exist.", false));
      return ok(InstallExtensionFolder(from, id, "folder", ""));
    }
    return ok(Msg("Extension not found.", false));
  }
  if (cmd == "extAdd") {   // an unpacked folder
    if (!SettingBool("extensions_enabled")) return ok(Msg("Extensions are switched off in Settings.", false));
    if (!SettingBool("extensions_allow_unpacked")) return ok(Msg("Turn on \"Allow unpacked extensions\" in Settings > Sync and extensions first.", false));
    std::string src = Str(m, "path");
    while (!src.empty() && (src.back() == '/' || src.back() == '\\')) src.pop_back();
    if (src.empty() || !fs::is_directory(src, ec)) return ok(Msg("Folder not found.", false));
    return ok(InstallExtensionFolder(src, "", "folder", ""));
  }
  if (cmd == "extInstallStore" || cmd == "extInstallPackage" || cmd == "extInstallData") {
    if (!SettingBool("extensions_enabled")) return ok(Msg("Extensions are switched off in Settings.", false));
    if (!SettingBool("extensions_allow_store")) return ok(Msg("Turn on \"Allow Chrome Web Store installs\" in Settings > Sync and extensions first.", false));
    CefRefPtr<Shell> self(this);
    if (cmd == "extInstallData") {   // a file chosen on the manager page (base64, 8 MB at most)
      const std::string b64 = Str(m, "b64");
      if (b64.empty() || b64.size() > 11u * 1024 * 1024) return ok(Msg("Choose a file of at most 8 MB. For a bigger one use its folder or a link.", false));
      CefRefPtr<CefBinaryValue> bin = CefBase64Decode(b64);
      if (!bin || bin->GetSize() == 0) return ok(Msg("The file could not be read.", false));
      std::string data(bin->GetSize(), '\0');
      bin->GetData(&data[0], data.size(), 0);
      return ok(InstallExtensionData(data, "file"));
    }
    const std::string text = Clean(Str(m, cmd == "extInstallStore" ? "text" : "src"), 2000);
    std::string store_id;
    if (WebStoreId(text, &store_id)) {
      FetchText(StoreDownloadUrl(store_id), 80u * 1024 * 1024, [self, cb, store_id](bool good, const std::string& body) {
        if (!good || body.size() < 64) { cb->Success(Msg("Could not download this extension from the Chrome Web Store. Check the link or id, and that the extension still exists.", false)); return; }
        std::string zip, err;
        if (!CrxToZip(body, &zip, &err)) { cb->Success(Msg(err, false)); return; }
        std::error_code ec2;
        const std::string tmp = self->data_dir_ + "/tmp/ext-" + RandomHex(10);
        if (!ExtractZip(zip, tmp, &err)) { fs::remove_all(tmp, ec2); cb->Success(Msg(err, false)); return; }
        const std::string r = self->InstallExtensionFolder(FindManifestRoot(tmp), store_id, "store", store_id);
        fs::remove_all(tmp, ec2);
        cb->Success(r);
      });
      return true;
    }
    if (text.empty()) return ok(Msg("Paste a Chrome Web Store link or an extension id.", false));
    if (PlainHttps(text)) {
      FetchText(text, 80u * 1024 * 1024, [self, cb](bool good, const std::string& body) {
        cb->Success(good ? self->InstallExtensionData(body, "link") : Msg("Could not download that link.", false));
      });
      return true;
    }
    if (text.find("://") != std::string::npos) return ok(Msg("Only https links are accepted.", false));
    // a path on this computer: a folder, a .zip / .crx or an old-style .json package
    std::string p = text;
    if (fs::is_directory(p, ec)) {
      if (!SettingBool("extensions_allow_unpacked")) return ok(Msg("Turn on \"Allow unpacked extensions\" in Settings > Sync and extensions first.", false));
      return ok(InstallExtensionFolder(p, "", "folder", ""));
    }
    if (!fs::is_regular_file(p, ec)) return ok(Msg("That is not a Chrome Web Store link, an https link or a file on this computer.", false));
    return ok(InstallExtensionData(ReadAll(p, 80u * 1024 * 1024), "file"));
  }
  if (cmd == "extSave") {
    if (!SettingBool("extensions_enabled")) return ok(Msg("Extensions are switched off in Settings.", false));
    return ok(SaveCustomExtension(m));
  }
  if (cmd == "extGet" || cmd == "extExport") {   // the source of an extension written here
    const std::string id = Str(m, "id");
    CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions"));
    for (size_t i = 0; i < list->GetSize(); ++i) {
      auto e = list->GetDictionary(i);
      if (e->GetString("id") != id) continue;
      if (!Bool(e, "custom", false)) return ok(Msg("Only extensions written here can be opened for editing.", false));
      const bool css = e->GetString("type") == "css";
      const std::string code = ReadAll(ProfileDataDir() + "/extensions/" + id + (css ? "/content.css" : "/content.js"), 1u << 20);
      if (cmd == "extExport") {   // the old SPS package format, so the file also works in the Python browser
        CefRefPtr<CefDictionaryValue> d = CefDictionaryValue::Create();
        d->SetString("name", e->GetString("name")); d->SetString("description", e->GetString("description")); d->SetString("version", e->GetString("version"));
        d->SetString("author", ""); d->SetString("match", e->GetString("match").empty() ? "*" : e->GetString("match")); d->SetString("type", css ? "CSS" : "JavaScript");
        d->SetString("code", code); d->SetString("icon", ""); d->SetBool("show_in_toolbar", false);
        return ok("{\"ok\":true,\"json\":" + JsonEscape(JsonOfDict(d)) + "}");
      }
      CefRefPtr<CefDictionaryValue> d = e->Copy(false);
      d->SetString("code", code);
      return ok("{\"ok\":true,\"ext\":" + JsonOfDict(d) + "}");
    }
    return ok(Msg("That extension no longer exists.", false));
  }
  if (cmd == "extRun") {   // run an extension that was written with "run when I click its button" on the page being viewed
    const std::string id = Str(m, "id");
    Tab* a = Active();
    if (!a || !a->internal.empty() || a->url.rfind("http", 0) != 0) return ok(Msg("Open a web page first.", false));
    if (a->priv) return ok(Msg("Extensions do not run in private tabs.", false));
    CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions"));
    for (size_t i = 0; i < list->GetSize(); ++i) {
      auto e = list->GetDictionary(i);
      if (e->GetString("id") != id) continue;
      if (!Bool(e, "enabled", true)) return ok(Msg("This extension is turned off.", false));
      if (!Bool(e, "custom", false) || e->GetString("run") != "click") return ok(Msg("This extension runs by itself on the pages it matches.", false));
      CefRefPtr<CefBrowser> b = BrowserOf(a);
      if (!b) return ok(Msg("The page is not ready.", false));
      const bool css = e->GetString("type") == "css";
      const std::string code = ReadAll(ProfileDataDir() + "/extensions/" + id + (css ? "/content.css" : "/content.js"), 1u << 20);
      if (css) b->GetMainFrame()->ExecuteJavaScript("(function(){var s=document.createElement('style');s.setAttribute('data-sps-ext','" + id + "');s.textContent=" + JsonEscape(code) + ";(document.head||document.documentElement).appendChild(s)})()", "", 0);
      else b->GetMainFrame()->ExecuteJavaScript(ext::WrapScript(id, e->GetString("name"), e->GetString("version"), code, SettingBool("extension_sandbox")), "sps-ext://" + id + "/content.js", 0);
      return ok(Msg(e->GetString("name").ToString() + " ran on this page."));
    }
    return ok(Msg("That extension no longer exists.", false));
  }
  if (cmd == "extCheckUpdates") {   // extensions that came from the Chrome Web Store: ask the store for a newer version, install it
    if (!SettingBool("extensions_enabled")) return ok(Msg("Extensions are switched off in Settings.", false));
    CefRefPtr<Shell> self(this);
    CheckExtensionUpdates([self, cb](int checked, int updated, const std::string& names, const std::string& problem) {
      std::string msg = checked == 0 ? "No extension from the Chrome Web Store is installed, so there is nothing to update."
                        : updated == 0 ? "All " + std::to_string(checked) + " store extension(s) are up to date."
                                       : std::to_string(updated) + " extension(s) updated: " + names + ".";
      if (!problem.empty()) msg += " " + problem;
      cb->Success("{\"ok\":true,\"checked\":" + std::to_string(checked) + ",\"updated\":" + std::to_string(updated) + ",\"message\":" + JsonEscape(msg) + "}");
    });
    return true;
  }
  if (cmd == "extToggle" || cmd == "extRemove") {
    const std::string id = Str(m, "id");
    if (id.empty() || id.find_first_of("/\\.") != std::string::npos) return ok("{\"ok\":false,\"error\":\"Invalid extension id.\"}");
    if (cmd == "extRemove") { RemoveExtension(id); return ok("{\"ok\":true}"); }
    CefRefPtr<CefListValue> list = ListOf(store_.Get("extensions")), nl = CefListValue::Create();
    for (size_t i = 0; i < list->GetSize(); ++i) {
      CefRefPtr<CefDictionaryValue> e = list->GetDictionary(i)->Copy(false);
      if (e->GetString("id") == id) {
        const bool on = Bool(m, "enabled", true);
        e->SetBool("enabled", on);
        if (!on) fs::rename(ProfileDataDir() + "/lists/filters-ext-" + id + ".txt", ProfileDataDir() + "/lists/ext-disabled-" + id + ".txt", ec);
        else fs::rename(ProfileDataDir() + "/lists/ext-disabled-" + id + ".txt", ProfileDataDir() + "/lists/filters-ext-" + id + ".txt", ec);
      }
      nl->SetDictionary(nl->GetSize(), e);
    }
    CefRefPtr<CefValue> nv = CefValue::Create(); nv->SetList(nl); store_.Set("extensions", nv);
    LoadExtensions(); ReloadFilters(); ++ext_rev_;
    return ok("{\"ok\":true}");
  }
  return false;
}
}  // namespace sps
