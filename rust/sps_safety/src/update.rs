//! Signed update notices (same format as the Python browser: SPS-UPDATE-BEGIN ... END, Ed25519 over a canonical message).
//! A web page, a mirror or a man-in-the-middle cannot create a valid notice without the owner's private key.
use ed25519_dalek::{Signature, Verifier, VerifyingKey};

pub const PUBKEY_HEX: &str = include_str!("../data/update_pubkey.txt");

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Notice { pub version: String, pub url: String, pub sha256: String, pub size: u64, pub mandatory: bool, pub notes: String }

pub fn parse_version(s: &str) -> Option<[u32; 4]> {
    let s = s.trim().trim_start_matches('v');
    let parts: Vec<&str> = s.split('.').collect();
    if parts.len() < 2 || parts.len() > 4 { return None; }
    let mut v = [0u32; 4];
    for (i, p) in parts.iter().enumerate() {
        if p.is_empty() || p.len() > 4 || !p.bytes().all(|b| b.is_ascii_digit()) { return None; }
        v[i] = p.parse().ok()?;
    }
    Some(v)
}

fn unhex(s: &str) -> Option<Vec<u8>> {
    let s = s.trim();
    if !s.len().is_multiple_of(2) || !s.is_ascii() { return None; }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).ok()).collect()
}

pub fn canonical(n: &Notice) -> String {
    format!("SPS-UPDATE-V1\nversion={}\nurl={}\nsha256={}\nsize={}\nmandatory={}\n", n.version, n.url, n.sha256.to_lowercase(), n.size, if n.mandatory { "yes" } else { "no" })
}

/// All blocks found in `text`, as (notice, signature_hex). Unparseable blocks are skipped.
fn blocks(text: &str) -> Vec<(Notice, String)> {
    let mut out = Vec::new();
    let mut rest = text;
    while let Some(a) = rest.find("SPS-UPDATE-BEGIN") {
        let after = &rest[a + 16..];
        let Some(b) = after.find("SPS-UPDATE-END") else { break };
        let body = &after[..b];
        rest = &after[b + 14..];
        let get = |k: &str| body.lines().find_map(|l| l.trim().strip_prefix(&format!("{}:", k)).map(|v| v.trim().to_string()));
        let (Some(version), Some(url), Some(sha), Some(size), Some(sig)) = (get("version"), get("url"), get("sha256"), get("size"), get("signature")) else { continue };
        let Ok(size) = size.parse::<u64>() else { continue };
        let mandatory = get("mandatory").map(|m| m.eq_ignore_ascii_case("yes")).unwrap_or(false);
        out.push((Notice { version, url, sha256: sha, size, mandatory, notes: get("notes").unwrap_or_default() }, sig));
    }
    out
}

/// Newest valid notice that is strictly newer than `current`. Err(reason) when none qualifies.
pub fn best_notice(text: &str, pubkey_hex: &str, current: &str) -> Result<Notice, String> {
    let cur = parse_version(current).ok_or("bad current version")?;
    let key_bytes: [u8; 32] = unhex(pubkey_hex).and_then(|v| v.try_into().ok()).ok_or("bad public key")?;
    if key_bytes.iter().all(|b| *b == 0) { return Err("no public key configured".into()); }
    let key = VerifyingKey::from_bytes(&key_bytes).map_err(|_| "bad public key")?;
    let mut best: Option<(Notice, [u32; 4])> = None;
    for (n, sig_hex) in blocks(text) {
        let Some(v) = parse_version(&n.version) else { continue };
        if v <= cur { continue; }
        if !n.url.starts_with("https://") || n.url.len() > 400 || n.url.contains(char::is_whitespace) { continue; }
        if n.sha256.len() != 64 || unhex(&n.sha256).is_none() { continue; }
        if n.size < 1_000_000 || n.size > 1_500_000_000 { continue; }
        let Some(sig_bytes) = unhex(&sig_hex).and_then(|v| <[u8; 64]>::try_from(v).ok()) else { continue };
        if key.verify(canonical(&n).as_bytes(), &Signature::from_bytes(&sig_bytes)).is_err() { continue; }
        if best.as_ref().map(|(_, bv)| v > *bv).unwrap_or(true) { best = Some((n, v)); }
    }
    best.map(|(n, _)| n).ok_or_else(|| "no newer signed update".into())
}
