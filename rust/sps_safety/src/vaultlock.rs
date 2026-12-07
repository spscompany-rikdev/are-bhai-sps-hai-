//! Password-vault LOCK: parity with the Python browser's `sps_vault.py`.
//!
//! * The lock is a gate in front of the saved passwords (they are encrypted with a separate key, see `vaultkey.rs`).
//! * Password: at least 6 characters, stored only as an Argon2id hash.
//! * 5 wrong passwords in a row -> the next try must wait 30 seconds.
//! * One-time code: 6 digits, valid 5 minutes, 5 tries, works once, a new one may be asked for after 20 seconds.
//!   Setting, changing or removing-by-"forgot" needs a verified code; the grant lasts as long as the code would have.
//! * "Forgot password": a verified code switches the lock OFF. The saved passwords are kept.
//!
//! This module never reads a clock, a file or the operating system: the caller passes `now` (seconds, monotonic) and stores
//! the record text. A damaged record fails CLOSED (the vault stays locked; only the one-time-code flow can switch it off).
use crate::secret::{ct_eq, wipe_bytes, wipe_string};
use crate::vault::{b64d, b64e};
use argon2::{Algorithm, Argon2, Params, Version};

pub const PW_MIN: usize = 6;
pub const PW_MAX: usize = 256;
pub const FAILS_BEFORE_WAIT: u32 = 5;
pub const WAIT_AFTER_FAILS: u64 = 30;
pub const OTP_LIFETIME: u64 = 300;
pub const OTP_TRIES: u32 = 5;
pub const OTP_RESEND_WAIT: u64 = 20;
const RECORD_PREFIX: &str = "SPSLOCK1";

/// Argon2id cost. Stored inside the record, so it can be raised later without breaking old records.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Costs {
    pub m_kib: u32,
    pub t: u32,
    pub p: u32,
}
impl Costs {
    pub const PASSWORD: Costs = Costs { m_kib: 19 * 1024, t: 2, p: 1 };
    pub const CODE: Costs = Costs { m_kib: 8 * 1024, t: 1, p: 1 };
    /// Smallest legal cost: only for unit tests.
    pub const TEST: Costs = Costs { m_kib: 8, t: 1, p: 1 };
    fn valid(&self) -> bool {
        (8..=262_144).contains(&self.m_kib) && (1..=10).contains(&self.t) && (1..=4).contains(&self.p)
    }
}

pub(crate) fn hash(secret: &[u8], salt: &[u8], c: Costs) -> Option<[u8; 32]> {
    if !c.valid() {
        return None;
    }
    let params = Params::new(c.m_kib, c.t, c.p, Some(32)).ok()?;
    let mut out = [0u8; 32];
    Argon2::new(Algorithm::Argon2id, Version::V0x13, params).hash_password_into(secret, salt, &mut out).ok()?;
    Some(out)
}

pub(crate) fn random(buf: &mut [u8]) -> bool {
    getrandom::getrandom(buf).is_ok()
}

#[derive(Clone)]
struct Record {
    costs: Costs,
    salt: [u8; 16],
    hash: [u8; 32],
}

impl Record {
    fn to_text(&self) -> String {
        format!("{}$m={},t={},p={}${}${}", RECORD_PREFIX, self.costs.m_kib, self.costs.t, self.costs.p, b64e(&self.salt), b64e(&self.hash))
    }
    fn parse(text: &str) -> Option<Record> {
        let parts: Vec<&str> = text.trim().split('$').collect();
        if parts.len() != 4 || parts[0] != RECORD_PREFIX {
            return None;
        }
        let (mut m, mut t, mut p) = (None, None, None);
        for kv in parts[1].split(',') {
            let (k, v) = kv.split_once('=')?;
            let v: u32 = v.parse().ok()?;
            match k {
                "m" => m = Some(v),
                "t" => t = Some(v),
                "p" => p = Some(v),
                _ => return None,
            }
        }
        let costs = Costs { m_kib: m?, t: t?, p: p? };
        if !costs.valid() {
            return None; // a tampered record must not be able to make us allocate gigabytes
        }
        let salt: [u8; 16] = b64d(parts[2])?.try_into().ok()?;
        let hash: [u8; 32] = b64d(parts[3])?.try_into().ok()?;
        Some(Record { costs, salt, hash })
    }
}

