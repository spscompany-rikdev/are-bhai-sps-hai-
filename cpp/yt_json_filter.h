// Native YouTube ad-payload filter and anti-adblock URL helpers for CEF.
// Header-only, no CEF dependency, no C++ exceptions (-fno-exceptions safe).
#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace sps::yt {

inline std::string Lower(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
  return out;
}

inline std::string HostOfUrl(const std::string& url) {
  const size_t scheme = url.find("://");
  const size_t start = scheme == std::string::npos ? 0 : scheme + 3;
  size_t end = url.find_first_of("/?#", start);
  if (end == std::string::npos) end = url.size();
  std::string host = url.substr(start, end - start);
  const size_t at = host.rfind('@');
  if (at != std::string::npos) host = host.substr(at + 1);
  if (!host.empty() && host[0] == '[') {
    const size_t rb = host.find(']');
    if (rb != std::string::npos) return Lower(host.substr(0, rb + 1));
  }
  const size_t colon = host.rfind(':');
  if (colon != std::string::npos) host = host.substr(0, colon);
  return Lower(host);
}

inline bool HostMatches(const std::string& host, const char* domain) {
  const std::string h = Lower(host);
  const std::string d(domain);
  if (h == d) return true;
  if (h.size() > d.size() && h.compare(h.size() - d.size(), d.size(), d) == 0 && h[h.size() - d.size() - 1] == '.') {
    return true;
  }
  return false;
}

inline bool IsYoutubeHost(const std::string& host) {
  return HostMatches(host, "youtube.com") || HostMatches(host, "youtube-nocookie.com") || HostMatches(host, "youtu.be");
}

// Core video/audio chunk URLs must always pass through so playback never stalls.
inline bool IsYoutubeVideoChunkUrl(const std::string& url) {
  const std::string host = HostOfUrl(url);
  if (!HostMatches(host, "googlevideo.com")) return false;
  const std::string low = Lower(url);
  return low.find("/videoplayback") != std::string::npos;
}

// YouTube JSON API endpoints that embed ad metadata directly in responses.
inline bool IsYoutubeAdApiUrl(const std::string& url) {
  const std::string host = HostOfUrl(url);
  if (!HostMatches(host, "youtube.com") && !HostMatches(host, "youtube-nocookie.com")) return false;
  const std::string low = Lower(url);
  return low.find("/youtubei/v1/player") != std::string::npos ||
         low.find("/youtubei/v1/next") != std::string::npos ||
         low.find("/youtubei/v1/browse") != std::string::npos ||
         low.find("/youtubei/v1/search") != std::string::npos ||
         low.find("/youtubei/v1/reel/reel_item_watch") != std::string::npos ||
         low.find("/youtubei/v1/get_watch") != std::string::npos;
}

// Ad-detection bait / status endpoints: returning a clean 200 OK stub instead
// of RV_CANCEL avoids triggering YouTube's script onerror anti-adblock check.
inline bool IsYoutubeAdStubUrl(const std::string& url, std::string* out_mime, std::string* out_body) {
  const std::string host = HostOfUrl(url);
  const std::string low = Lower(url);

  // Google ad-status / adsbygoogle probes: spoof successful load with safe no-op JS.
  if ((HostMatches(host, "doubleclick.net") && low.find("/instream/ad_status.js") != std::string::npos) ||
      (HostMatches(host, "googlesyndication.com") && low.find("/pagead/js/adsbygoogle.js") != std::string::npos) ||
      (HostMatches(host, "googleadservices.com") && low.find("/pagead/conversion") != std::string::npos)) {
    if (out_mime) *out_mime = "application/javascript; charset=utf-8";
    if (out_body) *out_body = "window.google_ad_status=1;window.canRunAds=true;";
    return true;
  }

  // First-party YouTube ad-break / midroll / stats endpoints.
  if (HostMatches(host, "youtube.com") || HostMatches(host, "youtube-nocookie.com")) {
    if (low.find("/youtubei/v1/player/ad_break") != std::string::npos) {
      if (out_mime) *out_mime = "application/json; charset=utf-8";
      if (out_body) *out_body = "{}";
      return true;
    }
    if (low.find("/get_midroll_info") != std::string::npos ||
        low.find("/api/stats/ads") != std::string::npos ||
        low.find("/pagead/") != std::string::npos ||
        low.find("/ptracking") != std::string::npos) {
      if (out_mime) *out_mime = "text/plain; charset=utf-8";
      if (out_body) *out_body = "";
      return true;
    }
  }
  return false;
}

