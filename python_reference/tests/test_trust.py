import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "src"))
import sps_trust as T

def high(h, url=""): return [t for s, t in T.analyze_host(h, url) if s == "high"]

class TrustTests(unittest.TestCase):
    def test_fakes_are_caught(self):
        for h in ("hdfcbank-login.com", "hdfc-bank-login.com", "hdfcbank.com.evil.xyz", "paypa1.com", "g00gle.com", "sbi-secure.co.in",
                  "chase-secure.com", "lcicibank.com", "axisbank-kyc.in", "amaz0n-pay.com", "phonepe.com.refund-help.top", "hdfcbnak.com",
                  "xn--pypal-4ve.com", "secure-paypal.com", "icicibank.com.login-verify.net"):
            self.assertTrue(high(h), h)
    def test_real_sites_are_not_flagged_high(self):
        for h in ("hdfcbank.com", "netbanking.hdfcbank.com", "www.sbi.co.in", "onlinesbi.sbi", "paypal.com", "www.paypal.com", "secure.icicibank.com",
                  "google.co.in", "amazon.co.uk", "amazon-adsystem.com", "paytmbank.com", "chase.com", "wikipedia.org", "github.com", "flipkart.com",
                  "purchase.com", "bankrate.com", "nerdwallet.com", "irctc.co.in", "incometax.gov.in", "bobwallet.com", "example.com", "claude.ai", "python.org"):
            self.assertFalse(high(h), (h, T.analyze_host(h)))
    def test_same_name_other_ending_is_only_a_warning(self):
        r = T.analyze_host("icicibank.co")
        self.assertTrue(r and all(s == "medium" for s, _ in r))
    def test_at_sign_and_ip(self):
        self.assertTrue(high("evil.com", "https://hdfcbank.com@evil.com/login"))
        self.assertEqual(T.analyze_host("192.168.4.4")[0][0], "medium")
    def test_registrable(self):
        self.assertEqual(T.registrable("a.b.sbi.co.in"), "sbi.co.in"); self.assertEqual(T.registrable("x.y.paypal.com"), "paypal.com")
    def test_financial_detection(self):
        self.assertTrue(T.is_financial("netbanking.hdfcbank.com")); self.assertTrue(T.is_financial("bank.example.com"))
        self.assertFalse(T.is_financial("google.com")); self.assertFalse(T.is_financial("example.com"))
    def test_page_check(self):
        self.assertEqual(T.page_check("http://hdfcbank.com/login")["level"], "high")           # not encrypted + bank
        self.assertEqual(T.page_check("https://hdfcbank.com/login")["level"], "ok")
        self.assertEqual(T.page_check("https://hdfcbank-login.com/")["level"], "high")
        self.assertEqual(T.page_check("file:///x.html")["level"], "none")
    def test_audit_and_hardening(self):
        score, bad = T.audit({"https_only": False, "js_popups": True})
        self.assertLess(score, 100); self.assertIn("https_only", [b[0] for b in bad])
        full = T.hardened_values(); self.assertEqual(T.audit(full), (100, []))
        weaker = dict(full, safe_browsing=False); self.assertEqual([b[0] for b in T.audit(weaker)[1]], ["safe_browsing"])
    def test_every_hardening_key_exists_in_the_browser(self):
        src = open(os.path.join(os.path.dirname(__file__), "..", "src", "SPS_BROWSER.py"), encoding="utf-8").read()
        for k in T.HARDEN:
            self.assertIn('"%s"' % k, src, k)

if __name__ == "__main__":
    unittest.main()