struct Otp {
    salt: [u8; 16],
    hash: [u8; 32],
    expires: u64,
    tries: u32,
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum Verify {
    Ok,
    Wrong,
    /// Too many wrong tries: seconds still to wait (the password was not even checked).
    Wait(u64),
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum SetError {
    TooShort,
    TooLong,
    /// A password is set and the vault is still locked.
    Locked,
    /// No verified one-time code (or it is older than 5 minutes).
    NeedsCode,
    Internal,
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum RemoveError {
    NotAllowed,
    Wrong,
    Wait(u64),
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum OtpResult {
    Ok,
    Wrong,
    Expired,
    Locked,
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub struct Status {
    pub set: bool,
    pub unlocked: bool,
    pub wait: u64,
    pub code_wait: u64,
}

pub struct Session {
    pw_costs: Costs,
    code_costs: Costs,
    record: Option<Record>,
    set: bool, // true also when the stored record is damaged (fail closed)
    unlocked: bool,
    fails: u32,
    wait_until: u64,
    otp: Option<Otp>,
    otp_sent: Option<u64>,
    grant_until: u64,
}

impl Session {
    pub fn new(pw_costs: Costs, code_costs: Costs) -> Session {
        Session { pw_costs, code_costs, record: None, set: false, unlocked: true, fails: 0, wait_until: 0, otp: None, otp_sent: None, grant_until: 0 }
    }

    /// Loads the stored record text ("" = no lock). Returns false when text was given but is damaged: the vault then stays locked.
    pub fn load(&mut self, text: &str) -> bool {
        self.fails = 0;
        self.wait_until = 0;
        self.otp = None;
        self.otp_sent = None;
        self.grant_until = 0;
        if text.trim().is_empty() {
            self.record = None;
            self.set = false;
            self.unlocked = true;
            return true;
        }
        self.set = true;
        self.unlocked = false;
        match Record::parse(text) {
            Some(r) => {
                self.record = Some(r);
                true
            }
            None => {
                self.record = None;
                false
            }
        }
    }

    pub fn is_set(&self) -> bool {
        self.set
    }
    pub fn needs_unlock(&self) -> bool {
        self.set && !self.unlocked
    }
    fn wait_left(&self, now: u64) -> u64 {
        self.wait_until.saturating_sub(now)
    }
    fn code_wait_left(&self, now: u64) -> u64 {
        match self.otp_sent {
            Some(t) => (t + OTP_RESEND_WAIT).saturating_sub(now),
            None => 0,
        }
    }
    fn grant_ok(&self, now: u64) -> bool {
        self.grant_until != 0 && now <= self.grant_until
    }

    pub fn status(&self, now: u64) -> Status {
        Status { set: self.set, unlocked: self.unlocked, wait: self.wait_left(now), code_wait: self.code_wait_left(now) }
    }

    /// Checks the password. With no lock set it is always Ok.
    pub fn verify(&mut self, pw: &str, now: u64) -> Verify {
        if !self.set {
            return Verify::Ok;
        }
        let w = self.wait_left(now);
        if w > 0 {
            return Verify::Wait(w);
        }
        let good = match &self.record {
            Some(r) if pw.chars().count() <= PW_MAX => match hash(pw.as_bytes(), &r.salt, r.costs) {
                Some(mut h) => {
                    let eq = ct_eq(&h, &r.hash);
                    wipe_bytes(&mut h);
                    eq
                }
                None => false,
            },
            _ => false,
        };
        if good {
            self.unlocked = true;
            self.fails = 0;
            Verify::Ok
        } else {
            self.fails += 1;
            if self.fails >= FAILS_BEFORE_WAIT {
                self.fails = 0;
                self.wait_until = now + WAIT_AFTER_FAILS;
            }
            Verify::Wrong
        }
    }

    /// Sets or changes the password. Needs a verified one-time code, and the vault must be open if a password already exists.
    /// Returns the record text to store.
    pub fn set_password(&mut self, pw: &str, now: u64) -> Result<String, SetError> {
        let n = pw.chars().count();
        if n < PW_MIN {
            return Err(SetError::TooShort);
        }
        if n > PW_MAX {
            return Err(SetError::TooLong);
        }
        if self.set && !self.unlocked {
            return Err(SetError::Locked);
        }
        if !self.grant_ok(now) {
            return Err(SetError::NeedsCode);
        }
        let mut salt = [0u8; 16];
        if !random(&mut salt) {
            return Err(SetError::Internal);
        }
        let h = hash(pw.as_bytes(), &salt, self.pw_costs).ok_or(SetError::Internal)?;
        let rec = Record { costs: self.pw_costs, salt, hash: h };
        let text = rec.to_text();
        self.record = Some(rec);
        self.set = true;
        self.unlocked = true;
        self.fails = 0;
        self.wait_until = 0;
        self.grant_until = 0; // a code is good for one change
        Ok(text)
    }

    /// Switches the lock off. Allowed after a verified one-time code ("forgot password") or with the right current password while open.
    pub fn remove(&mut self, pw: &str, now: u64) -> Result<(), RemoveError> {
        if !self.set {
            return Ok(());
        }
        if !self.grant_ok(now) {
            if !self.unlocked {
                return Err(RemoveError::NotAllowed);
            }
            match self.verify(pw, now) {
                Verify::Ok => {}
                Verify::Wrong => return Err(RemoveError::Wrong),
                Verify::Wait(w) => return Err(RemoveError::Wait(w)),
            }
        }
        self.record = None;
        self.set = false;
        self.unlocked = true;
        self.fails = 0;
        self.wait_until = 0;
        // the grant stays: after "forgot password" the user may choose a new password right away without a second code
        Ok(())
    }

    pub fn lock(&mut self) {
        if self.set {
            self.unlocked = false;
        }
    }

    /// Makes a new code. Err(seconds) when asked again too fast. The code is returned ONLY to the caller (it goes to a notification).
    pub fn otp_new(&mut self, now: u64) -> Result<String, u64> {
        let w = self.code_wait_left(now);
        if w > 0 {
            return Err(w);
        }
        let code = match random_code() {
            Some(c) => c,
            None => return Err(1),
        };
        let mut salt = [0u8; 16];
        if !random(&mut salt) {
            return Err(1);
        }
        let h = match hash(code.as_bytes(), &salt, self.code_costs) {
            Some(h) => h,
            None => return Err(1),
        };
        self.otp = Some(Otp { salt, hash: h, expires: now + OTP_LIFETIME, tries: 0 });
        self.otp_sent = Some(now);
        Ok(code)
    }

    /// The code could not be shown (notifications are off): forget it so it is not valid anywhere.
    pub fn otp_cancel(&mut self) {
        self.otp = None;
        self.otp_sent = None;
    }

    pub fn otp_check(&mut self, code: &str, now: u64) -> OtpResult {
        let code_costs = self.code_costs;
        let (result, clear) = match self.otp.as_mut() {
            None => (OtpResult::Expired, false),
            Some(o) if now > o.expires => (OtpResult::Expired, false),
            Some(o) if o.tries >= OTP_TRIES => (OtpResult::Locked, true),
            Some(o) => {
                o.tries += 1;
                let typed = code.trim();
                let good = typed.len() == 6 && typed.bytes().all(|b| b.is_ascii_digit()) && match hash(typed.as_bytes(), &o.salt, code_costs) {
                    Some(mut h) => {
                        let eq = ct_eq(&h, &o.hash);
                        wipe_bytes(&mut h);
                        eq
                    }
                    None => false,
                };
                if good {
                    (OtpResult::Ok, true)
                } else if o.tries >= OTP_TRIES {
                    (OtpResult::Locked, true)
                } else {
                    (OtpResult::Wrong, false)
                }
            }
        };
        if result == OtpResult::Ok {
            self.otp = None; // a code works once
            self.grant_until = now + OTP_LIFETIME;
        } else if clear {
            self.otp = None;
            self.otp_sent = None; // after "locked" a new code may be asked for at once
        }
        result
    }
}

/// Six digits, uniformly distributed (rejection sampling, no modulo bias).
fn random_code() -> Option<String> {
    for _ in 0..16 {
        let mut b = [0u8; 4];
        if !random(&mut b) {
            return None;
        }
        let v = u32::from_le_bytes(b);
        if v < 4_294_000_000 {
            return Some(format!("{:06}", v % 1_000_000));
        }
    }
    None
}

/// Wipes a password string after use.
pub fn wipe(pw: &mut String) {
    wipe_string(pw);
}

#[cfg(test)]
mod tests {
    use super::*;

    fn session() -> Session {
        Session::new(Costs::TEST, Costs::TEST)
    }
    /// Asks for a code and types it correctly (the "verified one-time code" step).
    fn grant(s: &mut Session, now: u64) {
        let code = s.otp_new(now).expect("a code");
        assert_eq!(s.otp_check(&code, now), OtpResult::Ok);
    }
    fn with_password(pw: &str, t: u64) -> (Session, String) {
        let mut s = session();
        grant(&mut s, t);
        let rec = s.set_password(pw, t).expect("set");
        (s, rec)
    }

    // ---------- password ----------
    #[test]
    fn set_verify_and_persist() {
        let (mut s, rec) = with_password("hunter22", 100);
        assert!(s.is_set() && !s.needs_unlock());
        assert!(rec.starts_with("SPSLOCK1$m=8,t=1,p=1$"));
        let mut s2 = session();
        assert!(s2.load(&rec));
        assert!(s2.is_set() && s2.needs_unlock());
        assert_eq!(s2.verify("wrong-one", 200), Verify::Wrong);
        assert!(s2.needs_unlock());
        assert_eq!(s2.verify("hunter22", 200), Verify::Ok);
        assert!(!s2.needs_unlock());
        s.lock();
        assert!(s.needs_unlock());
    }

    #[test]
    fn without_a_lock_everything_is_open() {
        let mut s = session();
        assert!(!s.is_set() && !s.needs_unlock());
        assert_eq!(s.verify("anything", 5), Verify::Ok);
        assert!(s.load(""));
        assert!(s.load("   "));
        assert!(!s.is_set());
        s.lock();
        assert!(!s.needs_unlock(), "locking without a password does nothing");
    }

    #[test]
    fn password_length_rules() {
        let mut s = session();
        grant(&mut s, 1);
        assert_eq!(s.set_password("12345", 1), Err(SetError::TooShort));
        assert_eq!(s.set_password("", 1), Err(SetError::TooShort));
        assert_eq!(s.set_password(&"x".repeat(257), 1), Err(SetError::TooLong));
        assert!(s.set_password("123456", 1).is_ok(), "6 characters is allowed");
        let mut s = session();
        grant(&mut s, 1);
        assert!(s.set_password(&"x".repeat(256), 1).is_ok(), "256 characters is allowed");
        let mut s = session();
        grant(&mut s, 1);
        assert!(s.set_password("äöü€😀", 1).is_err(), "5 characters, even though they are more than 5 bytes");
        assert!(s.set_password("äöü€😀!", 1).is_ok(), "6 characters counted as characters");
    }

    #[test]
    fn setting_a_password_needs_a_verified_code() {
        let mut s = session();
        assert_eq!(s.set_password("hunter22", 10), Err(SetError::NeedsCode));
        let code = s.otp_new(10).unwrap();
        assert_eq!(s.set_password("hunter22", 10), Err(SetError::NeedsCode), "a code that was only sent is not enough");
        assert_eq!(s.otp_check(&code, 11), OtpResult::Ok);
        assert!(s.set_password("hunter22", 12).is_ok());
    }

    #[test]
    fn code_grant_lasts_five_minutes_and_one_change() {
        let mut s = session();
        grant(&mut s, 1000);
        assert_eq!(s.set_password("hunter22", 1000 + OTP_LIFETIME + 1), Err(SetError::NeedsCode), "grant expired");
        assert!(s.set_password("hunter22", 1000 + OTP_LIFETIME).is_ok(), "still valid on the last second");
        assert_eq!(s.set_password("another-pw", 1001), Err(SetError::NeedsCode), "one code = one change");
        grant(&mut s, 2000);
        assert!(s.set_password("another-pw", 2001).is_ok(), "changing the password with a fresh code");
        assert_eq!(s.verify("another-pw", 2002), Verify::Ok);
    }

    #[test]
    fn cannot_change_while_locked() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        grant(&mut s, 20);
        assert_eq!(s.set_password("new-secret", 21), Err(SetError::Locked));
        assert_eq!(s.verify("hunter22", 22), Verify::Ok);
        assert!(s.set_password("new-secret", 23).is_ok());
        assert_eq!(s.verify("new-secret", 24), Verify::Ok);
    }

    #[test]
    fn same_password_gets_a_different_salt_every_time() {
        let (_, a) = with_password("hunter22", 1);
        let (_, b) = with_password("hunter22", 1);
        assert_ne!(a, b);
    }

    // ---------- lockout ----------
    #[test]
    fn five_wrong_tries_cost_thirty_seconds() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        for i in 0..4 {
            assert_eq!(s.verify("nope-nope", 100), Verify::Wrong, "try {}", i + 1);
            assert_eq!(s.status(100).wait, 0, "no wait before the 5th wrong try");
        }
        assert_eq!(s.verify("nope-nope", 100), Verify::Wrong);
        assert_eq!(s.status(100).wait, 30);
        // the right password is refused during the wait and is not even checked
        assert_eq!(s.verify("hunter22", 100), Verify::Wait(30));
        assert_eq!(s.verify("hunter22", 115), Verify::Wait(15));
        assert_eq!(s.verify("hunter22", 129), Verify::Wait(1));
        assert!(s.needs_unlock());
        assert_eq!(s.verify("hunter22", 130), Verify::Ok, "free again after exactly 30 seconds");
        assert_eq!(s.status(130).wait, 0);
    }

    #[test]
    fn tries_during_the_wait_are_not_counted() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        for _ in 0..5 {
            s.verify("bad-bad", 50);
        }
        for t in 51..80 {
            assert!(matches!(s.verify("bad-bad", t), Verify::Wait(_)));
        }
        // after the wait the counter starts from zero: four more wrong tries do not trigger a new wait
        for _ in 0..4 {
            assert_eq!(s.verify("bad-bad", 80), Verify::Wrong);
        }
        assert_eq!(s.status(80).wait, 0);
        assert_eq!(s.verify("bad-bad", 80), Verify::Wrong);
        assert_eq!(s.status(80).wait, 30, "the 5th wrong try after the wait starts the next one");
    }

    #[test]
    fn a_right_password_resets_the_counter() {
        let (mut s, _) = with_password("hunter22", 10);
        s.lock();
        for _ in 0..4 {
            s.verify("bad-bad", 20);
        }
        assert_eq!(s.verify("hunter22", 20), Verify::Ok);
        s.lock();
        for _ in 0..4 {
            assert_eq!(s.verify("bad-bad", 21), Verify::Wrong);
        }
        assert_eq!(s.status(21).wait, 0, "4 + success + 4 is not 5 in a row");
    }

    #[test]
    fn overlong_guess_is_wrong_and_cheap() {
        let (mut s, _) = with_password("hunter22", 10);
        s.lock();
        assert_eq!(s.verify(&"y".repeat(10_000), 11), Verify::Wrong);
    }

    // ---------- remove / forgot ----------
    #[test]
    fn remove_with_the_current_password() {
        let (mut s, _) = with_password("hunter22", 10);
        assert_eq!(s.remove("wrong-pw", 11), Err(RemoveError::Wrong));
        assert!(s.is_set());
        assert_eq!(s.remove("hunter22", 12), Ok(()));
        assert!(!s.is_set() && !s.needs_unlock());
        assert_eq!(s.remove("", 13), Ok(()), "removing a lock that is not there is fine");
    }

    #[test]
    fn remove_while_locked_needs_the_forgot_code() {
        let (mut s, _) = with_password("hunter22", 10);
        s.lock();
        assert_eq!(s.remove("hunter22", 11), Err(RemoveError::NotAllowed), "locked: even the right password cannot remove it");
        assert!(s.is_set());
    }

    #[test]
    fn wrong_passwords_in_remove_count_towards_the_wait() {
        let (mut s, _) = with_password("hunter22", 10);
        for i in 0..5 {
            assert_eq!(s.remove("bad-bad", 20), Err(RemoveError::Wrong), "wrong try {}", i + 1);
        }
        assert_eq!(s.status(20).wait, 30);
        assert_eq!(s.remove("hunter22", 21), Err(RemoveError::Wait(29)), "the right password is refused during the wait");
        assert!(s.is_set());
        assert_eq!(s.remove("hunter22", 50), Ok(()));
    }

    #[test]
    fn forgot_password_switches_the_lock_off_and_allows_a_new_one() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        assert!(s.needs_unlock());
        grant(&mut s, 500); // "forgot password": the code arrives as a notification and is typed in
        assert_eq!(s.remove("", 501), Ok(()));
        assert!(!s.is_set() && !s.needs_unlock(), "lock is off; the saved passwords are kept by the caller");
        // choosing a new password right away needs no second code ...
        let new_rec = s.set_password("brand-new-pw", 510).expect("set after reset");
        assert!(s.is_set());
        // ... but only once
        assert_eq!(s.set_password("third-one", 511), Err(SetError::NeedsCode));
        let mut s3 = session();
        s3.load(&new_rec);
        assert_eq!(s3.verify("hunter22", 600), Verify::Wrong, "the old password no longer works");
        assert_eq!(s3.verify("brand-new-pw", 600), Verify::Ok);
    }

    #[test]
    fn forgot_password_without_a_code_does_nothing() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        s.otp_new(100).unwrap(); // only asked for, never verified
        assert_eq!(s.remove("", 101), Err(RemoveError::NotAllowed));
        assert!(s.needs_unlock());
    }

