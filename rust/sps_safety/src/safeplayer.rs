//! Safe video player: adult-site detection, SafeSearch redirect and YouTube Restricted Mode. Port of looks_adult_host / sps_safe_search_redirect /
//! _sps_is_youtube_host from the Python browser (python_reference/src/sps_filter_engine.py and SPS_BROWSER.py), plus the downloaded adult host list
//! (blocker.rs, kind "adult"). Pure functions, no unsafe code.

const STRONG: &[&str] = &["porn", "xvideos", "xnxx", "xhamster", "redtube", "youporn", "spankbang", "brazzers", "chaturbate", "stripchat", "livejasmin", "bongacams",
    "onlyfans", "fansly", "rule34", "nhentai", "hentai", "hqporner", "eporner", "tnaflix", "tube8", "camsoda", "myfreecams", "xxx", "sexcam", "camgirl", "erotic",
    "xtube", "pornhub", "motherless", "efukt"];
const TOKENS: &[&str] = &["sex", "nude", "nudes", "nsfw", "fetish", "milf", "hentai", "xxx", "porno"];
/// Always-blocked sites, even before any list was downloaded (same seed as the Python browser).
pub const SEED_HOSTS: &[&str] = &["pornhub.com", "xvideos.com", "xnxx.com", "xhamster.com", "redtube.com", "youporn.com", "spankbang.com", "brazzers.com", "chaturbate.com",
    "stripchat.com", "livejasmin.com", "bongacams.com", "onlyfans.com", "fansly.com", "rule34.xxx", "nhentai.net", "hqporner.com", "eporner.com", "tnaflix.com", "tube8.com",
    "camsoda.com", "myfreecams.com", "motherless.com", "xtube.com", "efukt.com", "beeg.com", "porntrex.com", "pornone.com", "txxx.com", "hclips.com", "thumbzilla.com",
    "pornhubpremium.com", "xvideos2.com", "xnxx.tv", "xhamster2.com", "e-hentai.org", "gelbooru.com", "erome.com", "pornpics.com", "sex.com", "porn.com",
    "naughtyamerica.com", "realitykings.com", "bangbros.com"];

/// Keyword check on the host name only (never on the path, so a news article ABOUT the topic is not blocked).
pub fn looks_adult_host(host: &str) -> bool {
    let h = host.trim().trim_matches('.').to_ascii_lowercase();
    if h.is_empty() { return false; }
    let flat: String = h.chars().filter(|c| *c != '-' && *c != '.').collect();
    if STRONG.iter().any(|k| flat.contains(k)) { return true; }
    h.split(['.', '-', '_']).any(|t| TOKENS.contains(&t))
}

fn under(host: &str, domain: &str) -> bool { host == domain || (host.len() > domain.len() && host.ends_with(domain) && host.as_bytes()[host.len() - domain.len() - 1] == b'.') }

/// Should the Safe video player block this host? seed list + downloaded list + keywords.
pub fn is_adult(host: &str) -> bool {
    let h = host.trim().trim_matches('.').to_ascii_lowercase();
    if h.is_empty() { return false; }
    SEED_HOSTS.iter().any(|d| under(&h, d)) || crate::blocker::is_adult_listed(&h) || looks_adult_host(&h)
}

pub fn is_youtube_host(h: &str) -> bool {
    let h = h.to_ascii_lowercase();
    under(&h, "youtube.com") || under(&h, "youtube-nocookie.com") || h == "youtubei.googleapis.com" || h == "youtube.googleapis.com"
}

fn is_google_search_host(h: &str) -> bool {
    // (^|\.)google\.[a-z.]{2,6}$
    let mut rest = h;
    loop {
        if let Some(tld) = rest.strip_prefix("google.") {
            return (2..=6).contains(&tld.len()) && tld.bytes().all(|b| b.is_ascii_lowercase() || b == b'.');
        }
        match rest.split_once('.') { Some((_, r)) => rest = r, None => return false }
    }
}

