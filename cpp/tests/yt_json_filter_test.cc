#include "yt_json_filter.h"

#include <cassert>
#include <iostream>
#include <string>

int main() {
  using namespace sps::yt;

  // Host and URL checks
  assert(IsYoutubeHost("www.youtube.com"));
  assert(IsYoutubeHost("m.youtube.com"));
  assert(IsYoutubeHost("music.youtube.com"));
  assert(IsYoutubeHost("youtube-nocookie.com"));
  assert(!IsYoutubeHost("notyoutube.com"));

  assert(IsYoutubeVideoChunkUrl("https://rr2---sn-4g5ednsy.googlevideo.com/videoplayback?id=abc"));
  assert(!IsYoutubeVideoChunkUrl("https://www.youtube.com/videoplayback"));

  assert(IsYoutubeAdApiUrl("https://www.youtube.com/youtubei/v1/player?key=AIzaSy123"));
  assert(IsYoutubeAdApiUrl("https://m.youtube.com/youtubei/v1/next?prettyPrint=false"));
  assert(IsYoutubeAdApiUrl("https://www.youtube.com/youtubei/v1/browse?key=1"));
  assert(IsYoutubeAdApiUrl("https://www.youtube.com/youtubei/v1/search?key=1"));
  assert(!IsYoutubeAdApiUrl("https://example.com/youtubei/v1/player"));

  std::string mime, body;
  assert(IsYoutubeAdStubUrl("https://static.doubleclick.net/instream/ad_status.js", &mime, &body));
  assert(mime.find("javascript") != std::string::npos);
  assert(body.find("google_ad_status=1") != std::string::npos);
  assert(IsYoutubeAdStubUrl("https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js", &mime, &body));
  assert(IsYoutubeAdStubUrl("https://www.youtube.com/youtubei/v1/player/ad_break?key=x", &mime, &body));
  assert(body == "{}");
  assert(IsYoutubeAdStubUrl("https://www.youtube.com/api/stats/ads?ns=yt", &mime, &body));
  assert(IsYoutubeAdStubUrl("https://www.youtube.com/get_midroll_info?v=123", &mime, &body));
  assert(!IsYoutubeAdStubUrl("https://www.youtube.com/watch?v=dQw4w9WgXcQ", &mime, &body));

  // JSON stripping: top-level ad keys
  size_t removed = 0;
  const std::string j1 =
      R"({"playabilityStatus":{"status":"OK"},"adPlacements":[{"a":1},{"b":"x\"y"}],"playerAds":[1,2,3],"adSlots":[{"slot":{}}],"adBreakHeartbeatParams":"Q0FB","streamingData":{"formats":[{"itag":18,"bitrate":500000}]}})";
  const std::string out1 = StripYoutubeAdJson(j1, &removed);
  assert(removed == 4);
  assert(out1.find("adPlacements") == std::string::npos);
  assert(out1.find("playerAds") == std::string::npos);
  assert(out1.find("adSlots") == std::string::npos);
  assert(out1.find("adBreakHeartbeatParams") == std::string::npos);
  assert(out1 == R"({"playabilityStatus":{"status":"OK"},"streamingData":{"formats":[{"itag":18,"bitrate":500000}]}})");

  // JSON stripping: nested inside playerResponse & arrays
  const std::string j2 = R"({"playerResponse":{"adSlots":[{"id":1}],"videoDetails":{"title":"Hello"}},"adPlacements":[]})";
  const std::string out2 = StripYoutubeAdJson(j2, &removed);
  assert(removed == 2);
  assert(out2 == R"({"playerResponse":{"videoDetails":{"title":"Hello"}}})");

  // JSON stripping: clean input untouched
  const std::string j3 = R"({"videoDetails":{"videoId":"abc123","title":"No Ads Here"}})";
  const std::string out3 = StripYoutubeAdJson(j3, &removed);
  assert(removed == 0);
  assert(out3 == j3);

  // JSON stripping: first key removed cleanly (no leading comma)
  const std::string j4 = R"({"adPlacements":[1,2],"ok":true})";
  const std::string out4 = StripYoutubeAdJson(j4, &removed);
  assert(removed == 1);
  assert(out4 == R"({"ok":true})");

  // JSON stripping: malformed JSON returned untouched
  const std::string j5 = R"({"adPlacements":[1,2)";
  const std::string out5 = StripYoutubeAdJson(j5, &removed);
  assert(removed == 0);
  assert(out5 == j5);

  std::cout << "yt_json_filter_test: ALL PASSED\n";
  return 0;
}
