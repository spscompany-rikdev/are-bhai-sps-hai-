//! The vault lock, key and PIN through the real C ABI (what the C++ browser calls). One test function: the lock session is process-wide.
use sps_safety::ffi::*;
use std::ffi::{CStr, CString};

fn c(s: &str) -> CString {
    CString::new(s).unwrap()
}
fn take(p: *mut std::ffi::c_char) -> String {
    assert!(!p.is_null(), "unexpected NULL");
    let s = unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned();
    sps_string_free(p);
    s
}
fn field(j: &str, key: &str) -> String {
    let pat = format!("\"{}\":", key);
    let i = j.find(&pat).unwrap_or_else(|| panic!("no {} in {}", key, j)) + pat.len();
    let rest = &j[i..];
    let end = if rest.starts_with('"') { rest[1..].find('"').map(|e| e + 2).unwrap() } else { rest.find(|ch| ch == ',' || ch == '}').unwrap() };
    rest[..end].trim_matches('"').to_string()
}

#[test]
fn vault_through_the_c_abi() {
    // ---- start: no lock
    let st = take(sps_vlock_load(c("").as_ptr(), 1));
    assert_eq!(field(&st, "set"), "false");
    assert_eq!(field(&st, "unlocked"), "true");
    // ---- NULL pointers never crash
    assert_eq!(field(&take(sps_vlock_verify(std::ptr::null(), 2)), "ok"), "true", "no lock: always open");
    assert_eq!(field(&take(sps_vlock_set(std::ptr::null(), 2)), "error"), "too_short");
    assert!(take(sps_vlock_code_check(std::ptr::null(), 2)).contains("expired"));
    assert!(sps_vkey_file_parse(std::ptr::null()).is_null());
    assert!(sps_vseal(std::ptr::null(), std::ptr::null()).is_null());
    assert!(sps_vopen(std::ptr::null(), std::ptr::null()).is_null());
    assert_eq!(sps_pin_check(std::ptr::null(), std::ptr::null()), 0);
    // ---- set a password: first a one-time code
    assert_eq!(field(&take(sps_vlock_set(c("hunter22").as_ptr(), 10)), "error"), "needs_code");
    let j = take(sps_vlock_code_new(10));
    let code = field(&j, "code");
    assert_eq!(code.len(), 6);
    assert_eq!(field(&take(sps_vlock_code_check(c("000000x").as_ptr(), 11)), "result"), "wrong");
    assert_eq!(field(&take(sps_vlock_code_check(c(&code).as_ptr(), 12)), "result"), "ok");
    let j = take(sps_vlock_set(c("hunter22").as_ptr(), 13));
    assert_eq!(field(&j, "ok"), "true");
    let record = field(&j, "record");
    // ---- restart: the stored record locks the vault
    let st = take(sps_vlock_load(c(&record).as_ptr(), 100));
    assert_eq!((field(&st, "set"), field(&st, "unlocked"), field(&st, "damaged")), ("true".into(), "false".into(), "false".into()));
    assert_eq!(field(&take(sps_vlock_verify(c("wrong-pass").as_ptr(), 101)), "result"), "wrong");
    assert_eq!(field(&take(sps_vlock_verify(c("hunter22").as_ptr(), 102)), "result"), "ok");
    sps_vlock_lock();
    assert_eq!(field(&take(sps_vlock_status(103)), "unlocked"), "false");
    // ---- 5 wrong tries -> wait
    for _ in 0..5 {
        take(sps_vlock_verify(c("bad-bad").as_ptr(), 200));
    }
    let j = take(sps_vlock_verify(c("hunter22").as_ptr(), 201));
    assert_eq!((field(&j, "result"), field(&j, "wait")), ("wait".into(), "29".into()));
    // ---- forgot password: code, remove, keep going
    let code = field(&take(sps_vlock_code_new(210)), "code");
    assert_eq!(field(&take(sps_vlock_code_check(c(&code).as_ptr(), 211)), "ok"), "true");
    assert_eq!(field(&take(sps_vlock_remove(c("").as_ptr(), 212)), "ok"), "true");
    let st = take(sps_vlock_status(213));
    assert_eq!((field(&st, "set"), field(&st, "unlocked")), ("false".into(), "true".into()));
    // ---- a cancelled code is void
    let code = field(&take(sps_vlock_code_new(300)), "code");
    sps_vlock_code_cancel();
    assert_eq!(field(&take(sps_vlock_code_check(c(&code).as_ptr(), 301)), "result"), "expired");
    // ---- a damaged record fails closed
    let st = take(sps_vlock_load(c("junk").as_ptr(), 400));
    assert_eq!((field(&st, "damaged"), field(&st, "unlocked")), ("true".into(), "false".into()));
    take(sps_vlock_load(c("").as_ptr(), 401));

    // ---- key file + sealed data
    let key = take(sps_vkey_new());
    let kf = take(sps_vkey_file_make(c("RAW1").as_ptr(), c(&key).as_ptr()));
    assert!(kf.starts_with("RAW1:"));
    let parsed = take(sps_vkey_file_parse(c(&kf).as_ptr()));
    assert_eq!((field(&parsed, "kind"), field(&parsed, "payload")), ("RAW1".into(), key.clone()));
    assert!(sps_vkey_file_make(c("RAW1").as_ptr(), c("AAAA").as_ptr()).is_null());
    let token = take(sps_vseal(c(&key).as_ptr(), c("{\"a\":\"ü\"}").as_ptr()));
    assert_eq!(take(sps_vopen(c(&key).as_ptr(), c(&token).as_ptr())), "{\"a\":\"ü\"}");
    let other = take(sps_vkey_new());
    assert!(sps_vopen(c(&other).as_ptr(), c(&token).as_ptr()).is_null());

    // ---- PIN
    let stored = take(sps_pin_make(c("2468").as_ptr()));
    assert_eq!(sps_pin_check(c(&stored).as_ptr(), c("2468").as_ptr()), 1);
    assert_eq!(sps_pin_check(c(&stored).as_ptr(), c("2469").as_ptr()), 0);
    assert!(sps_pin_make(c("12").as_ptr()).is_null());
    let j = take(sps_pin_change(c(&stored).as_ptr(), c("2468").as_ptr(), c("135790").as_ptr()));
    assert_eq!(field(&j, "ok"), "true");
    assert_eq!(field(&take(sps_pin_change(c(&stored).as_ptr(), c("0000").as_ptr(), c("135790").as_ptr())), "error"), "wrong_current");
}
