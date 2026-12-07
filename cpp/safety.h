// Thin C++ wrapper around the Rust safety core. No CEF dependency, so it is unit-tested without CEF.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sps {

enum class Level { kNone, kOk, kMedium, kHigh };
enum class Verdict { kAllow, kWarn, kBlock };

struct PageCheck {
  Level level = Level::kNone;
  bool financial = false;
  std::string host, registrable;
  std::string lines_html;  // <li>..</li> items, already HTML-escaped
  std::string first_line;  // plain text, for tooltips
};
struct DownloadCheck { Verdict verdict = Verdict::kAllow; std::string reason; };

PageCheck CheckPage(const std::string& url);
DownloadCheck CheckDownload(const std::string& file_name);
struct ScanResult { std::vector<std::string> threats, warnings; };
// Built-in content scan (Rust). head = first bytes of the file, tail = last bytes (archive directory).
ScanResult ScanContent(const std::string& file_name, const std::string& head, const std::string& tail, bool deep, bool archives);
std::string SafetyVersion();
// Raw JSON from the Rust core (embedded as-is into messages for the UI).
std::string PageCheckJson(const std::string& url);
std::string AuditJson(const std::string& key_value_list);
std::string UpdateCheckJson(const std::string& notice_text, const std::string& current_version);  // verifies the Ed25519 signature in Rust
// ---- vault lock / key / PIN (Rust). `now` = monotonic seconds. Answers are JSON; "" means the Rust call failed.
std::string VLockLoad(const std::string& record, uint64_t now);
std::string VLockStatus(uint64_t now);
std::string VLockVerify(const std::string& password, uint64_t now);
std::string VLockSet(const std::string& password, uint64_t now);
std::string VLockRemove(const std::string& password, uint64_t now);
void VLockLock();
std::string VLockCodeNew(uint64_t now);       // contains the code: for the notification only
void VLockCodeCancel();
std::string VLockCodeCheck(const std::string& code, uint64_t now);
std::string VKeyNew();                         // base64 of 32 random bytes, "" on failure
std::string VKeyFileParse(const std::string& text);                           // {"kind","payload"} or ""
std::string VKeyFileMake(const std::string& kind, const std::string& payload_b64);
std::string VSeal(const std::string& key_b64, const std::string& plain);      // "" on failure
bool VOpen(const std::string& key_b64, const std::string& token, std::string* plain);
std::string PinMake(const std::string& pin);   // "" unless 4..12 characters
bool PinCheck(const std::string& stored, const std::string& pin);
std::string PinChange(const std::string& stored, const std::string& current, const std::string& new_pin);
// ---- SPS VPN (Rust). Plain fields in, JSON out ("" = the Rust call failed).
struct VpnFields { std::string kind, name, host, port, user, password, conf; };
void VpnConfigure(const std::string& work_dir, const std::vector<std::string>& helper_dirs, bool enabled, bool kill_switch, bool block_until_connected);
int VpnGatewayPort();
std::string VpnCheckServer(const VpnFields& f);                  // contains secrets: keep inside the browser process
std::string VpnConnect(const std::string& id, const VpnFields& f);
void VpnDisconnect();
std::string VpnStatus();
void VpnQueueClear();
std::string VpnQueueAdd(const std::string& id, const VpnFields& f, uint64_t last_ms);
std::string VpnAuto();
std::string VpnTestAll();
std::string VpnFetch(const std::string& helper_name);
void VpnShutdown();
std::string SupportFormJson(const std::string& candidate);  // {"form":..,"embed":..}; only Google Forms links pass (Rust)
std::string RecommendedSettings();  // "key=1;key2=0"
std::string JsonEscape(const std::string& s);
// Blocker (Rust). kind = "ads" or "threat".
int BlockerLoad(const std::string& kind, const std::string& text);
void BlockerClear(const std::string& kind);
int BlockerLoadBuiltin();
int BlockerCount(const std::string& kind);
bool ShouldBlock(const std::string& request_url, const std::string& top_host);
bool IsThreatUrl(const std::string& url);
// Request policies (Rust policy.rs).
bool XssSuspect(const std::string& url);
bool SameSite(const std::string& host_a, const std::string& host_b);
std::string HstsParse(const std::string& header_value);   // "max-age|sub" or ""
// Password checkup, strength and generator (Rust pwcheck.rs).
std::string PwStrength(const std::string& pw);
std::string PwLocalIssues(const std::string& entries);
std::string PwRangePrefix(const std::string& pw);
long long PwRangeCount(const std::string& body, const std::string& pw);
std::string PwLeakedIssue(const std::string& id, const std::string& site, const std::string& user, long long count);
std::string PwGenerate(int mode, int length, unsigned flags, const std::string& sep);
// Safe video player (Rust safeplayer.rs). BlockerLoad("adult", hosts file text) adds the downloaded adult list.
bool SafeIsAdult(const std::string& host);
std::string SafeSearchRedirect(const std::string& url);   // "" = nothing to change
bool SafeIsYoutube(const std::string& host);
// Vault crypto (Rust). Returns false on wrong password / damaged data.
bool VaultEncrypt(const std::string& master, const std::string& plain, std::string* blob);
bool VaultDecrypt(const std::string& master, const std::string& blob, std::string* plain);  // returns a quoted JSON string
std::string HtmlEscape(const std::string& s);

// ---- strict filter engine (Rust) ----
enum FilterType : unsigned { kTScript = 1, kTImage = 2, kTStylesheet = 4, kTXhr = 8, kTSubdoc = 16, kTMedia = 32, kTFont = 64, kTWebsocket = 128, kTPing = 256, kTObject = 512, kTOther = 1024, kTDocument = 2048 };
int FilterLoad(const std::string& text);
void FilterClear();
int FilterLoadBuiltin();
int FilterCount();
bool FilterShouldBlock(const std::string& url, const std::string& source_host, unsigned type_mask, int third = -1);
std::string CosmeticCss(const std::string& host);
// ---- lockdown (Rust) ----
void LockdownSet(bool active, bool whitelist_only, bool force_https, const std::string& whitelist, const std::string& block);
enum class LockAction { kAllow = 0, kUpgrade = 1, kBlock = 2 };
LockAction LockdownCheck(const std::string& url, bool main_frame);
std::string LockdownJson(const std::string& url, bool main_frame);
// ---- WireGuard (Rust) ----
std::string WgCheckJson(const std::string& conf);
bool WgRender(const std::string& conf, bool kill_switch, const std::string& os, std::string* out);
std::string WgCommandJson(const std::string& action, const std::string& os, const std::string& conf_path, const std::string& exe);
// ---- sandbox policy (Rust) ----
std::string SandboxLevelJson(const std::string& level);
bool SandboxAskAbout(const std::string& os, const std::string& browser_dir, const std::string& data_dir, const std::string& home, const std::string& path, int write, bool fresh);
std::string SandboxScrubEnvJson(const std::string& pairs);
std::string SandboxBwrapJson(const std::string& spec);
std::string SandboxSeccompHex(int level, const std::string& arch);
std::string SandboxMacProfile(const std::string& home, const std::string& data_dir, const std::string& downloads_dir);

// Minimal extraction helpers for the flat JSON produced by the Rust core (kept tiny on purpose).
std::string JsonString(const std::string& json, const std::string& key);
bool JsonBool(const std::string& json, const std::string& key);
}  // namespace sps
