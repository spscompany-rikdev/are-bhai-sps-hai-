#include "ext_core.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "minijson.h"

namespace sps::ext {
namespace {
std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
// wildcard match where '*' matches anything (including '/')
bool Glob(const std::string& pat, size_t pi, const std::string& s, size_t si) {
  while (pi < pat.size()) {
    if (pat[pi] == '*') {
      while (pi < pat.size() && pat[pi] == '*') ++pi;
      if (pi == pat.size()) return true;
      for (size_t k = si; k <= s.size(); ++k) if (Glob(pat, pi, s, k)) return true;
      return false;
    }
    if (si >= s.size() || pat[pi] != s[si]) return false;
    ++pi; ++si;
  }
  return si == s.size();
}
std::string JsStr(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
    else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r";
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else if (c == '<') o += "\\u003c";
    else o += static_cast<char>(c);
  }
  return o + "\"";
}
}  // namespace

bool SafeRelativePath(const std::string& p) {
  if (p.empty() || p.size() > 260 || p[0] == '/' || p[0] == '\\' || p.find(':') != std::string::npos || p.find('\\') != std::string::npos) return false;
  size_t a = 0;
  while (a <= p.size()) {
    size_t e = p.find('/', a);
    if (e == std::string::npos) e = p.size();
    const std::string part = p.substr(a, e - a);
    if (part == "..") return false;
    a = e + 1;
  }
  return std::none_of(p.begin(), p.end(), [](unsigned char c) { return c < 0x20; });
}

bool ParseManifest(const std::string& text, Manifest* m, std::string* err) {
  mj::Value v;
  std::string e;
  if (!mj::Parse(text, &v, &e)) { if (err) *err = "manifest.json is not valid JSON: " + e; return false; }
  if (v.t != mj::Value::kObj) { if (err) *err = "manifest.json must be an object"; return false; }
  m->name = v.Str("name"); m->version = v.Str("version"); m->description = v.Str("description");
  m->manifest_version = static_cast<int>(v.Num("manifest_version", 0));
  if (m->name.empty() || m->version.empty()) { if (err) *err = "manifest needs name and version"; return false; }
  if (m->name.size() > 80 || m->name.rfind("__MSG_", 0) == 0) m->name = m->name.rfind("__MSG_", 0) == 0 ? "Extension" : m->name.substr(0, 80);
  if (m->manifest_version != 2 && m->manifest_version != 3) { if (err) *err = "manifest_version must be 2 or 3"; return false; }
  m->permissions = v.Strs("permissions");
  if (auto cs = v.Get("content_scripts"); cs && cs->t == mj::Value::kArr) {
    for (auto& c : cs->a) {
      if (c.t != mj::Value::kObj) continue;
      ContentScript s;
      s.matches = c.Strs("matches"); s.exclude = c.Strs("exclude_matches"); s.js = c.Strs("js"); s.css = c.Strs("css");
      s.run_at = c.Str("run_at", "document_idle"); s.all_frames = c.Bool("all_frames", false);
      if (s.run_at != "document_start" && s.run_at != "document_end" && s.run_at != "document_idle") s.run_at = "document_idle";
      for (auto& f : s.js) if (!SafeRelativePath(f)) { if (err) *err = "unsafe script path: " + f; return false; }
      for (auto& f : s.css) if (!SafeRelativePath(f)) { if (err) *err = "unsafe css path: " + f; return false; }
      if (!s.matches.empty()) m->scripts.push_back(std::move(s));
    }
  }
  if (auto d = v.Get("declarative_net_request"); d && d->t == mj::Value::kObj) {
    if (auto rr = d->Get("rule_resources"); rr && rr->t == mj::Value::kArr)
      for (auto& r : rr->a) if (r.t == mj::Value::kObj && r.Bool("enabled", true)) {
        const std::string f = r.Str("path");
        if (!SafeRelativePath(f)) { if (err) *err = "unsafe rules path: " + f; return false; }
        m->dnr_files.push_back(f);
      }
  }
  return true;
}

bool MatchPattern(const std::string& pattern, const std::string& url) {
  if (pattern == "<all_urls>") return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 || url.rfind("file://", 0) == 0;
  const size_t sc = pattern.find("://");
  if (sc == std::string::npos) return false;
  const std::string pscheme = pattern.substr(0, sc);
  const size_t hs = sc + 3, ps = pattern.find('/', hs);
  if (ps == std::string::npos) return false;
  const std::string phost = Lower(pattern.substr(hs, ps - hs)), ppath = pattern.substr(ps);
  const size_t us = url.find("://");
  if (us == std::string::npos) return false;
  const std::string uscheme = Lower(url.substr(0, us));
  const size_t uhs = us + 3, ups = url.find_first_of("/?#", uhs);
  std::string uhost = Lower(url.substr(uhs, ups == std::string::npos ? std::string::npos : ups - uhs));
  std::string upath = ups == std::string::npos ? "/" : url.substr(ups);
  if (upath[0] != '/') upath = "/" + upath;
  const size_t hash = upath.find('#');
  if (hash != std::string::npos) upath.erase(hash);
  const size_t at = uhost.rfind('@');
  if (at != std::string::npos) uhost.erase(0, at + 1);
  const size_t colon = uhost.rfind(':');
  if (colon != std::string::npos && uhost.find(']') == std::string::npos) uhost.erase(colon);
  if (pscheme == "*") { if (uscheme != "http" && uscheme != "https") return false; }
  else if (pscheme != uscheme) return false;
  if (phost != "*") {
    if (phost.rfind("*.", 0) == 0) { const std::string base = phost.substr(2); if (!(uhost == base || (uhost.size() > base.size() && uhost.compare(uhost.size() - base.size(), base.size(), base) == 0 && uhost[uhost.size() - base.size() - 1] == '.'))) return false; }
    else if (phost != uhost) return false;
  }
  return Glob(ppath, 0, upath, 0);
}
bool MatchesAny(const std::vector<std::string>& ps, const std::string& url) { return std::any_of(ps.begin(), ps.end(), [&](const std::string& p) { return MatchPattern(p, url); }); }

