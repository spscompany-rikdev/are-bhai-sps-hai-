//! SPS filter engine (Rust port of the Python `sps_filter_engine`): Adblock Plus / uBlock Origin network rules and cosmetic rules.
//!
//!   ||example.com^   host anchor      @@...  exception      |http://...|  anchors      *  and  ^  wildcards
//!   $third-party $script $image $stylesheet $xhr $subdocument $media $font $websocket $ping $object $other $document $domain=a.com|~b.com $important
//!   ##.ad-banner     generic cosmetic    example.com##.ad    site cosmetic    #@#  cosmetic exception
//!
//! Rules with options that cannot be honoured (redirect=, removeparam=, csp=, scriptlets ...) are skipped, never half-applied.
//! `/regex/` rules are skipped on purpose (no regex engine: keeps the library small and removes any chance of catastrophic backtracking).
//! Matching is indexed (host table + best-token table) so a request costs a handful of hash look-ups, not a scan of 80 000 rules.
use std::collections::HashMap;
use std::sync::{Mutex, RwLock};

pub const T_SCRIPT: u32 = 1;
pub const T_IMAGE: u32 = 2;
pub const T_STYLESHEET: u32 = 4;
pub const T_XHR: u32 = 8;
pub const T_SUBDOC: u32 = 16;
pub const T_MEDIA: u32 = 32;
pub const T_FONT: u32 = 64;
pub const T_WEBSOCKET: u32 = 128;
pub const T_PING: u32 = 256;
pub const T_OBJECT: u32 = 512;
pub const T_OTHER: u32 = 1024;
pub const T_DOCUMENT: u32 = 2048;

fn type_bit(name: &str) -> Option<u32> {
    Some(match name {
        "script" => T_SCRIPT, "image" => T_IMAGE, "stylesheet" | "css" => T_STYLESHEET, "xmlhttprequest" | "xhr" => T_XHR,
        "subdocument" | "frame" => T_SUBDOC, "media" => T_MEDIA, "font" => T_FONT, "websocket" => T_WEBSOCKET, "ping" => T_PING,
        "object" => T_OBJECT, "other" => T_OTHER, "document" | "doc" => T_DOCUMENT, _ => return None,
    })
}
/// Name used by the C++ side / tests ("script", "image" ...). Unknown names count as "other".
pub fn type_from_name(n: &str) -> u32 { type_bit(&n.to_ascii_lowercase()).unwrap_or(T_OTHER) }

const UNSUPPORTED_PREFIX: &[&str] = &["redirect", "removeparam", "queryprune", "csp", "replace", "rewrite", "popup", "popunder", "generichide", "ghide",
    "genericblock", "elemhide", "ehide", "specifichide", "shide", "cname", "denyallow", "header", "permissions", "to=", "from=", "method=", "badfilter",
    "inline-script", "inline-font", "empty", "mp4", "noop", "1p-only", "webrtc", "xhr-only", "uritransform", "urltransform"];

#[derive(Default, Clone)]
struct Rule {
    raw: String,
    exception: bool,
    important: bool,
    types: u32,       // 0 = any
    not_types: u32,
    third: Option<bool>,
    domains: Vec<String>,
    not_domains: Vec<String>,
    host: String,     // for ||host rules
    pat: Vec<u8>,     // lower-case pattern (after the host for host rules)
    start: bool,
    end: bool,
}

fn host_ok(h: &str) -> bool {
    !h.is_empty() && h.len() <= 253 && h.contains('.') && !h.starts_with('.') && !h.ends_with('.') && !h.contains("..")
        && h.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'.' || b == b'_')
}
fn is_sep(b: u8) -> bool { !(b.is_ascii_alphanumeric() || b == b'_' || b == b'-' || b == b'.' || b == b'%') }
fn host_chain(host: &str) -> Vec<&str> {
    let mut v = Vec::new();
    let mut h = host;
    while !h.is_empty() {
        v.push(h);
        match h.find('.') { Some(i) => h = &h[i + 1..], None => break }
    }
    v
}
fn domain_in(list: &[String], host: &str) -> bool { list.iter().any(|d| host == d || (host.len() > d.len() && host.ends_with(d.as_str()) && host.as_bytes()[host.len() - d.len() - 1] == b'.')) }

