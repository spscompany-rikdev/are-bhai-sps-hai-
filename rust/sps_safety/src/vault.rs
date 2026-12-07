//! Password vault crypto: Argon2id (master password -> key) + ChaCha20-Poly1305. The C++ side keeps the decrypted JSON only in memory.
//! Blob format (base64): [1 byte version=1][16 salt][12 nonce][ciphertext+tag].
use argon2::{Algorithm, Argon2, Params, Version};
use chacha20poly1305::{aead::{Aead, KeyInit}, ChaCha20Poly1305, Key, Nonce};

const B64: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

pub fn b64e(d: &[u8]) -> String {
    let mut o = String::new();
    for c in d.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        o.push(B64[(n >> 18) as usize & 63] as char);
        o.push(B64[(n >> 12) as usize & 63] as char);
        o.push(if c.len() > 1 { B64[(n >> 6) as usize & 63] as char } else { '=' });
        o.push(if c.len() > 2 { B64[n as usize & 63] as char } else { '=' });
    }
    o
}
pub fn b64d(s: &str) -> Option<Vec<u8>> {
    let s = s.trim().trim_end_matches('=');
    let mut o = Vec::new();
    let (mut acc, mut bits) = (0u32, 0);
    for ch in s.bytes() {
        let v = B64.iter().position(|&x| x == ch)? as u32;
        acc = acc << 6 | v;
        bits += 6;
        if bits >= 8 { bits -= 8; o.push((acc >> bits) as u8); acc &= (1 << bits) - 1; }
    }
    Some(o)
}

fn key(master: &str, salt: &[u8]) -> Option<[u8; 32]> {
    let params = Params::new(19 * 1024, 2, 1, Some(32)).ok()?;
    let mut k = [0u8; 32];
    Argon2::new(Algorithm::Argon2id, Version::V0x13, params).hash_password_into(master.as_bytes(), salt, &mut k).ok()?;
    Some(k)
}

pub fn encrypt(master: &str, plaintext: &str) -> Option<String> {
    if master.is_empty() { return None; }
    let (mut salt, mut nonce) = ([0u8; 16], [0u8; 12]);
    getrandom::getrandom(&mut salt).ok()?;
    getrandom::getrandom(&mut nonce).ok()?;
    let k = key(master, &salt)?;
    let ct = ChaCha20Poly1305::new(Key::from_slice(&k)).encrypt(Nonce::from_slice(&nonce), plaintext.as_bytes()).ok()?;
    let mut blob = vec![1u8];
    blob.extend_from_slice(&salt);
    blob.extend_from_slice(&nonce);
    blob.extend_from_slice(&ct);
    Some(b64e(&blob))
}

/// None = wrong password or damaged data (the two cannot be told apart, by design).
pub fn decrypt(master: &str, blob: &str) -> Option<String> {
    let d = b64d(blob)?;
    if d.len() < 1 + 16 + 12 + 16 || d[0] != 1 { return None; }
    let k = key(master, &d[1..17])?;
    let pt = ChaCha20Poly1305::new(Key::from_slice(&k)).decrypt(Nonce::from_slice(&d[17..29]), &d[29..]).ok()?;
    String::from_utf8(pt).ok()
}