std::string DnrToAbp(const std::string& json, int* converted, int* skipped) {
  mj::Value v;
  std::string out;
  int ok = 0, no = 0;
  if (!mj::Parse(json, &v) || v.t != mj::Value::kArr) { if (converted) *converted = 0; if (skipped) *skipped = 0; return ""; }
  for (auto& r : v.a) {
    if (r.t != mj::Value::kObj) { ++no; continue; }
    const mj::Value* act = r.Get("action");
    const mj::Value* cond = r.Get("condition");
    if (!act || !cond) { ++no; continue; }
    const std::string type = act->Str("type");
    if ((type != "block" && type != "allow") || cond->Get("regexFilter")) { ++no; continue; }
    std::string f = cond->Str("urlFilter");
    const auto req_domains = cond->Strs("requestDomains");
    if (f.empty() && !req_domains.empty()) f = "||" + req_domains[0] + "^";
    if (f.empty()) f = "*";
    if (f.find('$') != std::string::npos || f.find('\n') != std::string::npos) { ++no; continue; }
    std::vector<std::string> opts;
    static const std::pair<const char*, const char*> kTypes[] = {{"main_frame", "document"}, {"sub_frame", "subdocument"}, {"stylesheet", "stylesheet"}, {"script", "script"}, {"image", "image"},
        {"font", "font"}, {"object", "object"}, {"xmlhttprequest", "xmlhttprequest"}, {"ping", "ping"}, {"media", "media"}, {"websocket", "websocket"}, {"other", "other"}};
    auto map_type = [&](const std::string& t) { for (auto& p : kTypes) if (t == p.first) return std::string(p.second); return std::string(); };
    for (auto& t : cond->Strs("resourceTypes")) { const std::string m = map_type(t); if (!m.empty()) opts.push_back(m); }
    for (auto& t : cond->Strs("excludedResourceTypes")) { const std::string m = map_type(t); if (!m.empty()) opts.push_back("~" + m); }
    const std::string dt = cond->Str("domainType");
    if (dt == "thirdParty") opts.push_back("third-party"); else if (dt == "firstParty") opts.push_back("~third-party");
    std::string dom;
    for (auto& d : cond->Strs("initiatorDomains")) dom += (dom.empty() ? "" : "|") + d;
    for (auto& d : cond->Strs("excludedInitiatorDomains")) dom += (dom.empty() ? "" : "|") + std::string("~") + d;
    if (!dom.empty()) opts.push_back("domain=" + dom);
    std::string line = (type == "allow" ? "@@" : "") + f;
    for (size_t i = 0; i < opts.size(); ++i) line += (i ? "," : "$") + opts[i];
    out += line + "\n";
    ++ok;
  }
  if (converted) *converted = ok;
  if (skipped) *skipped = no;
  return out;
}

std::string ExtensionId(const std::string& name, const std::string& path) {
  unsigned long long h = 1469598103934665603ull;
  for (unsigned char c : name + "|" + path) { h ^= c; h *= 1099511628211ull; }
  char b[24];
  std::snprintf(b, sizeof b, "%016llx", h);
  return b;
}

std::string WrapScript(const std::string& id, const std::string& name, const std::string& version, const std::string& src, bool sandbox) {
  // The shim is deliberately small: enough for the common content scripts, nothing that reaches the browser itself.
  return "(function(){try{var __id=" + JsStr(id) + ",__m={name:" + JsStr(name) + ",version:" + JsStr(version) + ",manifest_version:3};" +
         "var __S=localStorage;var __ls=function(k){return 'sps-ext:'+__id+':'+k};" +
         "var chrome={runtime:{id:__id,getManifest:function(){return __m},getURL:function(p){return 'sps-ext://'+__id+'/'+p},sendMessage:function(){},onMessage:{addListener:function(){}}}," +
         "storage:{local:{get:function(k,cb){var o={};try{(Array.isArray(k)?k:typeof k==='string'?[k]:Object.keys(k||{})).forEach(function(x){var v=__S.getItem(__ls(x));if(v!==null)o[x]=JSON.parse(v);else if(k&&!Array.isArray(k)&&typeof k==='object')o[x]=k[x]})}catch(e){}if(cb)cb(o);return Promise.resolve(o)}," +
         "set:function(o,cb){try{Object.keys(o).forEach(function(x){__S.setItem(__ls(x),JSON.stringify(o[x]))})}catch(e){}if(cb)cb();return Promise.resolve()}}}};var browser=chrome;chrome.storage.sync=chrome.storage.local;chrome.i18n={getMessage:function(k){return k},getUILanguage:function(){return navigator.language}};chrome.runtime.onInstalled={addListener:function(){}};\n" +
         (sandbox ? std::string("var __doc=new Proxy(document,{get:function(t,k){if(k==='cookie')return '';var v=t[k];return typeof v==='function'?v.bind(t):v},set:function(t,k,v){if(k==='cookie')return true;t[k]=v;return true}});\n"
                                "(function(localStorage,sessionStorage,indexedDB,cefQuery,__spsCmd,__spsPw,document){\n")
                  : std::string("(function(){\n")) +
         src + "\n}" + (sandbox ? ").call(window,undefined,undefined,undefined,undefined,undefined,undefined,__doc);" : ").call(window);") +
         "}catch(e){console.warn('SPS extension " + "'+" + JsStr(name) + "+':',e)}})();";
}
}  // namespace sps::ext
