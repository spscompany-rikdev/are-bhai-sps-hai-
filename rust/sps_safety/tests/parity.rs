use sps_safety::*;
fn lvl(u: &str) -> &'static str { page_check(u).level.as_str() }
#[test] fn real_banks_ok() {
    for u in ["https://www.hdfcbank.com/login", "https://onlinesbi.sbi/", "https://www.google.co.in/", "https://www.amazon-adsystem.com/x", "https://paytmbank.com", "https://www.paypal.com/signin", "https://purchase.com"] {
        assert_eq!(lvl(u), "ok", "{u}");
    }
}
#[test] fn fakes_high() {
    for u in ["https://hdfcbnak.com", "https://paypa1.com/login", "https://hdfcbank-login.com", "https://sbi-secure.co.in", "https://paypal.com-secure.xyz", "https://hdfc-bank-login.com", "https://www.hdfcbank.com@evil.xyz/"] {
        assert_eq!(lvl(u), "high", "{u}");
    }
}
#[test] fn http_and_ip() {
    assert_eq!(lvl("http://hdfcbank.com"), "high");
    assert_eq!(lvl("http://example.org"), "medium");
    assert_eq!(lvl("https://192.168.1.1"), "medium");
    assert_eq!(lvl("file:///c:/x"), "none");
}
#[test] fn same_name_other_tld_medium() { assert_eq!(lvl("https://hdfcbank.net"), "medium"); }
#[test] fn registrable_two_part() { assert_eq!(registrable("a.b.co.uk"), "b.co.uk"); assert_eq!(registrable("www.x.com"), "x.com"); }
#[test] fn financial() { assert!(is_financial("netbanking.xyz.com")); assert!(is_financial("www.hdfcbank.com")); assert!(!is_financial("www.google.com")); }
#[test] fn downloads() {
    use download::*;
    assert_eq!(check_filename("invoice.pdf.exe").0, Verdict::Block);
    assert_eq!(check_filename("setup.exe").0, Verdict::Warn);
    assert_eq!(check_filename("photo.png").0, Verdict::Allow);
    assert_eq!(check_filename("report\u{202e}fdp.exe").0, Verdict::Block);
}
#[test] fn audit_score() {
    let (s, bad) = settings::audit(|_| None);
    assert!(s < 100 && !bad.is_empty());
    let (s2, bad2) = settings::audit(|k| settings::HARDEN.iter().find(|(x, _, _)| *x == k).map(|(_, v, _)| *v));
    assert_eq!((s2, bad2.len()), (100, 0));
}
#[test] fn json_ok() {
    let j = ffi::page_check_json("https://hdfcbnak.com/\"x");
    assert!(j.contains("\"level\":\"high\""));
}
