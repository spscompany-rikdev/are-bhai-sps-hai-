//! JSON answers for the vault lock, the vault key file and the PIN. Safe Rust; `ffi.rs` only passes strings in and out.
//! The one-time code is returned by `code_new` to the C++ side ONLY (to show it as a notification). It is never part of any answer
//! that is forwarded to a web page.
use crate::json::esc;
use crate::pin::{self, PinError};
use crate::secret::wipe_string;
use crate::vaultkey::{self, KeyKind};
use crate::vaultlock::{OtpResult, RemoveError, SetError, Session, Verify};

pub fn status_json(s: &Session, now: u64, damaged: bool) -> String {
    let st = s.status(now);
    format!("{{\"set\":{},\"unlocked\":{},\"wait\":{},\"codeWait\":{},\"damaged\":{}}}", st.set, st.unlocked, st.wait, st.code_wait, damaged)
}

pub fn load_json(s: &mut Session, record: &str, now: u64) -> String {
    let ok = s.load(record);
    status_json(s, now, !ok)
}

pub fn verify_json(s: &mut Session, pw: &str, now: u64) -> String {
    match s.verify(pw, now) {
        Verify::Ok => "{\"ok\":true,\"result\":\"ok\",\"wait\":0}".to_string(),
        Verify::Wrong => format!("{{\"ok\":false,\"result\":\"wrong\",\"wait\":{}}}", s.status(now).wait),
        Verify::Wait(w) => format!("{{\"ok\":false,\"result\":\"wait\",\"wait\":{}}}", w),
    }
}

pub fn set_json(s: &mut Session, pw: &str, now: u64) -> String {
    match s.set_password(pw, now) {
        Ok(rec) => format!("{{\"ok\":true,\"record\":{}}}", esc(&rec)),
        Err(e) => {
            let name = match e {
                SetError::TooShort => "too_short",
                SetError::TooLong => "too_long",
                SetError::Locked => "locked",
                SetError::NeedsCode => "needs_code",
                SetError::Internal => "internal",
            };
            format!("{{\"ok\":false,\"error\":\"{}\"}}", name)
        }
    }
}

pub fn remove_json(s: &mut Session, pw: &str, now: u64) -> String {
    match s.remove(pw, now) {
        Ok(()) => "{\"ok\":true}".to_string(),
        Err(RemoveError::NotAllowed) => "{\"ok\":false,\"error\":\"not_allowed\",\"wait\":0}".to_string(),
        Err(RemoveError::Wrong) => format!("{{\"ok\":false,\"error\":\"wrong\",\"wait\":{}}}", s.status(now).wait),
        Err(RemoveError::Wait(w)) => format!("{{\"ok\":false,\"error\":\"wait\",\"wait\":{}}}", w),
    }
}

/// For the C++ side only: contains the code.
pub fn code_new_json(s: &mut Session, now: u64) -> String {
    match s.otp_new(now) {
        Ok(code) => format!("{{\"ok\":true,\"code\":{}}}", esc(&code)),
        Err(w) => format!("{{\"ok\":false,\"wait\":{}}}", w),
    }
}

pub fn code_check_json(s: &mut Session, code: &str, now: u64) -> String {
    let r = match s.otp_check(code, now) {
        OtpResult::Ok => "ok",
        OtpResult::Wrong => "wrong",
        OtpResult::Expired => "expired",
        OtpResult::Locked => "locked",
    };
    format!("{{\"ok\":{},\"result\":\"{}\"}}", r == "ok", r)
}

/// Key file text -> {"kind":"DPAPI1"|"RAW1","payload":"<base64>"}; None when damaged.
pub fn key_file_parse_json(text: &str) -> Option<String> {
    let (kind, payload) = vaultkey::key_file_decode(text)?;
    Some(format!("{{\"kind\":\"{}\",\"payload\":{}}}", kind.tag(), esc(&crate::vault::b64e(&payload))))
}

/// kind tag + base64 payload -> key file text; None for an unknown kind or bad payload.
pub fn key_file_make(kind: &str, payload_b64: &str) -> Option<String> {
    let k = match kind {
        "DPAPI1" => KeyKind::Dpapi,
        "RAW1" => KeyKind::Raw,
        _ => return None,
    };
    let payload = crate::vault::b64d(payload_b64)?;
    let text = vaultkey::key_file_encode(k, &payload);
    // refuse to write a file that we could not read back (for example a RAW1 key of the wrong length)
    vaultkey::key_file_decode(&text)?;
    Some(text)
}

pub fn pin_change_json(stored: &str, current: &str, new_pin: &str) -> String {
    match pin::change(stored, current, new_pin) {
        Ok(v) => format!("{{\"ok\":true,\"value\":{}}}", esc(&v)),
        Err(e) => {
            let name = match e {
                PinError::WrongCurrent => "wrong_current",
                PinError::BadLength => "bad_length",
                PinError::Internal => "internal",
            };
            format!("{{\"ok\":false,\"error\":\"{}\"}}", name)
        }
    }
}

