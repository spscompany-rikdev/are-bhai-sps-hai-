//! Banking-safe settings table and audit (same keys as the Python browser).
pub const HARDEN: &[(&str, bool, &str)] = &[
    ("https_only", true, "Only encrypted (https) connections"),
    ("insecure_content", false, "No unencrypted parts inside secure pages"),
    ("safe_browsing", true, "Phishing / malware block lists on"),
    ("threat_warnings", true, "Warning page for dangerous sites"),
    ("block_credential_harvesting", true, "Block look-alike login pages"),
    ("tracking_protection", true, "Tracker blocking on"),
    ("total_cookie_protection", true, "Cookies kept separate per site"),
    ("block_third_cookies", true, "No third-party cookies"),
    ("block_fingerprinting", true, "Fingerprinting protection on"),
    ("block_popups", true, "Pop-up blocker on"),
    ("js_popups", false, "No script pop-ups"),
    ("xss_auditing", true, "Cross-site scripting protection"),
    ("local_remote_access", false, "Local files cannot reach the internet"),
    ("scan_downloads_before_saving", true, "Scan risky downloads before saving"),
    ("warn_executable_downloads", true, "Ask before keeping programs (.exe/.msi/scripts)"),
    ("block_double_extension_downloads", true, "Block names like invoice.pdf.exe"),
    ("check_for_updates", true, "Automatic security updates"),
    ("do_not_track", true, "Do-not-track signal"),
];
const DEFAULT_WHEN_MISSING: &[(&str, bool)] = &[("block_credential_harvesting", true), ("threat_warnings", true), ("check_for_updates", true)];

/// `current(key)` returns Some(bool) when the setting exists. Returns (score 0-100, keys that are weaker than recommended).
pub fn audit<F: Fn(&str) -> Option<bool>>(current: F) -> (u32, Vec<&'static str>) {
    let mut bad = Vec::new();
    for (k, rec, _) in HARDEN {
        let cur = current(k).or_else(|| DEFAULT_WHEN_MISSING.iter().find(|(d, _)| d == k).map(|(_, v)| *v));
        if cur.unwrap_or(false) != *rec { bad.push(*k); }
    }
    let score = ((100.0 * (HARDEN.len() - bad.len()) as f64) / HARDEN.len() as f64).round() as u32;
    (score, bad)
}
