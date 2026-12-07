//! Small request / response policies used by the settings "XSS auditing", "HSTS check" and "third-party" rules (safe Rust, no network).
use crate::hostcheck::registrable;

fn hexv(b: u8) -> Option<u8> {
    match b {
        b'0'..=b'9' => Some(b - b'0'),
        b'a'..=b'f' => Some(b - b'a' + 10),
        b'A'..=b'F' => Some(b - b'A' + 10),
        _ => None,
    }
}

/// Percent-decoding that never fails (bad escapes stay as they are); '+' becomes a space. Invalid UTF-8 is replaced.
fn pct_decode(s: &str) -> String {
    let b = s.as_bytes();
    let mut o: Vec<u8> = Vec::with_capacity(b.len());
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'%' && i + 2 < b.len() && i + 2 <= (b.len() - 1) {
            if let (Some(h), Some(l)) = (hexv(b[i + 1]), hexv(b[i + 2])) {
                o.push(h * 16 + l);
                i += 3;
                continue;
            }
        }
        o.push(if b[i] == b'+' { b' ' } else { b[i] });
        i += 1;
    }
    String::from_utf8_lossy(&o).into_owned()
}

const TAGS: &[&str] = &["script", "img", "svg", "iframe", "body", "object", "embed", "link", "meta", "style", "input", "details", "marquee", "video", "audio", "math", "base", "form", "a", "button", "select", "textarea"];

fn has_event_handler(s: &str) -> bool {
    // on<letters> followed (after optional spaces) by '='
    let b = s.as_bytes();
    let mut i = 0;
    while i + 3 < b.len() {
        if b[i] == b'o' && b[i + 1] == b'n' && b[i + 2].is_ascii_alphabetic() {
            let mut j = i + 2;
            while j < b.len() && b[j].is_ascii_alphabetic() {
                j += 1;
            }
            while j < b.len() && b[j] == b' ' {
                j += 1;
            }
            if j < b.len() && b[j] == b'=' && (i == 0 || !b[i - 1].is_ascii_alphanumeric()) {
                return true;
            }
        }
        i += 1;
    }
    false
}

fn suspicious_value(v: &str) -> bool {
    let d = pct_decode(&pct_decode(v)).to_lowercase(); // twice: "%253Cscript" is a common trick
    let t = d.trim_start();
    if t.starts_with("javascript:") || t.starts_with("vbscript:") || t.starts_with("data:text/html") {
        return true;
    }
    let squeezed: String = d.chars().filter(|c| !c.is_whitespace() && *c != '\0').collect();
    if squeezed.contains("<script") || squeezed.contains("</script") {
        return true;
    }
    let mut from = 0;
    while let Some(p) = d[from..].find('<') {
        let at = from + p + 1;
        let rest = d[at..].trim_start_matches('/');
        for tag in TAGS {
            if let Some(tail) = rest.strip_prefix(tag) {
                let after = tail.chars().next();
                if matches!(after, Some(' ') | Some('/') | Some('>') | Some('\t') | Some('\n') | None) {
                    let end = rest.find('>').unwrap_or(rest.len());
                    let inner = &rest[..end];
                    if has_event_handler(inner) || inner.contains("src=") || inner.contains("href=javascript") || inner.contains("javascript:") || matches!(*tag, "iframe" | "object" | "embed" | "svg" | "script") {
                        return true;
                    }
                }
            }
        }
        from = at;
        if from >= d.len() {
            break;
        }
    }
    false
}

/// True when the address carries what looks like an injected script (reflected XSS attempt): a tag with an event handler, a script/iframe tag,
/// or a parameter that starts with javascript:, in the query or the fragment. Only the part after the host is looked at.
pub fn xss_suspect(url: &str) -> bool {
    let lower = url.to_ascii_lowercase();
    if !(lower.starts_with("http://") || lower.starts_with("https://")) {
        return false;
    }
    let rest = &url[url.find("://").map(|i| i + 3).unwrap_or(0)..];
    let tail = match rest.find(['/', '?', '#']) {
        Some(i) => &rest[i..],
        None => return false,
    };
    // the path can carry a payload too, so everything after the host is checked, split into query parameters
    let mut pieces: Vec<&str> = Vec::new();
    for part in tail.split(['?', '#', '&', ';']) {
        pieces.push(part.split_once('=').map(|x| x.1).unwrap_or(part));
        pieces.push(part);
    }
    pieces.into_iter().any(suspicious_value)
}