/// ABP pattern match at exactly `pos` (prefix match unless `end`).  `*` = anything, `^` = separator or end of address.
fn glob_at(pat: &[u8], url: &[u8], pos: usize, end: bool) -> bool {
    fn rec(p: &[u8], u: &[u8], pi: usize, ui: usize, end: bool, depth: u32) -> bool {
        if depth > 64 { return false; }
        let (mut pi, mut ui) = (pi, ui);
        while pi < p.len() {
            match p[pi] {
                b'*' => {
                    while pi < p.len() && p[pi] == b'*' { pi += 1; }
                    if pi == p.len() { return true; }
                    for s in ui..=u.len() { if rec(p, u, pi, s, end, depth + 1) { return true; } }
                    return false;
                }
                b'^' => {
                    if ui == u.len() { pi += 1; continue; }       // end of address counts as a separator (consumes nothing)
                    if !is_sep(u[ui]) { return false; }
                    pi += 1; ui += 1;
                }
                c => {
                    if ui >= u.len() || u[ui] != c { return false; }
                    pi += 1; ui += 1;
                }
            }
        }
        !end || ui == u.len()
    }
    rec(pat, url, 0, pos, end, 0)
}
fn has_wild(p: &[u8]) -> bool { p.iter().any(|&b| b == b'*' || b == b'^') }
fn find_sub(hay: &[u8], needle: &[u8]) -> bool {
    needle.is_empty() || (hay.len() >= needle.len() && hay.windows(needle.len()).any(|w| w == needle))
}

fn best_token(pat: &[u8], start: bool, end: bool) -> String {
    let mut best = String::new();
    let mut i = 0;
    while i < pat.len() {
        if pat[i].is_ascii_alphanumeric() || pat[i] == b'%' {
            let s = i;
            while i < pat.len() && (pat[i].is_ascii_alphanumeric() || pat[i] == b'%') { i += 1; }
            let left_ok = (s > 0 && pat[s - 1] != b'*') || (s == 0 && start);
            let right_ok = (i < pat.len() && pat[i] != b'*') || (i == pat.len() && end);
            if left_ok && right_ok && i - s >= 3 && i - s > best.len() { best = String::from_utf8_lossy(&pat[s..i]).into_owned(); }
        } else { i += 1; }
    }
    best
}
fn url_tokens(url: &str) -> Vec<&str> {
    let b = url.as_bytes();
    let mut v = Vec::new();
    let mut i = 0;
    while i < b.len() {
        if b[i].is_ascii_alphanumeric() || b[i] == b'%' {
            let s = i;
            while i < b.len() && (b[i].is_ascii_alphanumeric() || b[i] == b'%') { i += 1; }
            if i - s >= 3 { v.push(&url[s..i]); }
            if v.len() >= 150 { break; }
        } else { i += 1; }
    }
    v
}

impl Rule {
    fn options_match(&self, rtype: u32, third: bool, src: &str) -> bool {
        if self.types != 0 && self.types & rtype == 0 { return false; }
        if self.not_types & rtype != 0 { return false; }
        if let Some(t) = self.third { if t != third { return false; } }
        if !self.domains.is_empty() || !self.not_domains.is_empty() {
            if !self.not_domains.is_empty() && domain_in(&self.not_domains, src) { return false; }
            if !self.domains.is_empty() && !domain_in(&self.domains, src) { return false; }
        }
        true
    }
    fn pattern_matches(&self, url: &[u8], host_end: usize) -> bool {
        if !self.host.is_empty() {
            if self.pat.is_empty() { return true; }
            return glob_at(&self.pat, url, host_end, self.end);
        }
        if !has_wild(&self.pat) && !self.start && !self.end { return find_sub(url, &self.pat); }
        if self.start { return glob_at(&self.pat, url, 0, self.end); }
        for s in 0..=url.len() { if glob_at(&self.pat, url, s, self.end) { return true; } }
        false
    }
}

