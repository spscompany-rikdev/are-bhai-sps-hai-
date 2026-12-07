//! Safe-video-player PIN (parity with the Python browser's `sps_pin_make` / `sps_pin_check` and its set/change/remove flow).
//! 4 to 12 characters. Only a salted Argon2id hash is stored. Format: `SPSPIN1$m=..,t=..,p=..$<salt>$<hash>`.
use crate::secret::{ct_eq, wipe_bytes};
use crate::vault::{b64d, b64e};
use crate::vaultlock::{hash, random, Costs};

pub const PIN_MIN: usize = 4;
pub const PIN_MAX: usize = 12;
const PREFIX: &str = "SPSPIN1";

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum PinError {
    /// The current PIN typed for a change is wrong.
    WrongCurrent,
    /// The new PIN is not 4 to 12 characters.
    BadLength,
    Internal,
}

pub fn make_with(pin: &str, costs: Costs) -> Option<String> {
    let n = pin.chars().count();
    if !(PIN_MIN..=PIN_MAX).contains(&n) {
        return None;
    }
    let mut salt = [0u8; 16];
    if !random(&mut salt) {
        return None;
    }
    let mut h = hash(pin.as_bytes(), &salt, costs)?;
    let text = format!("{}$m={},t={},p={}${}${}", PREFIX, costs.m_kib, costs.t, costs.p, b64e(&salt), b64e(&h));
    wipe_bytes(&mut h);
    Some(text)
}

pub fn make(pin: &str) -> Option<String> {
    make_with(pin, Costs::PASSWORD)
}

/// True when `pin` matches the stored hash. A damaged or empty stored value never matches.
pub fn check(stored: &str, pin: &str) -> bool {
    let parts: Vec<&str> = stored.trim().split('$').collect();
    if parts.len() != 4 || parts[0] != PREFIX || pin.chars().count() > PIN_MAX {
        return false;
    }
    let mut kv = [None::<u32>; 3];
    for item in parts[1].split(',') {
        let Some((k, v)) = item.split_once('=') else { return false };
        let Ok(v) = v.parse::<u32>() else { return false };
        match k {
            "m" => kv[0] = Some(v),
            "t" => kv[1] = Some(v),
            "p" => kv[2] = Some(v),
            _ => return false,
        }
    }
    let (Some(m), Some(t), Some(p)) = (kv[0], kv[1], kv[2]) else { return false };
    let Some(salt) = b64d(parts[2]) else { return false };
    let Some(want) = b64d(parts[3]) else { return false };
    if salt.len() != 16 || want.len() != 32 {
        return false;
    }
    match hash(pin.as_bytes(), &salt, Costs { m_kib: m, t, p }) {
        Some(mut h) => {
            let eq = ct_eq(&h, &want);
            wipe_bytes(&mut h);
            eq
        }
        None => false,
    }
}

/// The set / change / remove flow. `stored` is the current value ("" = no PIN). An empty `new_pin` removes the PIN.
/// Returns the value to store ("" when removed).
pub fn change_with(stored: &str, current: &str, new_pin: &str, costs: Costs) -> Result<String, PinError> {
    if !stored.trim().is_empty() && !check(stored, current) {
        return Err(PinError::WrongCurrent);
    }
    if new_pin.is_empty() {
        return Ok(String::new());
    }
    make_with(new_pin, costs).ok_or(PinError::BadLength)
}

pub fn change(stored: &str, current: &str, new_pin: &str) -> Result<String, PinError> {
    change_with(stored, current, new_pin, Costs::PASSWORD)
}

#[cfg(test)]
mod tests {
    use super::*;

    const C: Costs = Costs::TEST;

    #[test]
    fn make_and_check() {
        let s = make_with("1234", C).unwrap();
        assert!(s.starts_with("SPSPIN1$m=8,t=1,p=1$"));
        assert!(check(&s, "1234"));
        assert!(!check(&s, "1235"));
        assert!(!check(&s, ""));
        assert!(!check(&s, "12345"));
        assert!(!check(&s, &"1".repeat(500)));
    }