/// "Strict-Transport-Security" header value -> (max-age in seconds, includeSubDomains). None when there is no valid max-age.
pub fn hsts_parse(value: &str) -> Option<(u64, bool)> {
    let mut max: Option<u64> = None;
    let mut sub = false;
    for d in value.split(';') {
        let d = d.trim();
        let low = d.to_ascii_lowercase();
        if let Some(v) = low.strip_prefix("max-age") {
            let v = v.trim_start().strip_prefix('=')?.trim().trim_matches('"');
            max = Some(v.parse::<u64>().ok()?);
        } else if low == "includesubdomains" {
            sub = true;
        }
    }
    max.map(|m| (m, sub))
}

/// Same registrable domain (eTLD+1 by the crate's rules) counts as first party.
pub fn same_site(a: &str, b: &str) -> bool {
    let (a, b) = (a.trim_end_matches('.').to_ascii_lowercase(), b.trim_end_matches('.').to_ascii_lowercase());
    if a.is_empty() || b.is_empty() {
        return true;
    }
    a == b || registrable(&a) == registrable(&b)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn xss_detects_payloads() {
        for u in [
            "https://x.com/?q=<script>alert(1)</script>",
            "https://x.com/?q=%3Cscript%3Ealert(1)%3C/script%3E",
            "https://x.com/?q=%253Cscript%253Ealert(1)",
            "https://x.com/s?name=<img src=x onerror=alert(1)>",
            "https://x.com/s?name=%3Cimg%20src%3Dx%20onerror%3Dalert(1)%3E",
            "https://x.com/s?u=javascript:alert(1)",
            "https://x.com/s?u=%20javascript%3Aalert(1)",
            "https://x.com/page#<svg/onload=alert(1)>",
            "https://x.com/s?a=1&b=<iframe src=//evil>",
            "https://x.com/s?a=data:text/html,<b>x</b>",
            "https://x.com/<script>alert(1)</script>",
            "http://x.com/?q=<SCRIPT >alert(1)",
            "https://x.com/?q=<body onload=alert(1)>",
        ] {
            assert!(xss_suspect(u), "{}", u);
        }
    }

    #[test]
    fn xss_ignores_normal_addresses() {
        for u in [
            "https://example.com/",
            "https://example.com/search?q=how+to+write+a+script",
            "https://example.com/search?q=javascript+tutorial",
            "https://example.com/?redirect=https%3A%2F%2Fother.example%2Fpath%3Fa%3D1",
            "https://example.com/a?b=1&c=2#section-3",
            "https://example.com/?q=1+%3C+2+and+3+%3E+2",
            "https://example.com/?on=1&one=2",
            "https://example.com/?q=<3 love",
            "ftp://example.com/?q=<script>",
            "https://example.com",
            "https://example.com/?q=a%2",
            "https://example.com/?q=%",
        ] {
            assert!(!xss_suspect(u), "{}", u);
        }
    }

    #[test]
    fn hsts_header() {
        assert_eq!(hsts_parse("max-age=31536000; includeSubDomains; preload"), Some((31536000, true)));
        assert_eq!(hsts_parse("max-age=0"), Some((0, false)));
        assert_eq!(hsts_parse("MAX-AGE = \"600\""), Some((600, false)));
        assert_eq!(hsts_parse("includeSubDomains"), None);
        assert_eq!(hsts_parse("max-age=abc"), None);
        assert_eq!(hsts_parse(""), None);
    }

    #[test]
    fn third_party() {
        assert!(same_site("a.example.com", "b.example.com"));
        assert!(same_site("example.com", "example.com"));
        assert!(!same_site("tracker.net", "example.com"));
        assert!(same_site("", "example.com"));
        assert!(!same_site("example.co.uk", "other.co.uk"));
        assert!(same_site("www.example.co.uk", "shop.example.co.uk"));
    }
}