/// One network rule line -> Rule (None = comment, cosmetic, unsupported or invalid).
fn parse_net_rule(line: &str) -> Option<Rule> {
    let mut line = line.trim();
    if line.is_empty() || line.starts_with('!') || line.starts_with('[') || line.len() > 1200 { return None; }
    for m in ["##", "#@#", "#?#", "#$#", "#%#", "#+js"] { if line.contains(m) { return None; } }
    let mut r = Rule { raw: line.to_string(), ..Default::default() };
    if let Some(x) = line.strip_prefix("@@") { r.exception = true; line = x; }
    let mut opts = "";
    if let Some(idx) = line.rfind('$') {
        let cand = &line[idx + 1..];
        let regexy = line.starts_with('/') && line.rfind('/').map(|s| s > idx).unwrap_or(false);
        if !regexy && cand.split(',').any(|o| { let o = o.trim().trim_start_matches('~').to_ascii_lowercase(); UNSUPPORTED_PREFIX.iter().any(|p| o.starts_with(p)) }) { return None; }
        if !regexy && !cand.is_empty() && cand.bytes().all(|b| b.is_ascii_alphanumeric() || b"_~=,|.-:/*".contains(&b)) {
            opts = cand;
            line = &line[..idx];
        }
    }
    for o in opts.split(',') {
        let o = o.trim();
        if o.is_empty() { continue; }
        let neg = o.starts_with('~');
        let name = o.trim_start_matches('~').to_ascii_lowercase();
        if let Some(d) = name.strip_prefix("domain=") {
            for d in d.split('|') {
                let d = d.trim().trim_start_matches('.');
                if d.is_empty() { continue; }
                if let Some(n) = d.strip_prefix('~') { r.not_domains.push(n.to_string()); } else { r.domains.push(d.to_string()); }
            }
        } else if name == "third-party" || name == "3p" { r.third = Some(!neg); }
        else if name == "first-party" || name == "1p" { r.third = Some(neg); }
        else if name == "important" { r.important = true; }
        else if let Some(b) = type_bit(&name) { if neg { r.not_types |= b } else { r.types |= b } }
        else if matches!(name.as_str(), "match-case" | "all" | "3p-only") { continue; }
        else { return None; }   // unsupported options (UNSUPPORTED_PREFIX) and unknown ones: the rule is skipped
    }
    if line.starts_with('/') && line.ends_with('/') && line.len() > 2 { return None; }   // regex rules: skipped
    if let Some(body) = line.strip_prefix("||") {
        let hend = body.bytes().position(|b| !(b.is_ascii_alphanumeric() || b == b'.' || b == b'-' || b == b'_')).unwrap_or(body.len());
        let host = body[..hend].to_ascii_lowercase();
        let host = host.trim_matches('.');
        if !host_ok(host) { return None; }
        let mut rest = &body[hend..];
        if let Some(x) = rest.strip_suffix('|') { r.end = true; rest = x; }
        r.host = host.to_string();
        r.pat = rest.to_ascii_lowercase().into_bytes();
        if r.pat == b"^" || r.pat == b"/" { /* keep: "^" separator right after the host */ }
        return Some(r);
    }
    let mut l = line;
    if let Some(x) = l.strip_prefix('|') { r.start = true; l = x; }
    if let Some(x) = l.strip_suffix('|') { r.end = true; l = x; }
    let l = l.to_ascii_lowercase();
    if l.is_empty() || l == "*" || l == "^" { return None; }
    r.pat = l.into_bytes();
    Some(r)
}

#[derive(Default)]
pub struct Engine {
    rules: Vec<Rule>,
    block_host: HashMap<String, Vec<u32>>, block_tok: HashMap<String, Vec<u32>>, block_other: Vec<u32>,
    allow_host: HashMap<String, Vec<u32>>, allow_tok: HashMap<String, Vec<u32>>, allow_other: Vec<u32>,
    generic_css: Vec<(String, Vec<String>)>,
    site_css: HashMap<String, Vec<String>>,
    css_exc: HashMap<String, Vec<String>>,
    pub cosmetic_count: usize,
}

fn safe_selector(sel: &str) -> bool {
    if sel.is_empty() || sel.len() > 300 { return false; }
    if sel.bytes().any(|b| matches!(b, b'{' | b'}' | b';' | b'\\' | b'<' | b'\n' | b'\r' | 0)) { return false; }
    let low = sel.to_ascii_lowercase();
    for bad in ["url(", "expression(", "@import", "javascript:", ":-abp-", ":has-text", ":xpath", ":matches-css", ":style(", ":remove(", ":upward", ":min-text", ":watch-attr", ":others", ":contains(", ":matches-path"] {
        if low.contains(bad) { return false; }
    }
    // brackets / parentheses / quotes must balance, or the whole CSS rule (and its 39 neighbours) would be dropped by the browser
    let (mut sq, mut par, mut dq, mut sg) = (0i32, 0i32, false, false);
    for c in sel.chars() {
        match c {
            '"' if !sg => dq = !dq, '\'' if !dq => sg = !sg,
            '[' if !dq && !sg => sq += 1, ']' if !dq && !sg => sq -= 1,
            '(' if !dq && !sg => par += 1, ')' if !dq && !sg => par -= 1,
            _ => {}
        }
        if sq < 0 || par < 0 { return false; }
    }
    sq == 0 && par == 0 && !dq && !sg
}

