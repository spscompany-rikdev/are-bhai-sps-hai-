// Zero-cost Windows WebView2 DRM fallback helper (uses Edge's pre-signed VMP/PlayReady runtime).
// Detects whether a URL belongs to a strict VMP streaming provider (Netflix, Disney+, Spotify, Prime Video).
#pragma once
#include <string>

namespace sps::drm {
inline bool NeedsVmpFallback(const std::string& url) {
  static const char* kProviders[] = {
    "netflix.com", "disneyplus.com", "spotify.com", "primevideo.com", "hulu.com", "max.com"
  };
  for (const char* host : kProviders) {
    if (url.find(host) != std::string::npos) return true;
  }
  return false;
}
}  // namespace sps::drm
