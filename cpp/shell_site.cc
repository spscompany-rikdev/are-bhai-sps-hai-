// Page tools of the shell: all images of a page, SPS Lens (visual search), site information (connection, certificate, checks) and
// the browser-side Save of an image. Everything here is started by the browser UI or by the sps://images page; web pages cannot call it.
#include <algorithm>
#include <chrono>
#include <set>

#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_ssl_info.h"
#include "include/cef_task.h"
#include "include/cef_x509_certificate.h"
#include "include/wrapper/cef_closure_task.h"
#include "pages.h"
#include "shell.h"

namespace sps {
namespace {
std::string StrOf(CefRefPtr<CefDictionaryValue> d, const char* k) { return d && d->HasKey(k) && d->GetType(k) == VTYPE_STRING ? d->GetString(k).ToString() : ""; }
bool WebUrl(const std::string& u) { return u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0; }
std::string Scheme(const std::string& u) { const size_t p = u.find("://"); return p == std::string::npos ? "" : u.substr(0, p); }
std::string HostPart(const std::string& u) {
  const size_t a = u.find("://");
  if (a == std::string::npos) return "";
  const size_t b = u.find_first_of("/?#", a + 3);
  std::string h = u.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
  const size_t at = h.rfind('@');
  if (at != std::string::npos) h = h.substr(at + 1);
  const size_t c = h.rfind(':');
  if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c);
  return h;
}
std::string UrlEnc(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string o;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o.push_back(static_cast<char>(c));
    else { o.push_back('%'); o.push_back(hex[c >> 4]); o.push_back(hex[c & 15]); }
  }
  return o;
}
long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
// The value of a Runtime.evaluate answer when it is a string ("" when it is not).
std::string EvalString(const std::string& cdp_json) {
  CefRefPtr<CefValue> v = CefParseJSON(cdp_json, JSON_PARSER_RFC);
  if (!v || v->GetType() != VTYPE_DICTIONARY || !v->GetDictionary()->HasKey("result") || v->GetDictionary()->GetType("result") != VTYPE_DICTIONARY) return "";
  CefRefPtr<CefDictionaryValue> r = v->GetDictionary()->GetDictionary("result");
  return r->HasKey("value") && r->GetType("value") == VTYPE_STRING ? r->GetString("value").ToString() : "";
}
const char* SslName(cef_ssl_version_t v) {
  switch (v) {
    case SSL_CONNECTION_VERSION_SSL2: return "SSL 2.0";
    case SSL_CONNECTION_VERSION_SSL3: return "SSL 3.0";
    case SSL_CONNECTION_VERSION_TLS1: return "TLS 1.0";
    case SSL_CONNECTION_VERSION_TLS1_1: return "TLS 1.1";
    case SSL_CONNECTION_VERSION_TLS1_2: return "TLS 1.2";
    case SSL_CONNECTION_VERSION_TLS1_3: return "TLS 1.3";
    default: return "unknown";
  }
}
// Collects every picture a page shows: <img>, video posters, CSS backgrounds and inline SVG images. Runs inside the page.
const char* kCollectImages =
    "(function(){var seen={},out=[];"
    "function add(u,w,h,k){if(!u||seen[u])return;if(u.indexOf('data:')===0){if(u.length>40000||u.indexOf('data:image')!==0)return}"
    "else if(!/^https?:/i.test(u))return;seen[u]=1;out.push({u:u,w:w|0,h:h|0,k:k})}"
    "document.querySelectorAll('img').forEach(function(i){add(i.currentSrc||i.src,i.naturalWidth,i.naturalHeight,'image')});"
    "document.querySelectorAll('video[poster]').forEach(function(v){add(v.poster,v.videoWidth,v.videoHeight,'video poster')});"
    "document.querySelectorAll('link[rel~=icon],link[rel=apple-touch-icon]').forEach(function(l){add(l.href,0,0,'icon')});"
    "var all=document.querySelectorAll('body *'),n=Math.min(all.length,6000);"
    "for(var i=0;i<n;i++){var e=all[i],b;try{b=getComputedStyle(e).backgroundImage}catch(x){continue}"
    "if(b&&b!=='none'){var re=/url\\(\"?'?([^\"')]+)\"?'?\\)/g,m;while((m=re.exec(b))){try{add(new URL(m[1],location.href).href,e.clientWidth,e.clientHeight,'background')}catch(x){}}}}"
    "return JSON.stringify({page:location.href,title:document.title,images:out.slice(0,500)})})()";
}  // namespace