    // ---------- damaged or hostile records ----------
    #[test]
    fn a_damaged_record_fails_closed() {
        for bad in ["garbage", "{\"salt\":1}", "SPSLOCK1", "SPSLOCK1$m=8,t=1,p=1$AAAA$BBBB", "OTHER$m=8,t=1,p=1$AAAAAAAAAAAAAAAAAAAAAA==$AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="] {
            let mut s = session();
            assert!(!s.load(bad), "load must report damage for {:?}", bad);
            assert!(s.is_set() && s.needs_unlock(), "a damaged record must NOT open the vault: {:?}", bad);
            assert_eq!(s.verify("", 1), Verify::Wrong);
            assert_eq!(s.verify("anything", 1), Verify::Wrong);
        }
    }

    #[test]
    fn a_damaged_record_can_still_be_cleared_with_the_code() {
        let mut s = session();
        s.load("garbage");
        grant(&mut s, 7);
        assert_eq!(s.remove("", 8), Ok(()));
        assert!(!s.is_set());
    }

    #[test]
    fn a_tampered_cost_cannot_make_us_allocate_gigabytes() {
        let (_, rec) = with_password("hunter22", 1);
        let evil = rec.replacen("m=8,", "m=4000000000,", 1);
        let mut s = session();
        assert!(!s.load(&evil));
        assert!(s.needs_unlock());
        for bad in ["m=7,t=1,p=1", "m=8,t=0,p=1", "m=8,t=11,p=1", "m=8,t=1,p=0", "m=8,t=1,p=5", "m=8,t=1", "m=8,t=1,p=1,x=2", "m=a,t=1,p=1"] {
            let parts: Vec<&str> = rec.split('$').collect();
            let text = format!("{}${}${}${}", parts[0], bad, parts[2], parts[3]);
            assert!(!session().load(&text), "{}", bad);
        }
    }

