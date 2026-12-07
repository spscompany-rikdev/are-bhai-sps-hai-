//! Emergency lockdown (v29 of the Python browser): whitelist-only browsing, emergency block list, forced https.
//! Pure functions - the C++ shell asks `decide()` for every top-level navigation and sub-resource request.

#[derive(Default, Clone, Debug)]
pub struct Config {
    pub active: bool,            // lockdown_mode
    pub whitelist_only: bool,    // lockdown_whitelist_only
    pub whitelist: Vec<String>,  // lockdown_whitelist
    pub block: Vec<String>,      // emergency_block_domains (works with or without lockdown_mode)
    pub force_https: bool,       // emergency_force_https (lockdown_mode also forces https)
}

#[derive(Debug, PartialEq, Eq, Clone)]
pub enum Decision { Allow, Block(String), UpgradeHttps }

/// One entry per line (or separated by , ; space).  Accepts "example.com", "*.example.com", "https://example.com/path", "Example.com:8080".
pub fn parse_list(text: &str) -> Vec<String> {
    let mut v: Vec<String> = Vec::new();
    let mut cleaned = String::new();
    for line in text.lines() {   // "# comment" (at the start of a line or after a space)
        let cut = if line.trim_start().starts_with('#') { Some(0) } else { line.find(" #").or_else(|| line.find("\t#")) };
        cleaned.push_str(&line[..cut.unwrap_or(line.len())]);
        cleaned.push('\n');
    }
    for raw in cleaned.split(['\n', '\r', ',', ';', ' ', '\t']) {
        let mut s = raw.trim().to_ascii_lowercase();
        if s.is_empty() || s.starts_with('#') { continue; }
        if let Some(i) = s.find("://") { s = s[i + 3..].to_string(); }
        if let Some(i) = s.find(['/', '?', '#']) { s.truncate(i); }
        if let Some(i) = s.rfind('@') { s = s[i + 1..].to_string(); }
        if let Some(i) = s.rfind(':') { if s[i + 1..].bytes().all(|b| b.is_ascii_digit()) && !s.contains(']') { s.truncate(i); } }
        let s = s.trim_start_matches("*.").trim_start_matches('.').trim_end_matches('.').to_string();
        if !s.is_empty() && s.len() <= 253 && s.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'.' || b == b'-' || b == b'_' || b == b':' || b == b'[' || b == b']') && !v.contains(&s) { v.push(s); }
    }
    v
}

pub fn host_matches(host: &str, entry: &str) -> bool {
    let h = host.trim_end_matches('.').to_ascii_lowercase();
    h == entry || (h.len() > entry.len() && h.ends_with(entry) && h.as_bytes()[h.len() - entry.len() - 1] == b'.')
}
pub fn in_list(host: &str, list: &[String]) -> bool { list.iter().any(|e| host_matches(host, e)) }

fn is_local(host: &str) -> bool {
    host == "localhost" || host.ends_with(".localhost") || host == "127.0.0.1" || host == "[::1]" || host == "::1"
}

/// `url` must be http(s).  `main_frame` = the address bar navigation (sub-resources are only checked against the block list and whitelist).
pub fn decide(cfg: &Config, url: &str, main_frame: bool) -> Decision {
    let (scheme, host) = crate::hostcheck::split_url(url);
    if host.is_empty() { return Decision::Allow; }
    if in_list(&host, &cfg.block) { return Decision::Block(format!("{} is on your emergency block list.", host)); }
    if cfg.active && cfg.whitelist_only && !is_local(&host) && !in_list(&host, &cfg.whitelist) {
        return Decision::Block(format!("Lockdown: {} is not on your whitelist.", host));
    }
    if (cfg.active || cfg.force_https) && scheme == "http" && !is_local(&host) {
        return if main_frame { Decision::UpgradeHttps } else { Decision::Block("Lockdown: plain http is refused.".into()) };
    }
    Decision::Allow
}

pub fn decide_json(cfg: &Config, url: &str, main_frame: bool) -> String {
    match decide(cfg, url, main_frame) {
        Decision::Allow => "{\"action\":\"allow\"}".into(),
        Decision::UpgradeHttps => "{\"action\":\"upgrade\"}".into(),
        Decision::Block(why) => format!("{{\"action\":\"block\",\"reason\":{}}}", crate::json::esc(&why)),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn cfg() -> Config { Config { active: true, whitelist_only: true, whitelist: parse_list("example.com\n*.bank.in, https://Pay.Example.org/x"), block: parse_list("evil.test"), force_https: false } }
    #[test]
    fn list_parsing() {
        assert_eq!(parse_list("https://A.com/x?y\n*.b.com:8080  # no\nc.com,d.com;e.com"), vec!["a.com", "b.com", "c.com", "d.com", "e.com"]);
        assert_eq!(parse_list("user@host.com\n\n  \n.dot.com."), vec!["host.com", "dot.com"]);
    }
    #[test]
    fn whitelist_only() {
        let c = cfg();
        assert_eq!(decide(&c, "https://example.com/", true), Decision::Allow);
        assert_eq!(decide(&c, "https://login.bank.in/", true), Decision::Allow);
        assert_eq!(decide(&c, "https://pay.example.org/", true), Decision::Allow);
        assert!(matches!(decide(&c, "https://other.com/", true), Decision::Block(_)));
        assert!(matches!(decide(&c, "https://notexample.com/", true), Decision::Block(_)), "suffix match must respect the dot");
        assert_eq!(decide(&c, "https://localhost:3000/", true), Decision::Allow);
    }
    #[test]
    fn block_list_works_without_lockdown() {
        let c = Config { block: parse_list("evil.test"), ..Default::default() };
        assert!(matches!(decide(&c, "https://a.evil.test/", false), Decision::Block(_)));
        assert_eq!(decide(&c, "https://good.test/", false), Decision::Allow);
        assert!(matches!(decide(&cfg(), "https://evil.test/", true), Decision::Block(_)));
    }
    #[test]
    fn https_force() {
        let c = Config { force_https: true, ..Default::default() };
        assert_eq!(decide(&c, "http://a.com/", true), Decision::UpgradeHttps);
        assert!(matches!(decide(&c, "http://a.com/x.js", false), Decision::Block(_)));
        assert_eq!(decide(&c, "http://localhost/", true), Decision::Allow);
        assert_eq!(decide(&c, "https://a.com/", true), Decision::Allow);
        assert_eq!(decide(&Config::default(), "http://a.com/", true), Decision::Allow);
    }
}