    #[test]
    fn length_rules_count_characters() {
        assert!(make_with("123", C).is_none());
        assert!(make_with("", C).is_none());
        assert!(make_with("1234", C).is_some());
        assert!(make_with("123456789012", C).is_some());
        assert!(make_with("1234567890123", C).is_none());
        assert!(make_with("äöüß", C).is_some(), "4 characters, 8 bytes");
        assert!(make_with("äöü", C).is_none());
    }

    #[test]
    fn every_hash_has_its_own_salt() {
        assert_ne!(make_with("1234", C).unwrap(), make_with("1234", C).unwrap());
    }

    #[test]
    fn damaged_values_never_match() {
        let good = make_with("1234", C).unwrap();
        let parts: Vec<&str> = good.split('$').collect();
        for bad in [
            String::new(),
            "pbkdf2$00$00".to_string(),
            "SPSPIN1".to_string(),
            format!("SPSPIN1$m=8,t=1,p=1${}", parts[2]),
            format!("OTHER$m=8,t=1,p=1${}${}", parts[2], parts[3]),
            format!("SPSPIN1$m=x,t=1,p=1${}${}", parts[2], parts[3]),
            format!("SPSPIN1$m=8,t=1${}${}", parts[2], parts[3]),
            format!("SPSPIN1$m=8,t=1,p=1,q=1${}${}", parts[2], parts[3]),
            format!("SPSPIN1$m=999999999,t=1,p=1${}${}", parts[2], parts[3]),
            format!("SPSPIN1$m=8,t=1,p=1${}${}", b64e(&[1u8; 5]), parts[3]),
            format!("SPSPIN1$m=8,t=1,p=1${}${}", parts[2], b64e(&[1u8; 5])),
            format!("SPSPIN1$m=8,t=1,p=1$!!!${}", parts[3]),
        ] {
            assert!(!check(&bad, "1234"), "{:?}", bad);
        }
        assert!(check(&good, "1234"));
    }

    #[test]
    fn change_flow() {
        // first PIN: nothing stored, so no current PIN is asked for
        let p1 = change_with("", "", "4321", C).unwrap();
        assert!(check(&p1, "4321"));
        // changing needs the current PIN
        assert_eq!(change_with(&p1, "0000", "9999", C), Err(PinError::WrongCurrent));
        assert_eq!(change_with(&p1, "", "9999", C), Err(PinError::WrongCurrent));
        let p2 = change_with(&p1, "4321", "987654", C).unwrap();
        assert!(check(&p2, "987654") && !check(&p2, "4321"));
        // a bad length is refused (after the current PIN was accepted)
        assert_eq!(change_with(&p2, "987654", "12", C), Err(PinError::BadLength));
        assert_eq!(change_with(&p2, "987654", &"9".repeat(13), C), Err(PinError::BadLength));
        // the wrong current PIN is reported first
        assert_eq!(change_with(&p2, "bad!", "12", C), Err(PinError::WrongCurrent));
        // an empty new PIN removes it; removing needs the current one too
        assert_eq!(change_with(&p2, "nope", "", C), Err(PinError::WrongCurrent));
        assert_eq!(change_with(&p2, "987654", "", C), Ok(String::new()));
        assert_eq!(change_with("", "", "", C), Ok(String::new()), "nothing stored and nothing asked: still empty");
        // a damaged stored value counts as "a PIN exists that nobody can match"
        assert_eq!(change_with("garbage", "1234", "5678", C), Err(PinError::WrongCurrent));
    }

    #[test]
    fn production_costs_work_end_to_end() {
        let s = make("2468").unwrap();
        assert!(s.contains("m=19456,t=2,p=1"));
        assert!(check(&s, "2468") && !check(&s, "2469"));
        let n = change(&s, "2468", "13579").unwrap();
        assert!(check(&n, "13579"));
    }
}
