//! Ad / tracker / threat blocking by host name. Lists: built-in + downloaded (hosts files, "||domain^" rules, plain domains).
use std::collections::HashSet;
use std::sync::RwLock;

#[derive(Default)]
pub struct Lists { pub ads: HashSet<String>, pub threats: HashSet<String>, pub adult: HashSet<String> }
static L: RwLock<Option<Lists>> = RwLock::new(None);

pub fn host_of(url: &str) -> String { crate::hostcheck::split_url(url).1 }

fn valid_domain(d: &str) -> bool {
    d.len() >= 4 && d.len() <= 253 && d.contains('.') && d.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'.' || b == b'-' || b == b'_') && !d.starts_with('.')
}

/// Parses list text into domains. Unsupported rule syntax (cosmetic filters, regexes, path rules, exceptions) is ignored on purpose.
pub fn parse(text: &str) -> Vec<String> {
    let mut v = Vec::new();
    for raw in text.lines() {
        let l = raw.trim();
        if l.is_empty() || l.starts_with('#') || l.starts_with('!') || l.starts_with('[') || l.starts_with("@@") || l.contains("##") || l.contains("#@#") { continue; }
        let cand = if let Some(r) = l.strip_prefix("||") {
            let (dom, opts) = match r.split_once('^') { Some((d, o)) => (d, o), None => (r, "") };
            if dom.contains('/') || dom.contains('*') { continue; }
            if !opts.is_empty() && !(opts == "$third-party" || opts == "$3p" || opts.is_empty()) { continue; }
            dom.to_string()
        } else if l.starts_with("0.0.0.0 ") || l.starts_with("127.0.0.1 ") {
            l.split_whitespace().nth(1).unwrap_or("").split('#').next().unwrap_or("").to_string()
        } else if !l.contains(char::is_whitespace) && !l.contains('/') && !l.contains('*') && !l.contains('$') { l.to_string() } else { continue };
        let c = cand.to_lowercase();
        if matches!(c.as_str(), "localhost" | "localhost.localdomain" | "local" | "broadcasthost" | "ip6-localhost" | "0.0.0.0") { continue; }
        if valid_domain(&c) { v.push(c); }
    }
    v
}

pub fn load(kind: &str, text: &str) -> usize {
    let doms = parse(text);
    let n = doms.len();
    let mut g = L.write().unwrap();
    let l = g.get_or_insert_with(Lists::default);
    let set = match kind { "threat" => &mut l.threats, "adult" => &mut l.adult, _ => &mut l.ads };
    set.extend(doms);
    n
}
pub fn clear(kind: &str) {
    let mut g = L.write().unwrap();
    if let Some(l) = g.as_mut() { match kind { "threat" => l.threats.clear(), "adult" => l.adult.clear(), _ => l.ads.clear() } }
}
pub fn count(kind: &str) -> usize {
    let g = L.read().unwrap();
    g.as_ref().map(|l| match kind { "threat" => l.threats.len(), "adult" => l.adult.len(), _ => l.ads.len() }).unwrap_or(0)
}

fn hit(set: &HashSet<String>, host: &str) -> bool {
    let mut h = host;
    loop {
        if set.contains(h) { return true; }
        match h.split_once('.') { Some((_, rest)) if rest.contains('.') => h = rest, _ => return false }
    }
}
/// Known first-party CNAME-cloaked tracker / telemetry subdomain prefixes.
pub fn is_cname_tracker_subdomain(host: &str) -> bool {
    let label = host.split('.').next().unwrap_or("");
    matches!(label,
        "metrics" | "smetrics" | "telemetry" | "pixel" | "pixels" | "beacon" | "beacons"
        | "analytics" | "adservice" | "ads" | "trk" | "track" | "tracking"
        | "collect" | "omtrdc" | "eulerian" | "pardot" | "marketo" | "clicktrack"
    )
}
/// Block a sub-resource request? Same-site requests are allowed unless they hit a known CNAME-cloaked tracker subdomain.
pub fn should_block(request_url: &str, top_host: &str) -> bool {
    let host = host_of(request_url);
    if host.is_empty() { return false; }
    if !top_host.is_empty() && crate::hostcheck::registrable(&host) == crate::hostcheck::registrable(top_host) {
        return host != top_host && is_cname_tracker_subdomain(&host);
    }
    let g = L.read().unwrap();
    g.as_ref().map(|l| hit(&l.ads, &host) || hit(&l.threats, &host)).unwrap_or(false)
}
/// Is this page address on a malware/phishing list?
pub fn is_threat(url: &str) -> bool {
    let host = host_of(url);
    let g = L.read().unwrap();
    !host.is_empty() && g.as_ref().map(|l| hit(&l.threats, &host)).unwrap_or(false)
}
pub fn load_builtin() -> usize { load("ads", include_str!("../data/ads_builtin.txt")) }
/// Is this host (or a parent domain of it) on the downloaded adult host list?
pub fn is_adult_listed(host: &str) -> bool {
    let g = L.read().unwrap();
    !host.is_empty() && g.as_ref().map(|l| hit(&l.adult, host)).unwrap_or(false)
}
