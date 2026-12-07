//! C ABI for the C++ browser. The only `unsafe` code in the crate lives here.
//! Every returned string is heap-allocated and must be released with `sps_string_free`.
#![allow(clippy::not_unsafe_ptr_arg_deref)] // C ABI entry points take raw pointers from C++ by design; each unsafe block carries a SAFETY note
use crate::{download, hostcheck, json::esc, pin, settings, vaultapi, vaultkey, vaultlock, vpn};
use std::ffi::{c_char, c_int, CStr, CString};
use std::sync::{Mutex, MutexGuard, OnceLock};

fn arg(p: *const c_char) -> String {
    if p.is_null() { return String::new(); }
    // SAFETY: caller passes a NUL-terminated string (documented in sps_safety.h).
    unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
}
fn out(s: String) -> *mut c_char {
    CString::new(s.replace('\0', "")).map(CString::into_raw).unwrap_or(std::ptr::null_mut())
}

pub fn page_check_json(url: &str) -> String {
    let r = hostcheck::page_check(url);
    let lines: Vec<String> = r.lines.iter().map(|l| esc(l)).collect();
    format!("{{\"level\":{},\"financial\":{},\"host\":{},\"registrable\":{},\"lines\":[{}]}}",
        esc(r.level.as_str()), r.financial, esc(&r.host), esc(&hostcheck::registrable(&r.host)), lines.join(","))
}
pub fn download_check_json(name: &str) -> String {
    let (v, why) = download::check_filename(name);
    format!("{{\"verdict\":{},\"reason\":{}}}", esc(v.as_str()), esc(&why))
}
/// `kv` = "key=1;key2=0;..." (unknown keys ignored, missing keys use defaults).
pub fn audit_json(kv: &str) -> String {
    let get = |k: &str| -> Option<bool> {
        kv.split(';').filter_map(|p| p.split_once('=')).find(|(a, _)| a.trim() == k).map(|(_, v)| matches!(v.trim(), "1" | "true"))
    };
    let (score, bad) = settings::audit(get);
    let items: Vec<String> = bad.iter().map(|k| {
        let why = settings::HARDEN.iter().find(|(x, _, _)| x == k).map(|(_, _, w)| *w).unwrap_or("");
        format!("{{\"key\":{},\"why\":{}}}", esc(k), esc(why))
    }).collect();
    format!("{{\"score\":{},\"weak\":[{}]}}", score, items.join(","))
}
pub fn recommended_kv() -> String {
    settings::HARDEN.iter().map(|(k, v, _)| format!("{}={}", k, *v as u8)).collect::<Vec<_>>().join(";")
}

#[no_mangle] pub extern "C" fn sps_page_check_json(url: *const c_char) -> *mut c_char { out(page_check_json(&arg(url))) }
#[no_mangle] pub extern "C" fn sps_download_check_json(name: *const c_char) -> *mut c_char { out(download_check_json(&arg(name))) }
#[no_mangle] pub extern "C" fn sps_audit_json(kv: *const c_char) -> *mut c_char { out(audit_json(&arg(kv))) }
#[no_mangle] pub extern "C" fn sps_recommended_settings() -> *mut c_char { out(recommended_kv()) }
pub fn update_check_json(text: &str, current: &str) -> String {
    match crate::update::best_notice(text, crate::update::PUBKEY_HEX.trim(), current) {
        Ok(n) => format!("{{\"ok\":true,\"version\":{},\"url\":{},\"sha256\":{},\"size\":{},\"mandatory\":{},\"notes\":{}}}",
            esc(&n.version), esc(&n.url), esc(&n.sha256), n.size, n.mandatory, esc(&n.notes)),
        Err(e) => format!("{{\"ok\":false,\"error\":{}}}", esc(&e)),
    }
}
#[no_mangle] pub extern "C" fn sps_update_check_json(notice_text: *const c_char, current_version: *const c_char) -> *mut c_char { out(update_check_json(&arg(notice_text), &arg(current_version))) }
#[no_mangle] pub extern "C" fn sps_sha256_file(path: *const c_char) -> *mut c_char { crate::fileutil::sha256_file(&arg(path)).map(out).unwrap_or(std::ptr::null_mut()) }
#[no_mangle] pub extern "C" fn sps_verify_manifest(dir: *const c_char, manifest_text: *const c_char) -> *mut c_char { out(crate::fileutil::verify_manifest(&arg(dir), &arg(manifest_text))) }
#[no_mangle] pub extern "C" fn sps_apply_update(new_dir: *const c_char, app_dir: *const c_char) -> *mut c_char {
    match crate::fileutil::apply_update(&arg(new_dir), &arg(app_dir)) {
        Ok(j) => out(format!("{{\"ok\":true,\"result\":{j}}}")),
        Err(e) => out(format!("{{\"ok\":false,\"error\":{}}}", crate::json::esc(&e))),
    }
}
#[no_mangle] pub extern "C" fn sps_safety_version() -> *mut c_char { out(env!("CARGO_PKG_VERSION").to_string()) }
#[no_mangle]
pub extern "C" fn sps_string_free(p: *mut c_char) {
    if !p.is_null() {
        // SAFETY: p was produced by CString::into_raw in this library.
        drop(unsafe { CString::from_raw(p) });
    }
}

