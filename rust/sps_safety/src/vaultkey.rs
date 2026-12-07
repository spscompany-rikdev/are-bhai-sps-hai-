//! Data key for the saved passwords (parity with the Python browser's `_SecretBox`).
//!
//! * One random 256-bit key per profile, kept in a key file. On Windows the caller wraps it with DPAPI (`DPAPI1:`),
//!   elsewhere the file is made readable by the owner only (`RAW1:`). This module only knows the file FORMAT; the operating-system call
//!   itself is made by the C++ platform layer.
//! * Passwords are sealed with ChaCha20-Poly1305 (authenticated: tampering is detected). Token: `sps2:` + base64(nonce || ciphertext+tag).
use crate::secret::{wipe_bytes, Key32};
use crate::vault::{b64d, b64e};
use chacha20poly1305::{
    aead::{Aead, KeyInit, Payload},
    ChaCha20Poly1305, Key, Nonce,
};

const TOKEN_PREFIX: &str = "sps2:";
const AAD: &[u8] = b"sps-vault-v2";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum KeyKind {
    Dpapi,
    Raw,
}

impl KeyKind {
    pub fn tag(self) -> &'static str {
        match self {
            KeyKind::Dpapi => "DPAPI1",
            KeyKind::Raw => "RAW1",
        }
    }
}

/// A new random key as base64 (32 bytes).
pub fn new_key() -> Option<String> {
    let mut k = [0u8; 32];
    if getrandom::getrandom(&mut k).is_err() {
        return None;
    }
    let s = b64e(&k);
    wipe_bytes(&mut k);
    Some(s)
}

fn key_from_b64(s: &str) -> Option<Key32> {
    let mut v = b64d(s)?;
    if v.len() != 32 {
        wipe_bytes(&mut v);
        return None;
    }
    let mut a = [0u8; 32];
    a.copy_from_slice(&v);
    wipe_bytes(&mut v);
    Some(Key32(a))
}

/// Text for the key file: `DPAPI1:<base64>` or `RAW1:<base64>`.
pub fn key_file_encode(kind: KeyKind, payload: &[u8]) -> String {
    format!("{}:{}", kind.tag(), b64e(payload))
}

/// Reads the key file text. A RAW1 payload must be exactly 32 bytes. Returns the kind and the payload bytes.
pub fn key_file_decode(text: &str) -> Option<(KeyKind, Vec<u8>)> {
    let t = text.trim();
    let (kind, rest) = if let Some(r) = t.strip_prefix("DPAPI1:") {
        (KeyKind::Dpapi, r)
    } else {
        let r = t.strip_prefix("RAW1:")?;
        (KeyKind::Raw, r)
    };
    let payload = b64d(rest)?;
    if payload.is_empty() || (kind == KeyKind::Raw && payload.len() != 32) {
        return None;
    }
    Some((kind, payload))
}

pub fn seal(key_b64: &str, plaintext: &str) -> Option<String> {
    let key = key_from_b64(key_b64)?;
    let mut nonce = [0u8; 12];
    getrandom::getrandom(&mut nonce).ok()?;
    let ct = ChaCha20Poly1305::new(Key::from_slice(&key.0)).encrypt(Nonce::from_slice(&nonce), Payload { msg: plaintext.as_bytes(), aad: AAD }).ok()?;
    let mut blob = Vec::with_capacity(12 + ct.len());
    blob.extend_from_slice(&nonce);
    blob.extend_from_slice(&ct);
    Some(format!("{}{}", TOKEN_PREFIX, b64e(&blob)))
}