namespace detail {

inline bool IsAdKey(const std::string& key) {
  return key == "adPlacements" ||
         key == "playerAds" ||
         key == "adSlots" ||
         key == "adBreakHeartbeatParams" ||
         key == "adBreakParams" ||
         key == "adLayoutLoggingData";
}

class JsonStripper {
 public:
  explicit JsonStripper(const std::string& in) : in_(in) {}

  bool Run(std::string* out) {
    out_.clear();
    out_.reserve(in_.size());
    SkipWs();
    if (i_ >= in_.size() || (in_[i_] != '{' && in_[i_] != '[')) return false;
    if (!CopyValue(0, true)) return false;
    SkipWs();
    if (i_ != in_.size()) return false;
    *out = std::move(out_);
    return true;
  }

  size_t RemovedCount() const { return removed_; }

 private:
  static constexpr int kMaxDepth = 128;

  void SkipWs() {
    while (i_ < in_.size() &&
           (in_[i_] == ' ' || in_[i_] == '\t' || in_[i_] == '\r' || in_[i_] == '\n')) {
      ++i_;
    }
  }

  void CopyWs(bool emit) {
    const size_t start = i_;
    SkipWs();
    if (emit && i_ > start) out_.append(in_, start, i_ - start);
  }

  bool ParseString(std::string* key_out, bool emit) {
    if (i_ >= in_.size() || in_[i_] != '"') return false;
    const size_t start = i_;
    ++i_;
    if (key_out) key_out->clear();
    while (i_ < in_.size()) {
      const char c = in_[i_++];
      if (c == '"') {
        if (emit) out_.append(in_, start, i_ - start);
        return true;
      }
      if (c == '\\') {
        if (i_ >= in_.size()) return false;
        const char esc = in_[i_++];
        if (key_out) key_out->push_back(esc);
      } else if (static_cast<unsigned char>(c) < 0x20) {
        return false;
      } else {
        if (key_out) key_out->push_back(c);
      }
    }
    return false;
  }

  bool CopyObject(int depth, bool emit) {
    if (depth > kMaxDepth || i_ >= in_.size() || in_[i_] != '{') return false;
    ++i_;
    if (emit) out_.push_back('{');
    CopyWs(emit);
    if (i_ < in_.size() && in_[i_] == '}') {
      ++i_;
      if (emit) out_.push_back('}');
      return true;
    }

    bool emitted_any = false;
    std::string key;
    while (i_ < in_.size()) {
      SkipWs();
      const size_t key_start = i_;
      if (!ParseString(&key, false)) return false;
      const size_t key_end = i_;
      SkipWs();
      if (i_ >= in_.size() || in_[i_] != ':') return false;
      ++i_;  // consume ':'
      SkipWs();

      const bool drop = IsAdKey(key);
      if (drop) {
        ++removed_;
        if (!CopyValue(depth + 1, false)) return false;
      } else {
        if (emit) {
          if (emitted_any) out_.push_back(',');
          out_.append(in_, key_start, key_end - key_start);
          out_.push_back(':');
          emitted_any = true;
        }
        if (!CopyValue(depth + 1, emit)) return false;
      }

      SkipWs();
      if (i_ >= in_.size()) return false;
      if (in_[i_] == ',') {
        ++i_;
        continue;
      }
      if (in_[i_] == '}') {
        ++i_;
        if (emit) out_.push_back('}');
        return true;
      }
      return false;
    }
    return false;
  }