// ---- Safe video player (adult hosts, SafeSearch, YouTube Restricted Mode) ----
// ---- Request policies (policy.rs) ----
#[no_mangle] pub extern "C" fn sps_xss_suspect(url: *const c_char) -> i32 { crate::policy::xss_suspect(&arg(url)) as i32 }
#[no_mangle] pub extern "C" fn sps_same_site(a: *const c_char, b: *const c_char) -> i32 { crate::policy::same_site(&arg(a), &arg(b)) as i32 }
/// "max-age|1" (seconds, includeSubDomains 0/1) or "" when the header has no valid max-age
#[no_mangle] pub extern "C" fn sps_hsts_parse(value: *const c_char) -> *mut c_char {
    out(match crate::policy::hsts_parse(&arg(value)) { Some((m, s)) => format!("{}|{}", m, s as i32), None => String::new() })
}
// ---- Password checkup, strength and generator (pwcheck.rs). Passwords are wiped from the temporary copies after use. ----
#[no_mangle] pub extern "C" fn sps_pw_strength(pw: *const c_char) -> *mut c_char {
    let mut p = arg(pw);
    let r = crate::pwcheck::strength_json(&p);
    vaultapi::wipe(&mut p);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_pw_local_issues(entries: *const c_char) -> *mut c_char {
    let mut t = arg(entries);
    let r = crate::pwcheck::local_issues_json(&t);
    vaultapi::wipe(&mut t);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_pw_range_prefix(pw: *const c_char) -> *mut c_char {
    let mut p = arg(pw);
    let r = crate::pwcheck::range_parts(&p).0;
    vaultapi::wipe(&mut p);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_pw_range_count(body: *const c_char, pw: *const c_char) -> i64 {
    let mut p = arg(pw);
    let suffix = crate::pwcheck::range_parts(&p).1;
    vaultapi::wipe(&mut p);
    crate::pwcheck::count_in_range(&arg(body), &suffix).min(i64::MAX as u64) as i64
}
#[no_mangle] pub extern "C" fn sps_pw_leaked_issue(id: *const c_char, site: *const c_char, user: *const c_char, count: i64) -> *mut c_char {
    out(crate::pwcheck::leaked_issue_json(&arg(id), &arg(site), &arg(user), count.max(0) as u64))
}
#[no_mangle] pub extern "C" fn sps_pw_generate(mode: i32, length: i32, flags: u32, sep: *const c_char) -> *mut c_char {
    out(crate::pwcheck::generate_json(mode, length.max(0) as usize, flags, &arg(sep)))
}
#[no_mangle] pub extern "C" fn sps_safe_is_adult(host: *const c_char) -> i32 { crate::safeplayer::is_adult(&arg(host)) as i32 }
#[no_mangle] pub extern "C" fn sps_safe_search_redirect(url: *const c_char) -> *mut c_char { out(crate::safeplayer::safe_search_redirect(&arg(url)).unwrap_or_default()) }
#[no_mangle] pub extern "C" fn sps_safe_is_youtube(host: *const c_char) -> i32 { crate::safeplayer::is_youtube_host(&arg(host)) as i32 }
// ---- blocker (ads / trackers / threat lists) ----
#[no_mangle] pub extern "C" fn sps_blocker_load(kind: *const c_char, text: *const c_char) -> i32 { crate::blocker::load(&arg(kind), &arg(text)) as i32 }
#[no_mangle] pub extern "C" fn sps_blocker_clear(kind: *const c_char) { crate::blocker::clear(&arg(kind)) }
#[no_mangle] pub extern "C" fn sps_blocker_load_builtin() -> i32 { crate::blocker::load_builtin() as i32 }
#[no_mangle] pub extern "C" fn sps_blocker_count(kind: *const c_char) -> i32 { crate::blocker::count(&arg(kind)) as i32 }
#[no_mangle] pub extern "C" fn sps_blocker_should_block(url: *const c_char, top_host: *const c_char) -> i32 { crate::blocker::should_block(&arg(url), &arg(top_host)) as i32 }
#[no_mangle] pub extern "C" fn sps_blocker_is_threat(url: *const c_char) -> i32 { crate::blocker::is_threat(&arg(url)) as i32 }
// ---- password vault crypto (NULL on failure / wrong password) ----
#[no_mangle] pub extern "C" fn sps_vault_encrypt(master: *const c_char, plaintext: *const c_char) -> *mut c_char {
    crate::vault::encrypt(&arg(master), &arg(plaintext)).map(out).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_vault_decrypt(master: *const c_char, blob: *const c_char) -> *mut c_char {
    crate::vault::decrypt(&arg(master), &arg(blob)).map(out).unwrap_or(std::ptr::null_mut())
}