/// None = wrong key, tampered or damaged (not told apart).
pub fn open(key_b64: &str, token: &str) -> Option<String> {
    let key = key_from_b64(key_b64)?;
    let body = token.trim().strip_prefix(TOKEN_PREFIX)?;
    let d = b64d(body)?;
    if d.len() < 12 + 16 {
        return None;
    }
    let mut pt = ChaCha20Poly1305::new(Key::from_slice(&key.0)).decrypt(Nonce::from_slice(&d[..12]), Payload { msg: &d[12..], aad: AAD }).ok()?;
    match String::from_utf8(pt.clone()) {
        Ok(s) => {
            wipe_bytes(&mut pt);
            Some(s)
        }
        Err(_) => {
            wipe_bytes(&mut pt);
            None
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn new_keys_are_32_bytes_and_unique() {
        let a = new_key().unwrap();
        let b = new_key().unwrap();
        assert_ne!(a, b);
        assert_eq!(b64d(&a).unwrap().len(), 32);
        assert!(key_from_b64(&a).is_some());
    }

    #[test]
    fn seal_and_open_round_trip() {
        let k = new_key().unwrap();
        for text in ["", "a", "[{\"host\":\"example.com\",\"user\":\"ann\",\"pass\":\"p@ss w0rd\"}]", "ünïcödé 😀 密码", &"x".repeat(100_000)] {
            let t = seal(&k, text).unwrap();
            assert!(t.starts_with("sps2:"));
            assert_eq!(open(&k, &t).unwrap(), text);
        }
    }

    #[test]
    fn same_text_gives_different_tokens() {
        let k = new_key().unwrap();
        assert_ne!(seal(&k, "same").unwrap(), seal(&k, "same").unwrap(), "a fresh nonce every time");
    }

    #[test]
    fn wrong_key_does_not_open() {
        let (k1, k2) = (new_key().unwrap(), new_key().unwrap());
        let t = seal(&k1, "secret").unwrap();
        assert!(open(&k2, &t).is_none());
    }

    #[test]
    fn tampering_is_detected_everywhere() {
        let k = new_key().unwrap();
        let t = seal(&k, "secret data").unwrap();
        let body = t.strip_prefix("sps2:").unwrap();
        let raw = b64d(body).unwrap();
        for i in 0..raw.len() {
            let mut bad = raw.clone();
            bad[i] ^= 1;
            assert!(open(&k, &format!("sps2:{}", b64e(&bad))).is_none(), "flipped bit in byte {}", i);
        }
        assert!(open(&k, &format!("sps2:{}", b64e(&raw[..raw.len() - 1]))).is_none(), "truncated");
        let mut longer = raw.clone();
        longer.push(0);
        assert!(open(&k, &format!("sps2:{}", b64e(&longer))).is_none(), "extended");
    }

    #[test]
    fn malformed_tokens_and_keys_are_refused() {
        let k = new_key().unwrap();
        let t = seal(&k, "x").unwrap();
        assert!(open(&k, "").is_none());
        assert!(open(&k, "sps2:").is_none());
        assert!(open(&k, "sps2:AAAA").is_none());
        assert!(open(&k, &t.replacen("sps2:", "sps1:", 1)).is_none());
        assert!(open(&k, "not base64 at all!!").is_none());
        assert!(open("short", &t).is_none());
        assert!(seal("short", "x").is_none());
        assert!(seal(&b64e(&[0u8; 31]), "x").is_none());
        assert!(seal(&b64e(&[0u8; 33]), "x").is_none());
        assert!(open(&k, &format!("  {}\n", t)).is_some(), "surrounding whitespace is fine");
    }

    #[test]
    fn the_context_is_bound_to_the_token() {
        // A token made with the same key but WITHOUT our context string (as another program might) must not be accepted.
        let k = new_key().unwrap();
        let key = key_from_b64(&k).unwrap();
        let nonce = [7u8; 12];
        let ct = ChaCha20Poly1305::new(Key::from_slice(&key.0)).encrypt(Nonce::from_slice(&nonce), b"data".as_ref()).unwrap();
        let mut blob = nonce.to_vec();
        blob.extend_from_slice(&ct);
        assert!(open(&k, &format!("sps2:{}", b64e(&blob))).is_none());
    }

    #[test]
    fn key_file_formats() {
        let raw = [9u8; 32];
        let text = key_file_encode(KeyKind::Raw, &raw);
        assert!(text.starts_with("RAW1:"));
        assert_eq!(key_file_decode(&text).unwrap(), (KeyKind::Raw, raw.to_vec()));
        let wrapped = vec![1u8, 2, 3, 4, 5, 6, 7, 8, 9, 10];
        let d = key_file_encode(KeyKind::Dpapi, &wrapped);
        assert!(d.starts_with("DPAPI1:"));
        assert_eq!(key_file_decode(&format!("{}\r\n", d)).unwrap(), (KeyKind::Dpapi, wrapped));
        assert_eq!(KeyKind::Dpapi.tag(), "DPAPI1");
        assert_eq!(KeyKind::Raw.tag(), "RAW1");
    }

    #[test]
    fn key_file_rejects_bad_input() {
        assert!(key_file_decode("").is_none());
        assert!(key_file_decode("RAW1:").is_none());
        assert!(key_file_decode("DPAPI1:").is_none());
        assert!(key_file_decode("OTHER:AAAA").is_none());
        assert!(key_file_decode(&key_file_encode(KeyKind::Raw, &[1u8; 31])).is_none(), "a RAW1 key must be 32 bytes");
        assert!(key_file_decode(&key_file_encode(KeyKind::Raw, &[1u8; 33])).is_none());
        assert!(key_file_decode("RAW1:***").is_none());
    }

    #[test]
    fn a_new_key_survives_the_raw_file_format() {
        let k = new_key().unwrap();
        let bytes = b64d(&k).unwrap();
        let (kind, back) = key_file_decode(&key_file_encode(KeyKind::Raw, &bytes)).unwrap();
        assert_eq!(kind, KeyKind::Raw);
        assert_eq!(b64e(&back), k);
        let t = seal(&k, "hello").unwrap();
        assert_eq!(open(&b64e(&back), &t).unwrap(), "hello");
    }
}
