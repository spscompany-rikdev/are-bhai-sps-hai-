//! Look-alike / impersonation checks for bank, payment and big-brand domains.
//! Port of the Python Trust Center (sps_trust.py) so both browsers behave the same.
use crate::punycode;
use std::collections::HashSet;
use std::sync::OnceLock;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Severity { Low, Medium, High }
impl Severity {
    pub fn as_str(&self) -> &'static str { match self { Severity::Low => "low", Severity::Medium => "medium", Severity::High => "high" } }
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Level { Ok, Medium, High, None }
impl Level {
    pub fn as_str(&self) -> &'static str { match self { Level::Ok => "ok", Level::Medium => "medium", Level::High => "high", Level::None => "none" } }
}

#[derive(Debug, Clone)]
pub struct PageCheck { pub level: Level, pub lines: Vec<String>, pub financial: bool, pub host: String }

struct Data {
    brands: Vec<&'static str>,
    brand_set: HashSet<&'static str>,
    two: HashSet<&'static str>,
    labels: Vec<(String, &'static str)>, // ordered, first domain wins per label
}

fn lines_of(s: &'static str) -> Vec<&'static str> { s.lines().map(|l| l.trim()).filter(|l| !l.is_empty()).collect() }

fn data() -> &'static Data {
    static D: OnceLock<Data> = OnceLock::new();
    D.get_or_init(|| {
        let brands = lines_of(include_str!("../data/brands.txt"));
        let also = lines_of(include_str!("../data/also_official.txt"));
        let two: HashSet<&str> = lines_of(include_str!("../data/two_part_tlds.txt")).into_iter().collect();
        let mut brand_set: HashSet<&str> = brands.iter().copied().collect();
        brand_set.extend(also.iter().copied());
        let mut labels: Vec<(String, &str)> = Vec::new();
        for d in &brands {
            let l = label(d).to_string();
            if l.chars().count() >= 3 && !labels.iter().any(|(x, _)| *x == l) { labels.push((l, d)); }
        }
        Data { brands, brand_set, two, labels }
    })
}

const SUSPECT: &[&str] = &["account", "alert", "billing", "care", "claim", "confirm", "customer", "help", "kyc", "login", "netbanking", "offer", "official",
    "portal", "refund", "reward", "secure", "security", "service", "services", "signin", "support", "unlock", "update", "verification", "verify", "wallet"];
const FIN_WORDS: &[&str] = &["netbanking", "internetbanking", "onlinebanking", "ebanking", "mobilebanking", "bankofficial", "creditcard", "debitcard", "upi"];
const NOT_FINANCIAL: &[&str] = &["google", "microsoft", "apple", "amazon", "facebook", "instagram", "whatsapp", "netflix"];

fn label(dom: &str) -> &str { dom.split('.').next().unwrap_or("") }

pub fn registrable(host: &str) -> String {
    let h = host.to_lowercase();
    let h = h.trim_matches('.');
    let p: Vec<&str> = h.split('.').collect();
    if p.len() < 2 { return h.to_string(); }
    let last2 = p[p.len() - 2..].join(".");
    if data().two.contains(last2.as_str()) && p.len() >= 3 { return p[p.len() - 3..].join("."); }
    last2
}

fn norm(s: &str) -> String {
    let mut t = String::new();
    for c in s.to_lowercase().chars() {
        t.push(match c { '0' => 'o', '1' => 'l', '3' => 'e', '5' => 's', '4' => 'a', '7' => 't', '$' => 's', '@' => 'a', c => c });
    }
    let t = t.replace("rn", "m").replace("vv", "w").replace("ii", "u");
    t.chars().filter(|c| c.is_ascii_lowercase()).collect()
}

/// Edit distance; swapping two neighbouring letters counts as one edit. Returns cap+1 when lengths differ too much.
fn lev(a: &str, b: &str, cap: usize) -> usize {
    let a: Vec<char> = a.chars().collect();
    let b: Vec<char> = b.chars().collect();
    if a.len().abs_diff(b.len()) > cap { return cap + 1; }
    let mut d = vec![vec![0usize; b.len() + 1]; a.len() + 1];
    for (i, row) in d.iter_mut().enumerate() { row[0] = i; }
    for (j, cell) in d[0].iter_mut().enumerate() { *cell = j; }
    for i in 1..=a.len() {
        for j in 1..=b.len() {
            let c = if a[i - 1] == b[j - 1] { 0 } else { 1 };
            d[i][j] = (d[i - 1][j] + 1).min(d[i][j - 1] + 1).min(d[i - 1][j - 1] + c);
            if i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] {
                d[i][j] = d[i][j].min(d[i - 2][j - 2] + 1);
            }
        }
    }
    d[a.len()][b.len()]
}

pub fn is_financial(host: &str) -> bool {
    let h = host.to_lowercase();
    let h = h.trim_matches('.');
    let reg = registrable(h);
    if data().brand_set.contains(reg.as_str()) && !NOT_FINANCIAL.contains(&label(&reg)) { return true; }
    let flat: String = h.chars().filter(|c| *c != '-' && *c != '.').collect();
    if FIN_WORDS.iter().any(|w| flat.contains(w)) { return true; }
    // (^|[.-])(bank|banking|netbanking)([.-]|$)
    h.split(['.', '-']).any(|t| t == "bank" || t == "banking" || t == "netbanking")
}

#[derive(PartialEq, Eq, Clone, Copy, Debug)]
enum Kind { Same, Near, Token }

fn brand_near(reg: &str, _host: &str) -> Option<(&'static str, Kind)> {
    let l_raw = label(reg).to_lowercase();
    let lab = norm(&l_raw);
    let toks: Vec<&str> = l_raw.split(['-', '_', '.']).filter(|t| !t.is_empty()).collect();
    let mut joined: HashSet<String> = HashSet::new();
    for i in 0..toks.len() {
        for j in (i + 1)..=(toks.len().min(i + 3)) { joined.insert(toks[i..j].concat()); }
    }
    let has_word = toks.iter().any(|t| SUSPECT.contains(t));
    for (bl, dom) in &data().labels {
        if reg == *dom { continue; }
        let n = norm(bl);
        let blen = bl.chars().count();
        let mut found: Option<Kind> = None;
        if blen >= 4 {
            let d = lev(&lab, &n, 3);
            let nl = n.chars().count();
            if lab == n && l_raw == *bl { found = Some(Kind::Same); }
            else if lab == n || (nl >= 6 && d <= 1) || (nl >= 10 && d <= 2) { found = Some(Kind::Near); }
        }
        if found.is_none() {
            if joined.contains(bl.as_str()) && (blen >= 5 || has_word) && l_raw != *bl && toks.len() > 1 {
                found = Some(Kind::Token);
            } else if blen >= 3 && (l_raw.starts_with(bl.as_str()) || l_raw.ends_with(bl.as_str())) && l_raw != *bl {
                let rest = if l_raw.starts_with(bl.as_str()) { &l_raw[bl.len()..] } else { &l_raw[..l_raw.len() - bl.len()] };
                let rest = rest.trim_matches(|c| c == '-' || c == '_');
                if SUSPECT.contains(&rest) { found = Some(Kind::Token); }
            }
            if found.is_none() && blen >= 5 && toks.len() > 1 && l_raw != *bl && joined.contains(bl.as_str()) { found = Some(Kind::Token); }
        }
        if let Some(k) = found { return Some((dom, k)); }
    }
    None
}

fn is_ipv4(h: &str) -> bool {
    let p: Vec<&str> = h.split('.').collect();
    p.len() == 4 && p.iter().all(|x| !x.is_empty() && x.len() <= 3 && x.bytes().all(|b| b.is_ascii_digit()))
}

pub fn analyze_host(host: &str, url: &str) -> Vec<(Severity, String)> {
    let h = host.to_lowercase();
    let h = h.trim_matches('.').to_string();
    let mut out: Vec<(Severity, String)> = Vec::new();
    if h.is_empty() { return out; }
    if is_ipv4(&h) {
        out.push((Severity::Medium, "The address is a bare IP number, not a name. Real banks use their own domain name.".into()));
        return out;
    }
    let after = url.splitn(2, "//").last().unwrap_or("");
    let auth = after.split('/').next().unwrap_or("");
    if auth.contains('@') {
        out.push((Severity::High, "The link contains '@' before the real host - a classic trick to hide where it really goes.".into()));
    }
    let d = data();
    let reg = registrable(&h);
    if d.brand_set.contains(reg.as_str()) { return out; }
    if h.contains("xn--") {
        let shown = punycode::host_to_unicode(&h).unwrap_or_else(|| h.clone());
        let sev = if brand_near(&registrable(&shown), &shown).is_some() { Severity::High } else { Severity::Medium };
        out.push((sev, format!("The name uses special (punycode/international) letters that can look like normal ones: {}", shown)));
    }
    if h.chars().any(|c| (c as u32) > 127) {
        out.push((Severity::High, "The name contains non-ASCII look-alike letters.".into()));
    }
    match brand_near(&reg, &h) {
        Some((dom, Kind::Same)) => out.push((Severity::Medium, format!("'{}' has the same name as {} but a different ending. If you did not expect that, do not log in.", reg, dom))),
        Some((dom, _)) => out.push((Severity::High, format!("'{}' is NOT {}. It looks like it imitates it.", reg, dom))),
        None => {}
    }
    let dotted = format!(".{}.", h);
    let stripped = h.replace(&format!(".{}", reg), "");
    for b in &d.brands {
        if b.chars().count() >= 8
            && (dotted.contains(&format!(".{}.", b)) || h.starts_with(&b.replace('.', "-")) || h.contains(&format!("{}-", b)) || stripped.contains(&format!("{}.", b)))
            && reg != *b
        {
            out.push((Severity::High, format!("The real site of this page is '{}', but the name mentions '{}' to fool you.", reg, b)));
            break;
        }
    }
    if h.matches('.').count() >= 5 || h.matches('-').count() >= 4 {
        out.push((Severity::Low, "Unusually long or hyphen-heavy address.".into()));
    }
    let mut seen = HashSet::new();
    out.retain(|(_, t)| seen.insert(t.clone()));
    out
}

/// Scheme and host of a URL (lowercased, no userinfo/port). None if it has no authority.
pub fn split_url(url: &str) -> (String, String) {
    let (scheme, rest) = match url.split_once(':') { Some((s, r)) => (s.to_lowercase(), r), None => return (String::new(), String::new()) };
    let rest = match rest.strip_prefix("//") { Some(r) => r, None => return (scheme, String::new()) };
    let auth = rest.split(['/', '?', '#']).next().unwrap_or("");
    let hostport = auth.rsplit('@').next().unwrap_or("");
    let host = if let Some(r) = hostport.strip_prefix('[') { r.split(']').next().unwrap_or("").to_string() }
               else { hostport.split(':').next().unwrap_or("").to_string() };
    (scheme, host.to_lowercase())
}

pub fn page_check(url: &str) -> PageCheck {
    let (scheme, host) = split_url(url);
    let fin = is_financial(&host);
    let mut lines: Vec<String> = Vec::new();
    let mut level = Level::Ok;
    if scheme != "https" {
        if scheme == "http" {
            level = if fin { Level::High } else { Level::Medium };
            lines.push("This page is NOT encrypted (http). Never type passwords or card numbers here.".into());
        } else {
            return PageCheck { level: Level::None, lines: vec![], financial: false, host };
        }
    }
    for (sev, t) in analyze_host(&host, url) {
        lines.push(t);
        level = match sev { Severity::High => Level::High, Severity::Medium if level != Level::High => Level::Medium, _ => level };
    }
    if level == Level::Ok && lines.is_empty() {
        let extra = if fin { format!(" This looks like a banking/payment site; the address is: {}", registrable(&host)) } else { String::new() };
        lines.push(format!("Encrypted connection and the name shows no sign of imitation.{}", extra));
    }
    PageCheck { level, lines, financial: fin, host }
}