impl Engine {
    pub fn rule_count(&self) -> usize { self.rules.len() }
    pub fn load_text(&mut self, text: &str) -> usize {
        let mut n = 0;
        for line in text.lines() { if self.add_line(line) { n += 1; } }
        n
    }
    fn add_line(&mut self, line: &str) -> bool {
        let line = line.trim();
        if line.is_empty() || line.starts_with('!') || line.starts_with('[') { return false; }
        if line.contains("##") || line.contains("#@#") { return self.add_cosmetic(line); }
        let r = match parse_net_rule(line) { Some(r) => r, None => return false };
        let id = self.rules.len() as u32;
        let (hidx, tidx, oth) = if r.exception { (&mut self.allow_host, &mut self.allow_tok, &mut self.allow_other) } else { (&mut self.block_host, &mut self.block_tok, &mut self.block_other) };
        if !r.host.is_empty() { hidx.entry(r.host.clone()).or_default().push(id); }
        else {
            let t = best_token(&r.pat, r.start, r.end);
            if t.is_empty() { oth.push(id) } else { tidx.entry(t).or_default().push(id) }
        }
        self.rules.push(r);
        true
    }
    fn add_cosmetic(&mut self, line: &str) -> bool {
        let exc = line.contains("#@#");
        let (doms, sel) = match line.split_once(if exc { "#@#" } else { "##" }) { Some(x) => x, None => return false };
        let sel = sel.trim();
        if !safe_selector(sel) { return false; }
        let dl: Vec<String> = doms.split(',').map(|d| d.trim().to_ascii_lowercase()).filter(|d| !d.is_empty()).collect();
        let pos: Vec<String> = dl.iter().filter(|d| !d.starts_with('~')).cloned().collect();
        let neg: Vec<String> = dl.iter().filter(|d| d.starts_with('~')).map(|d| d[1..].to_string()).collect();
        if exc {
            let keys = if pos.is_empty() { vec!["*".to_string()] } else { pos };
            for d in keys { self.css_exc.entry(d).or_default().push(sel.to_string()); }
            return true;
        }
        if pos.is_empty() { if self.generic_css.len() < 4000 { self.generic_css.push((sel.to_string(), neg)); } }
        else { for d in pos { self.site_css.entry(d).or_default().push(sel.to_string()); } }
        self.cosmetic_count += 1;
        true
    }

    #[allow(clippy::too_many_arguments)]
    fn find(&self, hidx: &HashMap<String, Vec<u32>>, tidx: &HashMap<String, Vec<u32>>, oth: &[u32], url: &str, host: &str, host_end: usize, rtype: u32, third: bool, src: &str) -> Option<&Rule> {
        let ub = url.as_bytes();
        for h in host_chain(host) {
            if let Some(ids) = hidx.get(h) {
                for &i in ids { let r = &self.rules[i as usize]; if r.options_match(rtype, third, src) && r.pattern_matches(ub, host_end) { return Some(r); } }
            }
        }
        for t in url_tokens(url) {
            if let Some(ids) = tidx.get(t) {
                for &i in ids { let r = &self.rules[i as usize]; if r.options_match(rtype, third, src) && r.pattern_matches(ub, 0) { return Some(r); } }
            }
        }
        for &i in oth { let r = &self.rules[i as usize]; if r.options_match(rtype, third, src) && r.pattern_matches(ub, 0) { return Some(r); } }
        None
    }

    /// -> (blocked, rule text of the deciding rule)
    pub fn matches(&self, url: &str, source_host: &str, rtype: u32, third: Option<bool>) -> (bool, String) {
        let low = url.to_ascii_lowercase();
        let host = crate::blocker::host_of(&low);
        if host.is_empty() { return (false, String::new()); }
        let src = source_host.to_ascii_lowercase();
        let src = src.trim_matches('.');
        let third = third.unwrap_or_else(|| !src.is_empty() && crate::hostcheck::registrable(src) != crate::hostcheck::registrable(&host));
        let host_end = low.find(host.as_str()).map(|i| i + host.len()).unwrap_or(0);
        let blk = match self.find(&self.block_host, &self.block_tok, &self.block_other, &low, &host, host_end, rtype, third, src) { Some(b) => b, None => return (false, String::new()) };
        if !blk.important {
            if let Some(ex) = self.find(&self.allow_host, &self.allow_tok, &self.allow_other, &low, &host, host_end, rtype, third, src) { return (false, ex.raw.clone()); }
        }
        (true, blk.raw.clone())
    }