pub fn wipe(s: &mut String) {
    wipe_string(s);
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::vaultlock::Costs;

    fn sess() -> Session {
        Session::new(Costs::TEST, Costs::TEST)
    }
    fn field(j: &str, key: &str) -> String {
        // tiny reader for flat test JSON: "key":value
        let pat = format!("\"{}\":", key);
        let i = j.find(&pat).unwrap_or_else(|| panic!("no {} in {}", key, j)) + pat.len();
        let rest = &j[i..];
        let end = if rest.starts_with('"') { rest[1..].find('"').map(|e| e + 2).unwrap() } else { rest.find(|c| c == ',' || c == '}').unwrap() };
        rest[..end].trim_matches('"').to_string()
    }
    fn code_of(s: &mut Session, now: u64) -> String {
        field(&code_new_json(s, now), "code")
    }

    #[test]
    fn status_and_load() {
        let mut s = sess();
        let j = status_json(&s, 10, false);
        assert_eq!(field(&j, "set"), "false");
        assert_eq!(field(&j, "unlocked"), "true");
        let j = load_json(&mut s, "garbage", 10);
        assert_eq!(field(&j, "damaged"), "true");
        assert_eq!(field(&j, "set"), "true");
        assert_eq!(field(&j, "unlocked"), "false");
        let j = load_json(&mut s, "", 10);
        assert_eq!(field(&j, "damaged"), "false");
        assert_eq!(field(&j, "set"), "false");
    }

    #[test]
    fn full_flow_through_the_json_layer() {
        let mut s = sess();
        assert_eq!(field(&set_json(&mut s, "hunter22", 1), "error"), "needs_code");
        let code = code_of(&mut s, 1);
        assert_eq!(code.len(), 6);
        assert_eq!(field(&code_check_json(&mut s, "abcdef", 2), "result"), "wrong");
        assert_eq!(field(&code_check_json(&mut s, &code, 3), "result"), "ok");
        assert_eq!(field(&set_json(&mut s, "short", 4), "error"), "too_short");
        let j = set_json(&mut s, "hunter22", 4);
        assert_eq!(field(&j, "ok"), "true");
        let record = field(&j, "record");
        assert!(record.starts_with("SPSLOCK1$"));
        assert_eq!(field(&verify_json(&mut s, "hunter22", 5), "result"), "ok");
        s.lock();
        assert_eq!(field(&status_json(&s, 6, false), "unlocked"), "false");
        for _ in 0..5 {
            verify_json(&mut s, "bad-bad", 7);
        }
        let j = verify_json(&mut s, "hunter22", 8);
        assert_eq!(field(&j, "result"), "wait");
        assert_eq!(field(&j, "wait"), "29");
        assert_eq!(field(&remove_json(&mut s, "hunter22", 9), "error"), "not_allowed");
        assert_eq!(field(&verify_json(&mut s, "hunter22", 40), "result"), "ok");
        assert_eq!(field(&remove_json(&mut s, "nope-nope", 41), "error"), "wrong");
        assert_eq!(field(&remove_json(&mut s, "hunter22", 42), "ok"), "true");
    }

    #[test]
    fn wait_is_reported_for_codes_and_removal() {
        let mut s = sess();
        code_of(&mut s, 100);
        let j = code_new_json(&mut s, 105);
        assert_eq!(field(&j, "ok"), "false");
        assert_eq!(field(&j, "wait"), "15");
        assert!(!j.contains("code"), "no code in a refusal");
        assert_eq!(field(&code_check_json(&mut s, "000000", 106), "ok"), "false");
    }

    #[test]
    fn the_code_check_answer_never_contains_the_code() {
        let mut s = sess();
        let code = code_of(&mut s, 1);
        let j = code_check_json(&mut s, &code, 2);
        assert!(!j.contains(&code));
        assert_eq!(field(&j, "ok"), "true");
    }

    #[test]
    fn key_file_json_round_trip() {
        let raw = crate::vault::b64e(&[5u8; 32]);
        let text = key_file_make("RAW1", &raw).unwrap();
        let j = key_file_parse_json(&text).unwrap();
        assert_eq!(field(&j, "kind"), "RAW1");
        assert_eq!(field(&j, "payload"), raw);
        let dp = key_file_make("DPAPI1", &crate::vault::b64e(&[1u8, 2, 3])).unwrap();
        assert_eq!(field(&key_file_parse_json(&dp).unwrap(), "kind"), "DPAPI1");
        assert!(key_file_make("RAW1", &crate::vault::b64e(&[1u8; 5])).is_none(), "a short RAW1 key could not be read back");
        assert!(key_file_make("BOGUS", &raw).is_none());
        assert!(key_file_make("RAW1", "***").is_none());
        assert!(key_file_parse_json("junk").is_none());
    }

    #[test]
    fn pin_json() {
        let j = pin_change_json("", "", "2468");
        assert_eq!(field(&j, "ok"), "true");
        let stored = field(&j, "value");
        assert!(pin::check(&stored, "2468"));
        assert_eq!(field(&pin_change_json(&stored, "0000", "1357"), "error"), "wrong_current");
        assert_eq!(field(&pin_change_json(&stored, "2468", "12"), "error"), "bad_length");
        let rm = pin_change_json(&stored, "2468", "");
        assert_eq!(field(&rm, "ok"), "true");
        assert_eq!(field(&rm, "value"), "");
    }
}