// ---- strict filter engine (ABP / uBlock syntax) + cosmetic filters ----
#[no_mangle] pub extern "C" fn sps_filter_load(text: *const c_char) -> i32 { crate::filter::load(&arg(text)) as i32 }
#[no_mangle] pub extern "C" fn sps_filter_clear() { crate::filter::clear() }
#[no_mangle] pub extern "C" fn sps_filter_load_builtin() -> i32 { crate::filter::load_builtin() as i32 }
#[no_mangle] pub extern "C" fn sps_filter_count() -> i32 { crate::filter::count() as i32 }
/// type_mask: one of the T_* bits (see sps_safety.h); third: 1 third-party, 0 first-party, -1 unknown (computed from the hosts)
#[no_mangle] pub extern "C" fn sps_filter_should_block(url: *const c_char, source_host: *const c_char, type_mask: u32, third: i32) -> i32 {
    crate::filter::should_block(&arg(url), &arg(source_host), type_mask, third) as i32
}
#[no_mangle] pub extern "C" fn sps_cosmetic_css(host: *const c_char) -> *mut c_char { out(crate::filter::cosmetic_css(&arg(host))) }
// ---- lockdown ----
static LOCK: std::sync::RwLock<Option<crate::lockdown::Config>> = std::sync::RwLock::new(None);
#[no_mangle] pub extern "C" fn sps_lockdown_set(active: i32, whitelist_only: i32, force_https: i32, whitelist: *const c_char, block: *const c_char) {
    let c = crate::lockdown::Config { active: active != 0, whitelist_only: whitelist_only != 0, force_https: force_https != 0,
        whitelist: crate::lockdown::parse_list(&arg(whitelist)), block: crate::lockdown::parse_list(&arg(block)) };
    *LOCK.write().unwrap() = Some(c);
}
/// 0 allow, 1 upgrade http->https, 2 block
#[no_mangle] pub extern "C" fn sps_lockdown_check(url: *const c_char, main_frame: i32) -> i32 {
    let g = LOCK.read().unwrap();
    match g.as_ref().map(|c| crate::lockdown::decide(c, &arg(url), main_frame != 0)) {
        None | Some(crate::lockdown::Decision::Allow) => 0, Some(crate::lockdown::Decision::UpgradeHttps) => 1, Some(crate::lockdown::Decision::Block(_)) => 2,
    }
}
#[no_mangle] pub extern "C" fn sps_lockdown_json(url: *const c_char, main_frame: i32) -> *mut c_char {
    let g = LOCK.read().unwrap();
    out(match g.as_ref() { Some(c) => crate::lockdown::decide_json(c, &arg(url), main_frame != 0), None => "{\"action\":\"allow\"}".into() })
}
// ---- WireGuard ----
#[no_mangle] pub extern "C" fn sps_wg_check_json(conf: *const c_char) -> *mut c_char { out(crate::wireguard::check_json(&arg(conf))) }
/// NULL when the config is refused
#[no_mangle] pub extern "C" fn sps_wg_render(conf: *const c_char, kill_switch: i32, os: *const c_char) -> *mut c_char {
    crate::wireguard::parse(&arg(conf)).map(|c| out(c.render(kill_switch != 0, &arg(os)))).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_wg_command_json(action: *const c_char, os: *const c_char, conf_path: *const c_char, exe: *const c_char) -> *mut c_char {
    out(crate::wireguard::command_json(&arg(action), &arg(os), &arg(conf_path), &arg(exe)))
}
// ---- sandbox ----
#[no_mangle] pub extern "C" fn sps_sandbox_level_json(level: *const c_char) -> *mut c_char { out(crate::sandbox::level_json(&arg(level))) }
/// write: 1 write, 0 read, -1 unknown.  fresh: 1 when the file was created a moment ago.  Returns 1 when the user must be asked.
#[no_mangle] pub extern "C" fn sps_sandbox_classify(os: *const c_char, browser_dir: *const c_char, data_dir: *const c_char, home: *const c_char, path: *const c_char, write: i32, fresh: i32) -> i32 {
    let (os, bd, dd, h, p) = (arg(os), arg(browser_dir), arg(data_dir), arg(home), arg(path));
    let none: Vec<String> = Vec::new();
    let c = crate::sandbox::Ctx { os: &os, browser_dir: &bd, data_dir: &dd, home: &h, extra_safe: &none };
    crate::sandbox::classify(&c, &p, if write < 0 { None } else { Some(write > 0) }, fresh != 0).is_some() as i32
}
#[no_mangle] pub extern "C" fn sps_sandbox_scrub_env_json(pairs: *const c_char) -> *mut c_char { out(crate::sandbox::scrub_env_json(&arg(pairs))) }
/// spec = lines "key=value": exe, arg (repeatable), app_dir, data_dir, downloads_dir, home, sandbox_home, sandbox_tmp, uid, display, wayland, xauthority, xdg_runtime, lang, seccomp_fd, ro (repeatable).  Returns a JSON array of strings.
#[no_mangle] pub extern "C" fn sps_sandbox_bwrap_json(spec: *const c_char) -> *mut c_char {
    let s = arg(spec);
    let mut m: std::collections::HashMap<&str, String> = Default::default();
    let (mut args, mut ro): (Vec<String>, Vec<String>) = (vec![], vec![]);
    for l in s.lines() { if let Some((k, v)) = l.split_once('=') { match k { "arg" => args.push(v.into()), "ro" => ro.push(v.into()), _ => { m.insert(k, v.into()); } } } }
    let g = |k: &str| m.get(k).cloned().unwrap_or_default();
    let (exe, app, data, dl, home, sh, st, disp, way, xa, xdg, lang) = (g("exe"), g("app_dir"), g("data_dir"), g("downloads_dir"), g("home"), g("sandbox_home"), g("sandbox_tmp"), g("display"), g("wayland"), g("xauthority"), g("xdg_runtime"), g("lang"));
    let b = crate::sandbox::Bwrap { exe: &exe, args: &args, app_dir: &app, data_dir: &data, downloads_dir: &dl, home: &home, sandbox_home: &sh, sandbox_tmp: &st, uid: g("uid").parse().unwrap_or(1000),
        display: &disp, wayland: &way, xauthority: &xa, xdg_runtime: &xdg, lang: &lang, seccomp_fd: g("seccomp_fd").parse().unwrap_or(-1), extra_ro: &ro };
    out(format!("[{}]", crate::sandbox::bwrap_args(&b).iter().map(|x| esc(x)).collect::<Vec<_>>().join(",")))
}
/// hex string of the seccomp program (the C++ side writes the bytes to a pipe/file and passes the fd to bubblewrap)
#[no_mangle] pub extern "C" fn sps_sandbox_seccomp_hex(level: i32, arch: *const c_char) -> *mut c_char {
    out(crate::sandbox::seccomp_bpf(level.clamp(1, 2) as u8, &arg(arch)).iter().map(|b| format!("{:02x}", b)).collect())
}
#[no_mangle] pub extern "C" fn sps_sandbox_macos_profile(home: *const c_char, data_dir: *const c_char, downloads_dir: *const c_char) -> *mut c_char {
    out(crate::sandbox::macos_profile(&arg(home), &arg(data_dir), &arg(downloads_dir)))
}
pub fn support_form_json(candidate: &str) -> String {
    let form = crate::support::form_url(candidate);
    let embed = crate::support::embed_url(&form);
    format!("{{\"form\":{},\"embed\":{}}}", esc(&form), esc(&embed))
}
#[no_mangle] pub extern "C" fn sps_support_form_json(candidate: *const c_char) -> *mut c_char { out(support_form_json(&arg(candidate))) }

