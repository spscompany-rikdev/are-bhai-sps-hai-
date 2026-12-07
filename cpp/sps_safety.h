/* C interface of the Rust safety core (rust/sps_safety). All returned strings must be freed with sps_string_free. */
#ifndef SPS_SAFETY_H_
#define SPS_SAFETY_H_
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
char* sps_page_check_json(const char* url);       /* {"level":"ok|medium|high|none","financial":bool,"host":..,"registrable":..,"lines":[..]} */
char* sps_download_check_json(const char* name);  /* {"verdict":"allow|warn|block","reason":".."} */
char* sps_audit_json(const char* key_value_list); /* "key=1;key2=0" -> {"score":N,"weak":[{"key":..,"why":..}]} */
char* sps_recommended_settings(void);             /* "key=1;key2=0;..." */
char* sps_sha256_file(const char* path);   /* lower-case hex SHA-256 of the file, or NULL when unreadable */
char* sps_apply_update(const char* new_dir, const char* app_dir);   /* {"ok":true,"result":{"copied":N,"skipped":N,"removed":N,"failed":[..]}} or {"ok":false,"error":".."} */
char* sps_verify_manifest(const char* dir, const char* manifest_text);   /* {"total":N,"missing_count":N,"changed_count":N,"missing":[..],"changed":[..]} for lines "<sha256>  <size>  <relative path>" */
char* sps_update_check_json(const char* notice_text, const char* current_version); /* {"ok":true,"version":..,"url":..,"sha256":..,"size":N,"mandatory":bool,"notes":..} or {"ok":false,"error":..} */
char* sps_support_form_json(const char* candidate);          /* {"form":"<allowed Google Forms link or empty>","embed":"<frameable viewform link or empty>"} */
/* ---- vault lock: one session per process. `now` = monotonic seconds chosen by the caller. All answers are JSON (free with sps_string_free). ---- */
char* sps_vlock_load(const char* record, uint64_t now);          /* {"set","unlocked","wait","codeWait","damaged"}; "" = no lock; a damaged record stays LOCKED */
char* sps_vlock_status(uint64_t now);
char* sps_vlock_verify(const char* password, uint64_t now);      /* {"ok","result":"ok|wrong|wait","wait"} */
char* sps_vlock_set(const char* password, uint64_t now);         /* {"ok":true,"record":"..."} | {"ok":false,"error":"too_short|too_long|locked|needs_code|internal"}; needs a verified code */
char* sps_vlock_remove(const char* password, uint64_t now);      /* {"ok"} | {"ok":false,"error":"not_allowed|wrong|wait","wait"} */
void  sps_vlock_lock(void);
char* sps_vlock_code_new(uint64_t now);                          /* {"ok":true,"code":"123456"} for the notification ONLY, never forward it to a page | {"ok":false,"wait"} */
void  sps_vlock_code_cancel(void);                               /* the code could not be shown: void it */
char* sps_vlock_code_check(const char* code, uint64_t now);      /* {"ok","result":"ok|wrong|expired|locked"} */
/* ---- vault data key and sealed passwords: NULL on failure ---- */
char* sps_vkey_new(void);                                        /* base64 of 32 random bytes */
char* sps_vkey_file_parse(const char* text);                     /* {"kind":"DPAPI1|RAW1","payload":"<base64>"} */
char* sps_vkey_file_make(const char* kind, const char* payload_b64);
char* sps_vseal(const char* key_b64, const char* plaintext);
char* sps_vopen(const char* key_b64, const char* token);
/* ---- safe video player PIN ---- */
char* sps_pin_make(const char* pin);                             /* NULL unless 4..12 characters */
int   sps_pin_check(const char* stored, const char* pin);        /* 1 = match */
char* sps_pin_change(const char* stored, const char* current, const char* new_pin);  /* {"ok":true,"value":"..."} | {"ok":false,"error":"wrong_current|bad_length|internal"} */
/* ---- SPS VPN for the browser: local SOCKS5 gateway + WireGuard (wireproxy) / Tor / proxy upstreams. Plain arguments; answers are JSON. ---- */
void  sps_vpn_configure(const char* work_dir, const char* helper_dirs_newline_separated, int enabled, int kill_switch, int block_until_connected);
int   sps_vpn_gateway_port(void);                                /* starts the gateway when needed; 0 = could not start */
char* sps_vpn_check_server(const char* kind, const char* name, const char* host, const char* port, const char* user, const char* password, const char* conf);  /* {"ok":true,...fields...} (has secrets) | {"ok":false,"error"} */
char* sps_vpn_connect(const char* id, const char* kind, const char* name, const char* host, const char* port, const char* user, const char* password, const char* conf);  /* starts in the background */
void  sps_vpn_disconnect(void);
char* sps_vpn_status(void);                                      /* {"state":"off|connecting|connected|error","message",...} */
void  sps_vpn_queue_clear(void);
char* sps_vpn_queue_add(const char* id, const char* kind, const char* name, const char* host, const char* port, const char* user, const char* password, const char* conf, uint64_t last_ms);
char* sps_vpn_auto(void);                                        /* connect to the best queued server (background) */
char* sps_vpn_test_all(void);                                    /* measure every queued server (background) */
char* sps_vpn_fetch(const char* helper_name);                    /* "wireproxy" | "tor": download once (background) */
void  sps_vpn_shutdown(void);
char* sps_safety_version(void);
int   sps_blocker_load(const char* kind /* "ads" | "threat" */, const char* list_text);
void  sps_blocker_clear(const char* kind);
int   sps_blocker_load_builtin(void);
int   sps_blocker_count(const char* kind);
int   sps_blocker_should_block(const char* request_url, const char* top_host);
int   sps_blocker_is_threat(const char* page_url);
/* Request policies (policy.rs) */
int   sps_xss_suspect(const char* url);
int   sps_same_site(const char* a, const char* b);
char* sps_hsts_parse(const char* value);                  /* "max-age|includeSubDomains(0/1)" or "" */
/* Password checkup / strength / generator (pwcheck.rs) */
char*   sps_scan_json(const char* name, const unsigned char* head, size_t head_len, const unsigned char* tail, size_t tail_len, int deep, int archives); /* {"threat":[..],"warn":[..]} */
char*   sps_pw_strength(const char* pw);                  /* {"bits":..,"score":0-4,"label":..,"tips":[..]} */
char*   sps_pw_local_issues(const char* entries);         /* entries: "id\tsite\tuser\tpassword" per line (\\ \t \n \r escaped) -> JSON array of reused / weak */
char*   sps_pw_range_prefix(const char* pw);              /* first 5 hex characters of SHA-1: the only part that may leave the computer */
int64_t sps_pw_range_count(const char* body, const char* pw);   /* leaks that contain the password, from the range answer */
char*   sps_pw_leaked_issue(const char* id, const char* site, const char* user, int64_t count);
char*   sps_pw_generate(int mode, int length, uint32_t flags, const char* sep);   /* mode 0 characters, 1 words */
/* Safe video player */
int   sps_safe_is_adult(const char* host);              /* seed list + downloaded list ("adult" blocker kind) + keywords */
char* sps_safe_search_redirect(const char* url);        /* new URL, or "" when nothing has to change */
int   sps_safe_is_youtube(const char* host);
char* sps_vault_encrypt(const char* master, const char* plaintext); /* NULL on failure */
char* sps_vault_decrypt(const char* master, const char* blob);      /* NULL = wrong password or damaged */
/* strict filter engine (ABP / uBlock syntax) + cosmetic filters */
int   sps_filter_load(const char* text);
void  sps_filter_clear(void);
int   sps_filter_load_builtin(void);
int   sps_filter_count(void);
int   sps_filter_should_block(const char* url, const char* source_host, unsigned type_mask, int third /* 1,0,-1 unknown */);
char* sps_cosmetic_css(const char* host);
/* lockdown */
void  sps_lockdown_set(int active, int whitelist_only, int force_https, const char* whitelist, const char* block);
int   sps_lockdown_check(const char* url, int main_frame); /* 0 allow, 1 upgrade to https, 2 block */
char* sps_lockdown_json(const char* url, int main_frame);
/* WireGuard */
char* sps_wg_check_json(const char* conf);
char* sps_wg_render(const char* conf, int kill_switch, const char* os); /* NULL = refused */
char* sps_wg_command_json(const char* action, const char* os, const char* conf_path, const char* exe);
/* sandbox */
char* sps_sandbox_level_json(const char* level);
int   sps_sandbox_classify(const char* os, const char* browser_dir, const char* data_dir, const char* home, const char* path, int write, int fresh);
char* sps_sandbox_scrub_env_json(const char* pairs);
char* sps_sandbox_bwrap_json(const char* spec);
char* sps_sandbox_seccomp_hex(int level, const char* arch);
char* sps_sandbox_macos_profile(const char* home, const char* data_dir, const char* downloads_dir);
void  sps_string_free(char* p);
#ifdef __cplusplus
}
#endif
#endif