/// Forces SafeSearch on Google / Bing / DuckDuckGo result pages. Returns the new URL, or None when nothing has to change.
/// Other query parameters are kept exactly as they were.
pub fn safe_search_redirect(url: &str) -> Option<String> {
    let (scheme, rest) = url.split_once("://")?;
    if scheme != "http" && scheme != "https" { return None; }
    let (rest, frag) = match rest.split_once('#') { Some((a, b)) => (a, Some(b)), None => (rest, None) };
    let (loc, query) = match rest.split_once('?') { Some((a, b)) => (a, b), None => (rest, "") };
    let (authority, path) = match loc.find('/') { Some(i) => (&loc[..i], &loc[i..]), None => (loc, "") };
    let host = authority.rsplit('@').next().unwrap_or("").split(':').next().unwrap_or("").to_ascii_lowercase();
    let pairs: Vec<&str> = if query.is_empty() { vec![] } else { query.split('&').collect() };
    let key_of = |p: &str| p.split('=').next().unwrap_or("").to_string();
    let (name, value) = if is_google_search_host(&host) && path == "/search" { ("safe", "active") }
        else if (host == "bing.com" || host.ends_with(".bing.com")) && path == "/search" { ("adlt", "strict") }
        else if matches!(host.as_str(), "duckduckgo.com" | "www.duckduckgo.com" | "html.duckduckgo.com") && pairs.iter().any(|p| key_of(p) == "q") { ("kp", "1") }
        else { return None };
    let want = format!("{}={}", name, value);
    // already correct: the (first) value of the parameter is the wanted one
    if let Some(p) = pairs.iter().find(|p| key_of(p) == name) { if **p == want { return None; } }
    let mut out: Vec<String> = pairs.iter().filter(|p| key_of(p) != name).map(|p| p.to_string()).collect();
    out.push(want);
    let mut s = format!("{}://{}{}?{}", scheme, authority, path, out.join("&"));
    if let Some(f) = frag { s.push('#'); s.push_str(f); }
    Some(s)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn adult_hosts() {
        for h in ["pornhub.com", "www.pornhub.com", "cdn.xvideos2.com", "x.rule34.xxx", "my-porn-site.net", "hot-xxx.org", "free.sex.example.com", "Nsfw.Example.com", "xnxx.tv."] { assert!(is_adult(h), "{}", h); }
        for h in ["", "google.com", "wikipedia.org", "essex.ac.uk", "sussex.ac.uk", "youtube.com", "news.bbc.co.uk"] { assert!(!is_adult(h), "{}", h); }
        assert!(!under("notpornhub.com", "pornhub.com"), "a longer name is not a sub-domain");
    }

    #[test]
    fn google_host_rule() {
        for h in ["google.com", "www.google.com", "google.co.uk", "www.google.com.bd"] { assert!(is_google_search_host(h), "{}", h); }
        for h in ["notgoogle.com", "google.evil.com.example", "google.", "example.com"] { assert!(!is_google_search_host(h), "{}", h); }
    }

    #[test]
    fn safe_search_google_bing_ddg() {
        assert_eq!(safe_search_redirect("https://www.google.com/search?q=cats").unwrap(), "https://www.google.com/search?q=cats&safe=active");
        assert_eq!(safe_search_redirect("https://www.google.com/search?q=cats&safe=off").unwrap(), "https://www.google.com/search?q=cats&safe=active");
        assert!(safe_search_redirect("https://www.google.com/search?q=cats&safe=active").is_none());
        assert_eq!(safe_search_redirect("https://www.google.co.uk/search?safe=images&q=a#top").unwrap(), "https://www.google.co.uk/search?q=a&safe=active#top");
        assert_eq!(safe_search_redirect("https://www.bing.com/search?q=x").unwrap(), "https://www.bing.com/search?q=x&adlt=strict");
        assert!(safe_search_redirect("https://www.bing.com/search?q=x&adlt=strict").is_none());
        assert_eq!(safe_search_redirect("https://duckduckgo.com/?q=x").unwrap(), "https://duckduckgo.com/?q=x&kp=1");
        assert!(safe_search_redirect("https://duckduckgo.com/?t=h").is_none(), "no query text: nothing to protect");
        assert!(safe_search_redirect("https://www.google.com/maps?q=x").is_none());
        assert!(safe_search_redirect("https://example.com/search?q=x").is_none());
        assert!(safe_search_redirect("ftp://www.google.com/search?q=x").is_none());
        assert!(safe_search_redirect("not a url").is_none());
        // no redirect loop: applying it twice changes nothing the second time
        let once = safe_search_redirect("https://www.google.com/search?q=a").unwrap();
        assert!(safe_search_redirect(&once).is_none());
        // user info / port do not fool the host check
        assert!(safe_search_redirect("https://www.google.com@evil.com/search?q=x").is_none());
        assert!(safe_search_redirect("https://www.google.com:443/search?q=x").is_some());
    }

    #[test]
    fn youtube_hosts() {
        for h in ["youtube.com", "www.youtube.com", "m.youtube.com", "youtube-nocookie.com", "www.youtube-nocookie.com", "youtubei.googleapis.com"] { assert!(is_youtube_host(h), "{}", h); }
        for h in ["notyoutube.com", "youtube.com.evil.org", "googlevideo.com"] { assert!(!is_youtube_host(h), "{}", h); }
    }

    #[test]
    fn downloaded_list_is_used() {
        crate::blocker::load("adult", "0.0.0.0 adult-test-host.example\n");
        assert!(is_adult("adult-test-host.example") && is_adult("cdn.adult-test-host.example"));
        crate::blocker::clear("adult");
        assert!(!is_adult("adult-test-host.example"));
    }
}