// ---- vault lock (one session per process; `now` is monotonic seconds chosen by the caller) ----
fn lock_session() -> MutexGuard<'static, vaultlock::Session> {
    static S: OnceLock<Mutex<vaultlock::Session>> = OnceLock::new();
    S.get_or_init(|| Mutex::new(vaultlock::Session::new(vaultlock::Costs::PASSWORD, vaultlock::Costs::CODE)))
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner())
}
#[no_mangle] pub extern "C" fn sps_vlock_load(record: *const c_char, now: u64) -> *mut c_char {
    out(vaultapi::load_json(&mut lock_session(), &arg(record), now))
}
#[no_mangle] pub extern "C" fn sps_vlock_status(now: u64) -> *mut c_char {
    out(vaultapi::status_json(&lock_session(), now, false))
}
#[no_mangle] pub extern "C" fn sps_vlock_verify(pw: *const c_char, now: u64) -> *mut c_char {
    let mut p = arg(pw);
    let r = vaultapi::verify_json(&mut lock_session(), &p, now);
    vaultapi::wipe(&mut p);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_vlock_set(pw: *const c_char, now: u64) -> *mut c_char {
    let mut p = arg(pw);
    let r = vaultapi::set_json(&mut lock_session(), &p, now);
    vaultapi::wipe(&mut p);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_vlock_remove(pw: *const c_char, now: u64) -> *mut c_char {
    let mut p = arg(pw);
    let r = vaultapi::remove_json(&mut lock_session(), &p, now);
    vaultapi::wipe(&mut p);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_vlock_lock() { lock_session().lock(); }
/// The answer contains the one-time code: C++ must show it as a notification and must NOT forward the answer to a page.
#[no_mangle] pub extern "C" fn sps_vlock_code_new(now: u64) -> *mut c_char { out(vaultapi::code_new_json(&mut lock_session(), now)) }
#[no_mangle] pub extern "C" fn sps_vlock_code_cancel() { lock_session().otp_cancel(); }
#[no_mangle] pub extern "C" fn sps_vlock_code_check(code: *const c_char, now: u64) -> *mut c_char {
    out(vaultapi::code_check_json(&mut lock_session(), &arg(code), now))
}

// ---- vault data key + sealed passwords (NULL on failure) ----
#[no_mangle] pub extern "C" fn sps_vkey_new() -> *mut c_char { vaultkey::new_key().map(out).unwrap_or(std::ptr::null_mut()) }
#[no_mangle] pub extern "C" fn sps_vkey_file_parse(text: *const c_char) -> *mut c_char {
    vaultapi::key_file_parse_json(&arg(text)).map(out).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_vkey_file_make(kind: *const c_char, payload_b64: *const c_char) -> *mut c_char {
    vaultapi::key_file_make(&arg(kind), &arg(payload_b64)).map(out).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_vseal(key_b64: *const c_char, plaintext: *const c_char) -> *mut c_char {
    vaultkey::seal(&arg(key_b64), &arg(plaintext)).map(out).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_vopen(key_b64: *const c_char, token: *const c_char) -> *mut c_char {
    vaultkey::open(&arg(key_b64), &arg(token)).map(out).unwrap_or(std::ptr::null_mut())
}

// ---- safe-video-player PIN ----
#[no_mangle] pub extern "C" fn sps_pin_make(pin_text: *const c_char) -> *mut c_char {
    let mut p = arg(pin_text);
    let r = pin::make(&p);
    vaultapi::wipe(&mut p);
    r.map(out).unwrap_or(std::ptr::null_mut())
}
#[no_mangle] pub extern "C" fn sps_pin_check(stored: *const c_char, pin_text: *const c_char) -> c_int {
    let mut p = arg(pin_text);
    let r = pin::check(&arg(stored), &p);
    vaultapi::wipe(&mut p);
    if r { 1 } else { 0 }
}
#[no_mangle] pub extern "C" fn sps_pin_change(stored: *const c_char, current: *const c_char, new_pin: *const c_char) -> *mut c_char {
    let (mut c, mut n) = (arg(current), arg(new_pin));
    let r = vaultapi::pin_change_json(&arg(stored), &c, &n);
    vaultapi::wipe(&mut c);
    vaultapi::wipe(&mut n);
    out(r)
}