bool Shell::HandleSiteCommand(const std::string& cmd, CefRefPtr<CefDictionaryValue> m, CefRefPtr<CefMessageRouterBrowserSide::Callback> cb, bool from_chrome) {
  auto ok = [&](const std::string& j) { cb->Success(j); return true; };
  // ---- all images of a page: the browser UI opens sps://images for the tab in front; the page then asks for the list
  if (cmd == "imagesOpen") {
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    if (!t || !t->internal.empty() || !WebUrl(t->url)) { Notice("Open a web page first", "View all images works on normal web pages.", true); return ok("{}"); }
    images_src_ = t->id;
    OpenTab("sps://images", true, t->priv);
    return ok("{}");
  }
  if (cmd == "imagesCollect") {
    Tab* t = ById(images_src_);
    if (!t || !t->view || t->sleeping) return ok("{\"error\":\"The page is no longer open. Close this tab and use View all images again.\"}");
    Evaluate(t, kCollectImages, [cb](bool good, const std::string& json) {
      const std::string s = good ? EvalString(json) : "";
      cb->Success(s.empty() ? "{\"error\":\"Could not read the images of this page.\"}" : s);
    });
    return true;
  }
  if (cmd == "imageSave") {
    const std::string url = StrOf(m, "url");
    Tab* t = ById(images_src_);
    if (!WebUrl(url) || !t || !t->view) return ok("{\"ok\":false}");
    if (auto b = t->view->GetBrowser()) b->GetHost()->StartDownload(url);   // normal download rules apply (location, scan, ask)
    return ok("{\"ok\":true}");
  }
  // ---- SPS Lens
  if (cmd == "lensImage") {
    const std::string url = StrOf(m, "url");
    if (!WebUrl(url)) return ok("{\"ok\":false}");
    Tab* src = ById(images_src_);
    OpenTab("https://lens.google.com/uploadbyurl?hl=en&ep=ccm&re=df&s=4&st=" + std::to_string(NowMs()) + "&url=" + UrlEnc(url), true, src && src->priv);
    return ok("{\"ok\":true}");
  }
  if (cmd == "lensPage") {
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    if (!t || !t->view || !t->internal.empty() || !WebUrl(t->url)) { Notice("Open a web page first", "SPS Lens searches with a picture of the page you see.", true); return ok("{}"); }
    const bool priv = t->priv;
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    p->SetString("format", "jpeg");
    p->SetInt("quality", 80);
    DevCall(t, "Page.captureScreenshot", p, [this, priv](bool good, const std::string& json) {
      CefRefPtr<CefValue> r = good ? CefParseJSON(json, JSON_PARSER_RFC) : nullptr;
      if (!r || r->GetType() != VTYPE_DICTIONARY || !r->GetDictionary()->HasKey("data")) { Notice("Could not capture the page", "", true); return; }
      lens_pending_b64_ = r->GetDictionary()->GetString("data").ToString();
      lens_tab_ = OpenTab("https://lens.google.com/", true, priv);
      lens_tries_ = 0;
      CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->LensSubmit(); }, CefRefPtr<Shell>(this)), 1500);
    });
    return ok("{}");
  }
  // ---- site information for the tab in front
  if (cmd == "siteInfo") {
    if (!from_chrome) return false;
    Tab* t = ById(active_);
    CefRefPtr<CefDictionaryValue> o = CefDictionaryValue::Create();
    if (!t) return ok("{}");
    const std::string url = t->url, host = HostPart(url);
    o->SetString("url", t->priv ? "" : url);
    o->SetString("host", host);
    o->SetString("scheme", Scheme(url));
    o->SetBool("internal", !t->internal.empty() || !WebUrl(url));
    o->SetBool("priv", t->priv);
    o->SetInt("blocked", t->blocked);
    o->SetBool("hsts", !host.empty() && HstsKnown(host));
    o->SetBool("blocker", !host.empty() && AdBlockEnabledFor(host));
    o->SetBool("upgraded", !t->upgraded_from.empty());
    o->SetString("check", t->check.first_line);
    o->SetString("level", t->check.level == Level::kHigh ? "high" : t->check.level == Level::kMedium ? "medium" : t->check.level == Level::kOk ? "ok" : "none");
    o->SetBool("financial", t->check.financial);
    bool secure = false;
    if (t->view) if (auto b = t->view->GetBrowser()) {
      if (CefRefPtr<CefNavigationEntry> e = b->GetHost()->GetVisibleNavigationEntry()) if (CefRefPtr<CefSSLStatus> ssl = e->GetSSLStatus()) {
        secure = ssl->IsSecureConnection();
        o->SetString("tls", SslName(ssl->GetSSLVersion()));
        o->SetBool("certError", ssl->GetCertStatus() != CERT_STATUS_NONE && (ssl->GetCertStatus() & 0x7fff) != 0);
        if (CefRefPtr<CefX509Certificate> c = ssl->GetX509Certificate()) {
          if (c->GetSubject()) o->SetString("subject", c->GetSubject()->GetDisplayName());
          if (c->GetIssuer()) o->SetString("issuer", c->GetIssuer()->GetDisplayName());
        }
      }
    }
    o->SetBool("secure", secure);
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetDictionary(o);
    return ok(CefWriteJSON(v, JSON_WRITER_DEFAULT).ToString());
  }
  return false;
}

// Posts the captured picture to Google Lens from inside the Lens page itself (same origin), like its own upload button does.
void Shell::LensSubmit() {
  Tab* t = ById(lens_tab_);
  if (!t || lens_pending_b64_.empty()) { lens_pending_b64_.clear(); return; }
  if (t->loading || t->url.rfind("https://lens.google.com", 0) != 0) {
    if (++lens_tries_ < 12) CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { s->LensSubmit(); }, CefRefPtr<Shell>(this)), 1000);
    else { lens_pending_b64_.clear(); Notice("Google Lens did not load", "Check your connection and try again.", true); }
    return;
  }
  const std::string js =
      "(function(){try{var b=atob('" + lens_pending_b64_ + "'),a=new Uint8Array(b.length);for(var i=0;i<b.length;i++)a[i]=b.charCodeAt(i);"
      "var f=document.createElement('form');f.method='POST';f.enctype='multipart/form-data';f.action='https://lens.google.com/v3/upload?hl=en&ep=ccm&s=&st='+Date.now();"
      "var inp=document.createElement('input');inp.type='file';inp.name='encoded_image';var dt=new DataTransfer();dt.items.add(new File([a],'page.jpg',{type:'image/jpeg'}));inp.files=dt.files;f.appendChild(inp);"
      "document.body.appendChild(f);f.submit();return 'sent'}catch(e){return 'failed'}})()";
  lens_pending_b64_.clear();
  Evaluate(t, js, [this](bool good, const std::string& json) {
    if (!good || EvalString(json) != "sent") Notice("Could not send the picture to Google Lens", "", true);
  });
}
}  // namespace sps