    #[test]
    fn a_record_with_wrong_lengths_is_refused() {
        let (_, rec) = with_password("hunter22", 1);
        let parts: Vec<&str> = rec.split('$').collect();
        assert!(!session().load(&format!("{}${}${}${}", parts[0], parts[1], b64e(&[1u8; 15]), parts[3])));
        assert!(!session().load(&format!("{}${}${}${}", parts[0], parts[1], parts[2], b64e(&[1u8; 33]))));
        assert!(!session().load(&format!("{}${}${}${}$extra", parts[0], parts[1], parts[2], parts[3])));
        assert!(session().load(&rec), "the untouched record is fine");
    }

    // ---------- one-time code ----------
    #[test]
    fn code_is_six_digits_and_works_once() {
        let mut s = session();
        let code = s.otp_new(1000).unwrap();
        assert_eq!(code.len(), 6);
        assert!(code.bytes().all(|b| b.is_ascii_digit()));
        assert_eq!(s.otp_check(&code, 1001), OtpResult::Ok);
        assert_eq!(s.otp_check(&code, 1002), OtpResult::Expired, "a used code is gone");
    }

    #[test]
    fn five_wrong_tries_lock_the_code_and_allow_a_new_one_at_once() {
        let mut s = session();
        let code = s.otp_new(1000).unwrap();
        let wrong = if code == "000000" { "111111" } else { "000000" };
        for i in 1..5 {
            assert_eq!(s.otp_check(wrong, 1001), OtpResult::Wrong, "wrong try {}", i);
        }
        assert_eq!(s.otp_check(wrong, 1001), OtpResult::Locked, "the 5th wrong try locks it");
        assert_eq!(s.otp_check(&code, 1002), OtpResult::Expired, "even the right code no longer works");
        assert_eq!(s.status(1002).code_wait, 0, "a new code may be asked for immediately");
        let c2 = s.otp_new(1002).expect("new code right after locking");
        assert_eq!(s.otp_check(&c2, 1003), OtpResult::Ok);
    }

