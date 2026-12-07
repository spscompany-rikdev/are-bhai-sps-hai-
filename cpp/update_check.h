// Fetches SPS_UPDATE.txt (https only) and lets the Rust core verify the Ed25519 signature. Nothing else is sent.
#pragma once
#include <functional>
#include <string>

namespace sps {
// Calls done(json) on the UI thread: the Rust verdict ({"ok":true,...} or {"ok":false,"error":...}).
void CheckForUpdates(const std::string& feed_url, const std::string& current_version, std::function<void(const std::string&)> done);
// Generic https GET (filter lists). done(ok, body) runs on the UI thread. max_bytes caps the download.
void FetchText(const std::string& url, size_t max_bytes, std::function<void(bool ok, const std::string& body)> done);
}  // namespace sps
