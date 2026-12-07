use sps_safety::{blocker, vault};
#[test] fn vault_roundtrip_and_failures() {
    let blob = vault::encrypt("correct horse", "{\"a\":1}").unwrap();
    assert_eq!(vault::decrypt("correct horse", &blob).unwrap(), "{\"a\":1}");
    assert!(vault::decrypt("wrong", &blob).is_none());
    let mut bytes = vault::b64d(&blob).unwrap(); let n = bytes.len(); bytes[n - 1] ^= 1;
    assert!(vault::decrypt("correct horse", &vault::b64e(&bytes)).is_none());
    assert!(vault::encrypt("", "x").is_none());
    assert_ne!(vault::encrypt("p", "same").unwrap(), vault::encrypt("p", "same").unwrap()); // fresh salt+nonce each time
}
#[test] fn b64() { for s in ["", "a", "ab", "abc", "abcd\u{0}\u{ff}"] { assert_eq!(vault::b64d(&vault::b64e(s.as_bytes())).unwrap(), s.as_bytes()); } }
#[test] fn parse_formats() {
    let v = blocker::parse("# c\n! c\n0.0.0.0 ads.example.com\n127.0.0.1 localhost\n||tracker.net^\n||x.com^$third-party\n||bad.com/path\n@@||ok.com^\nexample.org##.ad\nplain.io\n||p.com^$script\n");
    assert_eq!(v, vec!["ads.example.com", "tracker.net", "x.com", "plain.io"]);
}
#[test] fn blocking_rules() {
    blocker::load("ads", "||ads.example.com^\ntracker.net\n"); blocker::load("threat", "0.0.0.0 evil-phish.xyz\n");
    assert!(blocker::should_block("https://tracker.net/p.js", "news.org"));
    assert!(blocker::should_block("https://sub.tracker.net/p.js", "news.org"));       // subdomain of a listed domain
    assert!(!blocker::should_block("https://tracker.net/p.js", "www.tracker.net"));   // same site: never
    assert!(!blocker::should_block("https://nottracker.net/", "news.org"));            // not a suffix match on text
    assert!(blocker::is_threat("https://evil-phish.xyz/login"));
    assert!(!blocker::is_threat("https://example.org/"));
    assert!(blocker::count("ads") >= 2);
}
