//! Small helpers for secrets: constant-time comparison and best-effort wiping. Safe Rust only.
use std::hint::black_box;

/// Compares two byte strings without stopping at the first difference.
pub fn ct_eq(a: &[u8], b: &[u8]) -> bool {
    let mut diff = (a.len() ^ b.len()) as u32;
    let n = a.len().min(b.len());
    for i in 0..n {
        diff |= (a[i] ^ b[i]) as u32;
    }
    black_box(diff) == 0
}

/// Overwrites the bytes of a string with zeros and empties it.
pub fn wipe_string(s: &mut String) {
    let mut bytes = std::mem::take(s).into_bytes();
    wipe_bytes(&mut bytes);
}

/// Overwrites a buffer with zeros; `black_box` keeps the compiler from removing the writes.
pub fn wipe_bytes(b: &mut [u8]) {
    for x in b.iter_mut() {
        *x = 0;
    }
    black_box(&*b);
}

/// A 32-byte key that wipes itself when dropped.
pub struct Key32(pub [u8; 32]);
impl Drop for Key32 {
    fn drop(&mut self) {
        wipe_bytes(&mut self.0);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ct_eq_basics() {
        assert!(ct_eq(b"", b""));
        assert!(ct_eq(b"abc", b"abc"));
        assert!(!ct_eq(b"abc", b"abd"));
        assert!(!ct_eq(b"abc", b"abcd"));
        assert!(!ct_eq(b"abcd", b"abc"));
        assert!(!ct_eq(b"", b"a"));
    }

    #[test]
    fn wipe_clears() {
        let mut s = String::from("secret");
        wipe_string(&mut s);
        assert!(s.is_empty());
        let mut b = [1u8, 2, 3];
        wipe_bytes(&mut b);
        assert_eq!(b, [0, 0, 0]);
        let k = Key32([7u8; 32]);
        assert_eq!(k.0[0], 7);
    }
}