    pub fn cosmetic_css(&self, host: &str, limit: usize) -> String {
        let host = host.trim().trim_matches('.').to_ascii_lowercase();
        if host.is_empty() { return String::new(); }
        let mut exc: Vec<&str> = self.css_exc.get("*").map(|v| v.iter().map(|s| s.as_str()).collect()).unwrap_or_default();
        for h in host_chain(&host) { if let Some(v) = self.css_exc.get(h) { exc.extend(v.iter().map(|s| s.as_str())); } }
        let mut sels: Vec<&str> = Vec::new();
        for (sel, neg) in &self.generic_css { if !exc.contains(&sel.as_str()) && !domain_in(neg, &host) { sels.push(sel); } }
        for h in host_chain(&host) { if let Some(v) = self.site_css.get(h) { for s in v { if !exc.contains(&s.as_str()) { sels.push(s); } } } }
        sels.truncate(limit);
        sels.chunks(40).map(|c| format!("{}{{display:none!important;visibility:hidden!important}}", c.join(","))).collect::<Vec<_>>().join("\n")
    }
}

// ───────────── process-wide engine + a small result cache ─────────────
static ENGINE: RwLock<Option<Engine>> = RwLock::new(None);
static CACHE: Mutex<Option<HashMap<String, bool>>> = Mutex::new(None);

pub fn load(text: &str) -> usize {
    let mut g = ENGINE.write().unwrap();
    let n = g.get_or_insert_with(Engine::default).load_text(text);
    if let Some(c) = CACHE.lock().unwrap().as_mut() { c.clear(); }
    n
}
pub fn clear() { *ENGINE.write().unwrap() = None; if let Some(c) = CACHE.lock().unwrap().as_mut() { c.clear(); } }
pub fn load_builtin() -> usize { load(include_str!("../data/filters_builtin.txt")) }
pub fn count() -> usize { ENGINE.read().unwrap().as_ref().map(|e| e.rule_count() + e.cosmetic_count).unwrap_or(0) }
pub fn should_block(url: &str, source_host: &str, rtype: u32, third: i32) -> bool {
    let key = format!("{}|{}|{}|{}", url, source_host, rtype, third);
    {
        let g = CACHE.lock().unwrap();
        if let Some(c) = g.as_ref() { if let Some(&v) = c.get(&key) { return v; } }
    }
    let r = ENGINE.read().unwrap().as_ref().map(|e| e.matches(url, source_host, rtype, if third < 0 { None } else { Some(third > 0) }).0).unwrap_or(false);
    let mut g = CACHE.lock().unwrap();
    let c = g.get_or_insert_with(HashMap::new);
    if c.len() >= 6000 { c.clear(); }
    c.insert(key, r);
    r
}
pub fn cosmetic_css(host: &str) -> String { ENGINE.read().unwrap().as_ref().map(|e| e.cosmetic_css(host, 2500)).unwrap_or_default() }