// ---- SPS VPN for the browser (see vpn/mod.rs). Plain arguments, no JSON in: C++ owns the stored server list. ----
fn vpn_mgr() -> &'static std::sync::Arc<vpn::manager::Manager> {
    static M: OnceLock<std::sync::Arc<vpn::manager::Manager>> = OnceLock::new();
    M.get_or_init(|| std::sync::Arc::new(vpn::manager::Manager::new()))
}
/// Validates the typed fields and wipes the secrets that were copied for the check.
fn vpn_parse(kind: *const c_char, name: *const c_char, host: *const c_char, port: *const c_char, user: *const c_char, password: *const c_char, conf: *const c_char) -> Result<vpn::profile::Server, String> {
    let (k, n, h, p, u) = (arg(kind), arg(name), arg(host), arg(port), arg(user));
    let (mut pw, mut cf) = (arg(password), arg(conf));
    let r = vpn::profile::check_server(&k, &n, &h, &p, &u, &pw, &cf);
    vaultapi::wipe(&mut pw);
    vaultapi::wipe(&mut cf);
    r
}
fn vpn_ok() -> String { "{\"ok\":true}".to_string() }
fn vpn_err(e: &str) -> String { format!("{{\"ok\":false,\"error\":{}}}", esc(e)) }
/// `helper_dirs`: folders separated by new lines.
#[no_mangle] pub extern "C" fn sps_vpn_configure(work_dir: *const c_char, helper_dirs: *const c_char, enabled: c_int, killswitch: c_int, block_until_connected: c_int) {
    let dirs: Vec<std::path::PathBuf> = arg(helper_dirs).lines().map(|l| l.trim()).filter(|l| !l.is_empty()).map(std::path::PathBuf::from).collect();
    vpn_mgr().configure(std::path::PathBuf::from(arg(work_dir)), dirs, enabled != 0, killswitch != 0, block_until_connected != 0);
}
/// Starts the local gateway if needed and returns its port (0 = could not start).
#[no_mangle] pub extern "C" fn sps_vpn_gateway_port() -> c_int { vpn_mgr().gateway_port() as c_int }
/// {"ok":true,"kind","name","host","port","user","password","conf","endpoint"} for C++ to store (contains secrets: never forward), or {"ok":false,"error"}.
#[no_mangle] pub extern "C" fn sps_vpn_check_server(kind: *const c_char, name: *const c_char, host: *const c_char, port: *const c_char, user: *const c_char, password: *const c_char, conf: *const c_char) -> *mut c_char {
    let (k, n, h, p, u) = (arg(kind), arg(name), arg(host), arg(port), arg(user));
    let (mut pw, mut cf) = (arg(password), arg(conf));
    let r = vpn::profile::check_json(&k, &n, &h, &p, &u, &pw, &cf);
    vaultapi::wipe(&mut pw);
    vaultapi::wipe(&mut cf);
    out(r)
}
#[no_mangle] pub extern "C" fn sps_vpn_connect(id: *const c_char, kind: *const c_char, name: *const c_char, host: *const c_char, port: *const c_char, user: *const c_char, password: *const c_char, conf: *const c_char) -> *mut c_char {
    match vpn_parse(kind, name, host, port, user, password, conf) {
        Ok(s) => { vpn_mgr().connect(&arg(id), s); out(vpn_ok()) }
        Err(e) => out(vpn_err(&e)),
    }
}
#[no_mangle] pub extern "C" fn sps_vpn_disconnect() { vpn_mgr().disconnect(); }
#[no_mangle] pub extern "C" fn sps_vpn_status() -> *mut c_char { out(vpn_mgr().status_json()) }
#[no_mangle] pub extern "C" fn sps_vpn_queue_clear() { vpn_mgr().queue_clear(); }
#[no_mangle] pub extern "C" fn sps_vpn_queue_add(id: *const c_char, kind: *const c_char, name: *const c_char, host: *const c_char, port: *const c_char, user: *const c_char, password: *const c_char, conf: *const c_char, last_ms: u64) -> *mut c_char {
    match vpn_parse(kind, name, host, port, user, password, conf) {
        Ok(s) => { vpn_mgr().queue_add(vpn::manager::Entry { id: arg(id), server: s, last_ms }); out(vpn_ok()) }
        Err(e) => out(vpn_err(&e)),
    }
}
#[no_mangle] pub extern "C" fn sps_vpn_auto() -> *mut c_char { match vpn_mgr().auto_start() { Ok(()) => out(vpn_ok()), Err(e) => out(vpn_err(&e)) } }
#[no_mangle] pub extern "C" fn sps_vpn_test_all() -> *mut c_char { match vpn_mgr().test_start() { Ok(()) => out(vpn_ok()), Err(e) => out(vpn_err(&e)) } }
#[no_mangle] pub extern "C" fn sps_vpn_fetch(name: *const c_char) -> *mut c_char { match vpn_mgr().fetch_helper(&arg(name)) { Ok(()) => out(vpn_ok()), Err(e) => out(vpn_err(&e)) } }
/// Stops the tunnel helper processes and the gateway (call when the browser exits).
#[no_mangle] pub extern "C" fn sps_vpn_shutdown() { vpn_mgr().shutdown(); }

/// Content scan of a downloaded file. `head`/`tail` are buffers read by the caller (may be empty with len 0).
#[no_mangle] pub extern "C" fn sps_scan_json(name: *const c_char, head: *const u8, head_len: usize, tail: *const u8, tail_len: usize, deep: c_int, archives: c_int) -> *mut c_char {
    // SAFETY: the caller passes buffers valid for the stated lengths (documented in sps_safety.h); null or zero length means empty.
    let h: &[u8] = if head.is_null() || head_len == 0 { &[] } else { unsafe { std::slice::from_raw_parts(head, head_len) } };
    let t: &[u8] = if tail.is_null() || tail_len == 0 { &[] } else { unsafe { std::slice::from_raw_parts(tail, tail_len) } };
    out(crate::scan::scan_json(&arg(name), h, t, deep != 0, archives != 0))
}
