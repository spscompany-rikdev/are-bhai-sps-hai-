use sps_safety::update::*;
const NOTICE: &str = include_str!("data/notice.txt");
const PK: &str = include_str!("data/test_pubkey.txt");
#[test] fn accepts_python_signed_notice() {
    let n = best_notice(NOTICE, PK, "40.2.0").unwrap();
    assert_eq!((n.version.as_str(), n.size, n.mandatory), ("41.0.0", 5_000_000, true));
}
#[test] fn rejects_same_or_older() { assert!(best_notice(NOTICE, PK, "41.0.0").is_err()); assert!(best_notice(NOTICE, PK, "42.0").is_err()); }
#[test] fn rejects_tampering() {
    for bad in [NOTICE.replace("example.org", "evil.example"), NOTICE.replace("size: 5000000", "size: 5000001"), NOTICE.replace("mandatory: yes", "mandatory: no"), NOTICE.replace("https://", "http://")] {
        assert!(best_notice(&bad, PK, "40.0.0").is_err());
    }
}
#[test] fn rejects_wrong_key() { assert!(best_notice(NOTICE, &"11".repeat(32), "40.0.0").is_err()); assert!(best_notice(NOTICE, &"00".repeat(32), "40.0.0").is_err()); }
#[test] fn version_parse() { assert_eq!(parse_version("v1.2"), Some([1, 2, 0, 0])); assert!(parse_version("1").is_none()); assert!(parse_version("1.x").is_none()); }
#[test] fn accepts_ci_make_notice_output() {
    let n = best_notice(include_str!("data/n2.txt"), include_str!("data/pk2.txt"), "0.1.0").unwrap();
    assert_eq!(n.version, "9.0.0");
}
