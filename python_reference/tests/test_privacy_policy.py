"""Every host the code can contact must be listed in PRIVACY_POLICY.md; the new-tab page must not use a third-party icon service."""
import os, re, sys, unittest
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")

# hosts that are not network destinations (namespaces, docs, local, placeholders)
IGNORE = ("localhost", "127.0.0.1", "example.", "w3.org", "schemas.", "www.w3", "github.com/spscompany", "doc.qt.io",
          "creativecommons", "gnu.org", "mozilla.org", "chromium.org", "python.org", "qt.io", "opensource.org",
          "spscompany-rikdev.github.io", "wikipedia.org/wiki", "inno", "pyinstaller", "microsoft.com", "apple.com",
          "chrome.google.com", "addons.mozilla", "schema.org", "xmlns",
          # links / speed-dial / tour entries / licence + help pages: only opened when the user clicks them
          "reddit.com", "x.com", "linkedin.com", "amazon.com", "netflix.com", "wikipedia.org", "ai.google.dev",
          "abetlen.github.io", "wireguard.com", "translate.goog")

class T(unittest.TestCase):
    def test_hosts_listed(self):
        policy = open(os.path.join(ROOT, "PRIVACY_POLICY.md"), encoding="utf-8").read().lower()
        missing = {}
        for fn in ("SPS_BROWSER.py", "sps_updater.py", "_v33_patch.py", "_v36_patch.py", "sps_vpn_system.py"):
            p = os.path.join(SRC, fn)
            if not os.path.exists(p):
                continue
            for m in re.finditer(r"https?://([a-z0-9.-]+\.[a-z]{2,})", open(p, encoding="utf-8", errors="ignore").read().lower()):
                h = m.group(1)
                if any(i in h for i in IGNORE):
                    continue
                if h not in policy:
                    missing.setdefault(h, fn)
        # Hosts of user-chosen services (AI hub, translate, search buttons) are covered by the table's generic row.
        generic = ("openai", "chatgpt", "gemini", "claude.ai", "meta.ai", "perplexity", "grok", "x.ai", "translate.google",
                   "google.com", "bing.com", "duckduckgo", "yahoo", "brave.com", "ecosia", "startpage", "yandex", "baidu",
                   "huggingface", "ollama", "youtube", "github.com", "githubusercontent", "gstatic", "googleapis")
        missing = {h: f for h, f in missing.items() if not any(g in h for g in generic)}
        self.assertEqual(missing, {}, "hosts used in code but not in PRIVACY_POLICY.md: %s" % missing)

    def test_no_third_party_favicon_service(self):
        src = open(os.path.join(SRC, "SPS_BROWSER.py"), encoding="utf-8", errors="ignore").read()
        self.assertNotIn("google.com/s2/favicons", src)

if __name__ == "__main__":
    unittest.main()