    #[test]
    fn the_right_code_on_the_fifth_try_still_works() {
        let mut s = session();
        let code = s.otp_new(1).unwrap();
        let wrong = if code == "000000" { "111111" } else { "000000" };
        for _ in 0..4 {
            assert_eq!(s.otp_check(wrong, 2), OtpResult::Wrong);
        }
        assert_eq!(s.otp_check(&code, 2), OtpResult::Ok);
    }

    #[test]
    fn code_expires_after_five_minutes() {
        let mut s = session();
        let code = s.otp_new(1000).unwrap();
        assert_eq!(s.otp_check(&code, 1000 + OTP_LIFETIME + 1), OtpResult::Expired);
        let c2 = s.otp_new(2000).unwrap();
        assert_eq!(s.otp_check(&c2, 2000 + OTP_LIFETIME), OtpResult::Ok, "valid until the last second");
    }

    #[test]
    fn no_code_means_expired() {
        let mut s = session();
        assert_eq!(s.otp_check("123456", 5), OtpResult::Expired);
    }

    #[test]
    fn a_new_code_needs_twenty_seconds_and_replaces_the_old_one() {
        let mut s = session();
        let c1 = s.otp_new(1000).unwrap();
        assert_eq!(s.otp_new(1000), Err(20));
        assert_eq!(s.otp_new(1019), Err(1));
        assert_eq!(s.status(1010).code_wait, 10);
        let c2 = s.otp_new(1020).expect("allowed after 20 seconds");
        if c1 != c2 {
            assert_eq!(s.otp_check(&c1, 1021), OtpResult::Wrong, "the first code is replaced");
        }
        assert_eq!(s.otp_check(&c2, 1022), OtpResult::Ok);
    }

