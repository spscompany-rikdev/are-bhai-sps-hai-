#include "update_check.h"

#include "include/cef_urlrequest.h"
#include "safety.h"

namespace sps {
namespace {
class Fetch : public CefURLRequestClient {
 public:
  Fetch(std::string cur, std::function<void(const std::string&)> done) : cur_(std::move(cur)), done_(std::move(done)) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    if (r->GetRequestStatus() == UR_SUCCESS && r->GetResponse() && r->GetResponse()->GetStatus() == 200) done_(UpdateCheckJson(body_, cur_));
    else done_("{\"ok\":false,\"error\":\"could not reach the update server\"}");
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest>, const void* data, size_t n) override {
    if (body_.size() + n <= 256 * 1024) body_.append(static_cast<const char*>(data), n);  // notices are tiny; cap the size
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  std::string cur_, body_;
  std::function<void(const std::string&)> done_;
  IMPLEMENT_REFCOUNTING(Fetch);
};
}  // namespace

void CheckForUpdates(const std::string& feed_url, const std::string& cur, std::function<void(const std::string&)> done) {
  if (feed_url.rfind("https://", 0) != 0) { done("{\"ok\":false,\"error\":\"feed must be https\"}"); return; }
  CefRefPtr<CefRequest> req = CefRequest::Create();
  req->SetURL(feed_url);
  req->SetMethod("GET");
  req->SetFlags(UR_FLAG_SKIP_CACHE);
  CefURLRequest::Create(req, new Fetch(cur, std::move(done)), nullptr);
}

namespace {
class TextFetch : public CefURLRequestClient {
 public:
  TextFetch(size_t max, std::function<void(bool, const std::string&)> done) : max_(max), done_(std::move(done)) {}
  void OnRequestComplete(CefRefPtr<CefURLRequest> r) override {
    const bool ok = r->GetRequestStatus() == UR_SUCCESS && r->GetResponse() && r->GetResponse()->GetStatus() == 200 && !too_big_;
    done_(ok, ok ? body_ : std::string());
  }
  void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
  void OnDownloadData(CefRefPtr<CefURLRequest>, const void* d, size_t n) override {
    if (body_.size() + n > max_) { too_big_ = true; return; }
    body_.append(static_cast<const char*>(d), n);
  }
  bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override { return false; }
 private:
  size_t max_;
  bool too_big_ = false;
  std::string body_;
  std::function<void(bool, const std::string&)> done_;
  IMPLEMENT_REFCOUNTING(TextFetch);
};
}  // namespace

void FetchText(const std::string& url, size_t max_bytes, std::function<void(bool, const std::string&)> done) {
  if (url.rfind("https://", 0) != 0) { done(false, ""); return; }
  CefRefPtr<CefRequest> req = CefRequest::Create();
  req->SetURL(url);
  req->SetMethod("GET");
  req->SetFlags(UR_FLAG_SKIP_CACHE);
  req->SetHeaderByName("Accept", "application/json,text/plain,*/*", true);
  CefURLRequest::Create(req, new TextFetch(max_bytes, std::move(done)), nullptr);
}
}  // namespace sps