  bool CopyArray(int depth, bool emit) {
    if (depth > kMaxDepth || i_ >= in_.size() || in_[i_] != '[') return false;
    ++i_;
    if (emit) out_.push_back('[');
    CopyWs(emit);
    if (i_ < in_.size() && in_[i_] == ']') {
      ++i_;
      if (emit) out_.push_back(']');
      return true;
    }

    bool first = true;
    while (i_ < in_.size()) {
      SkipWs();
      if (emit && !first) out_.push_back(',');
      first = false;
      if (!CopyValue(depth + 1, emit)) return false;
      SkipWs();
      if (i_ >= in_.size()) return false;
      if (in_[i_] == ',') {
        ++i_;
        continue;
      }
      if (in_[i_] == ']') {
        ++i_;
        if (emit) out_.push_back(']');
        return true;
      }
      return false;
    }
    return false;
  }

  bool CopyPrimitive(bool emit) {
    const size_t start = i_;
    if (in_.compare(i_, 4, "true") == 0) {
      i_ += 4;
    } else if (in_.compare(i_, 5, "false") == 0) {
      i_ += 5;
    } else if (in_.compare(i_, 4, "null") == 0) {
      i_ += 4;
    } else {
      // JSON number
      if (in_[i_] == '-') ++i_;
      if (i_ >= in_.size()) return false;
      if (in_[i_] == '0') {
        ++i_;
      } else if (in_[i_] >= '1' && in_[i_] <= '9') {
        while (i_ < in_.size() && in_[i_] >= '0' && in_[i_] <= '9') ++i_;
      } else {
        return false;
      }
      if (i_ < in_.size() && in_[i_] == '.') {
        ++i_;
        if (i_ >= in_.size() || in_[i_] < '0' || in_[i_] > '9') return false;
        while (i_ < in_.size() && in_[i_] >= '0' && in_[i_] <= '9') ++i_;
      }
      if (i_ < in_.size() && (in_[i_] == 'e' || in_[i_] == 'E')) {
        ++i_;
        if (i_ < in_.size() && (in_[i_] == '+' || in_[i_] == '-')) ++i_;
        if (i_ >= in_.size() || in_[i_] < '0' || in_[i_] > '9') return false;
        while (i_ < in_.size() && in_[i_] >= '0' && in_[i_] <= '9') ++i_;
      }
    }
    if (emit) out_.append(in_, start, i_ - start);
    return true;
  }

  bool CopyValue(int depth, bool emit) {
    if (depth > kMaxDepth || i_ >= in_.size()) return false;
    const char c = in_[i_];
    if (c == '{') return CopyObject(depth, emit);
    if (c == '[') return CopyArray(depth, emit);
    if (c == '"') return ParseString(nullptr, emit);
    return CopyPrimitive(emit);
  }

  const std::string& in_;
  size_t i_ = 0;
  size_t removed_ = 0;
  std::string out_;
};

}  // namespace detail

// Strips ad keys from a YouTube JSON payload. Returns original input unchanged
// if no ad keys are present or if the payload is not valid JSON.
inline std::string StripYoutubeAdJson(const std::string& json_in, size_t* removed_count = nullptr) {
  if (json_in.find("\"adPlacements\"") == std::string::npos &&
      json_in.find("\"playerAds\"") == std::string::npos &&
      json_in.find("\"adSlots\"") == std::string::npos &&
      json_in.find("\"adBreakHeartbeatParams\"") == std::string::npos &&
      json_in.find("\"adBreakParams\"") == std::string::npos &&
      json_in.find("\"adLayoutLoggingData\"") == std::string::npos) {
    if (removed_count) *removed_count = 0;
    return json_in;
  }
  detail::JsonStripper stripper(json_in);
  std::string out;
  if (!stripper.Run(&out)) {
    if (removed_count) *removed_count = 0;
    return json_in;
  }
  if (removed_count) *removed_count = stripper.RemovedCount();
  return out;
}

}  // namespace sps::yt