#[cfg(test)]
mod tests {
    use super::*;
    fn eng(t: &str) -> Engine { let mut e = Engine::default(); e.load_text(t); e }
    #[test]
    fn host_anchor_and_subdomains() {
        let e = eng("||ads.example.com^\n");
        assert!(e.matches("https://ads.example.com/x.js", "site.org", T_SCRIPT, None).0);
        assert!(e.matches("https://a.ads.example.com/x.js", "site.org", T_SCRIPT, None).0);
        assert!(!e.matches("https://example.com/x.js", "site.org", T_SCRIPT, None).0);
        assert!(!e.matches("https://notads.example.com.evil/x", "site.org", T_SCRIPT, None).0);
    }
    #[test]
    fn separator_and_wildcards() {
        let e = eng("||cdn.net/ads/*/banner^\n/adserver.\n|https://track.io/p?*&id=\n");
        assert!(e.matches("https://cdn.net/ads/300/banner/x.png", "a.com", T_IMAGE, None).0);
        assert!(!e.matches("https://cdn.net/ads/300/banner.png", "a.com", T_IMAGE, None).0, "^ does not match a dot");
        assert!(e.matches("https://x.com/adserver.php", "a.com", T_SCRIPT, None).0);
        assert!(e.matches("https://track.io/p?a=1&id=7", "a.com", T_IMAGE, None).0);
        assert!(!e.matches("http://track.io/p?a=1&id=7", "a.com", T_IMAGE, None).0);   // start anchor "https://"
    }
    #[test]
    fn options_third_party_types_domains() {
        let e = eng("||t.com^$third-party\n||s.com^$script\n||d.com^$domain=a.com|~b.a.com\n");
        assert!(e.matches("https://t.com/x", "page.org", T_IMAGE, None).0);
        assert!(!e.matches("https://t.com/x", "t.com", T_IMAGE, None).0);                 // first party
        assert!(e.matches("https://s.com/x.js", "p.org", T_SCRIPT, None).0);
        assert!(!e.matches("https://s.com/x.png", "p.org", T_IMAGE, None).0);
        assert!(e.matches("https://d.com/x", "a.com", T_OTHER, None).0);
        assert!(!e.matches("https://d.com/x", "b.a.com", T_OTHER, None).0);
        assert!(!e.matches("https://d.com/x", "z.com", T_OTHER, None).0);
    }
    #[test]
    fn exceptions_and_important() {
        let e = eng("||ads.com^\n@@||ads.com/ok^\n||bad.com^$important\n@@||bad.com^\n");
        assert!(e.matches("https://ads.com/x", "a.com", T_SCRIPT, None).0);
        assert!(!e.matches("https://ads.com/ok/1", "a.com", T_SCRIPT, None).0);
        assert!(e.matches("https://bad.com/x", "a.com", T_SCRIPT, None).0);              // $important beats the exception
    }
    #[test]
    fn unsupported_options_are_skipped() {
        let mut e = Engine::default();
        assert_eq!(e.load_text("||a.com^$redirect=noopjs\n||b.com^$csp=script-src 'none'\n||c.com^$removeparam=x\n||d.com^$script\n/ad[0-9]+/\n"), 1);
    }
    #[test]
    fn cosmetic_rules() {
        let e = eng("##.ad-banner\nexample.com##.promo\nexample.com#@#.ad-banner\n~news.com##.sponsor\nbad.com##a:has-text(x)\nx.com##div{color:red}\n");
        assert!(e.cosmetic_css("other.org", 100).contains(".ad-banner"));
        assert!(!e.cosmetic_css("example.com", 100).contains(".ad-banner"));             // exception
        assert!(e.cosmetic_css("sub.example.com", 100).contains(".promo"));
        assert!(!e.cosmetic_css("news.com", 100).contains(".sponsor"));
        assert!(!e.cosmetic_css("bad.com", 100).contains("has-text"));
        assert_eq!(e.cosmetic_count, 3);
    }
    #[test]
    fn selector_safety() {
        assert!(safe_selector("div[id^=\"ad-\"] > .x"));
        assert!(!safe_selector("a{background:url(x)}"));
        assert!(!safe_selector("a[href=\"x\""));
        assert!(!safe_selector("a:has-text(Ad)"));
    }
    #[test]
    fn builtin_list_loads_and_blocks_real_ad_hosts() {
        let mut e = Engine::default();
        let n = e.load_text(include_str!("../data/filters_builtin.txt"));
        assert!(n > 150, "builtin filters: {}", n);
        assert!(e.matches("https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js", "news.example", T_SCRIPT, None).0);
        assert!(e.matches("https://securepubads.g.doubleclick.net/gampad/ads?x=1", "news.example", T_XHR, None).0);
        assert!(!e.matches("https://www.example.com/index.html", "www.example.com", T_DOCUMENT, None).0);
        assert!(!e.matches("https://cdn.example.com/app.js", "www.example.com", T_SCRIPT, None).0);
        assert!(e.cosmetic_css("anything.org", 2500).contains("adsbygoogle"));
    }
    #[test]
    fn speed_with_many_rules() {
        let mut t = String::new();
        for i in 0..60000 { t.push_str(&format!("||ad{}.example{}.com^$third-party\n/banner{}x/ads_\n", i, i % 977, i)); }
        let e = eng(&t);
        let start = std::time::Instant::now();
        let mut hit = 0;
        for i in 0..20000 { if e.matches(&format!("https://www.site{}.org/path/page{}.html?q={}", i, i, i), "www.site.org", T_SCRIPT, None).0 { hit += 1; } }
        assert_eq!(hit, 0);
        assert!(e.matches("https://ad77.example77.com/x.js", "p.org", T_SCRIPT, None).0);
        assert!(start.elapsed().as_millis() < 4000, "too slow: {:?}", start.elapsed());
    }
}