    #[test]
    fn cancelled_code_is_void_and_can_be_asked_again_at_once() {
        let mut s = session();
        let code = s.otp_new(1000).unwrap();
        s.otp_cancel(); // notifications are off: the code was shown nowhere
        assert_eq!(s.otp_check(&code, 1001), OtpResult::Expired);
        assert!(s.otp_new(1001).is_ok());
    }

    #[test]
    fn code_input_is_trimmed_and_strictly_checked() {
        let mut s = session();
        let code = s.otp_new(1).unwrap();
        assert_eq!(s.otp_check("12 34 56", 2), OtpResult::Wrong);
        assert_eq!(s.otp_check("", 2), OtpResult::Wrong);
        assert_eq!(s.otp_check("１２３４５６", 2), OtpResult::Wrong, "full-width digits are not accepted");
        assert_eq!(s.otp_check(&format!("  {}\n", code), 2), OtpResult::Ok, "spaces around the code are ignored");
    }

    #[test]
    fn codes_look_random() {
        let mut s = session();
        let mut seen = std::collections::HashSet::new();
        let mut t = 0u64;
        for _ in 0..60 {
            let c = s.otp_new(t).unwrap();
            assert_eq!(c.len(), 6);
            seen.insert(c);
            t += OTP_RESEND_WAIT;
        }
        assert!(seen.len() >= 55, "only {} different codes in 60", seen.len());
    }

    #[test]
    fn random_code_has_leading_zeros_and_stays_in_range() {
        for _ in 0..200 {
            let c = random_code().unwrap();
            assert_eq!(c.len(), 6);
            assert!(c.parse::<u32>().unwrap() < 1_000_000);
        }
    }

    #[test]
    fn verifying_the_code_does_not_unlock_the_vault() {
        let (_, rec) = with_password("hunter22", 10);
        let mut s = session();
        s.load(&rec);
        grant(&mut s, 50);
        assert!(s.needs_unlock(), "a code alone never opens the saved passwords; it only allows removing or changing the lock");
    }

    #[test]
    fn load_resets_all_state() {
        let (mut s, rec) = with_password("hunter22", 10);
        s.lock();
        for _ in 0..5 {
            s.verify("bad-bad", 20);
        }
        grant(&mut s, 40);
        assert!(s.load(&rec));
        let st = s.status(41);
        assert!(st.set && !st.unlocked && st.wait == 0 && st.code_wait == 0);
        assert_eq!(s.set_password("new-secret", 41), Err(SetError::Locked));
        s.verify("hunter22", 41);
        assert_eq!(s.set_password("new-secret", 41), Err(SetError::NeedsCode), "the earlier grant is gone after load");
    }
}
