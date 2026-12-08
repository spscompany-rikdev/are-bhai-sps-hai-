import os, sys, datetime, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
import threat_watch as W

KEV = {"vulnerabilities": [
    {"cveID": "CVE-2026-1", "vendorProject": "Google", "product": "Chromium V8", "vulnerabilityName": "V8 type confusion", "dateAdded": "2026-11-10", "shortDescription": "x"},
    {"cveID": "CVE-2026-2", "vendorProject": "Google", "product": "Android", "vulnerabilityName": "Android kernel", "dateAdded": "2026-11-10", "shortDescription": "x"},
    {"cveID": "CVE-2026-3", "vendorProject": "Qt", "product": "Qt", "vulnerabilityName": "Qt flaw", "dateAdded": "2026-10-01", "shortDescription": "old"},
    {"cveID": "CVE-2026-4", "vendorProject": "Microsoft", "product": "Windows", "vulnerabilityName": "Windows", "dateAdded": "2026-11-11", "shortDescription": "x"},
    {"cveID": "CVE-2026-5", "vendorProject": "Other", "product": "Python", "vulnerabilityName": "Python flaw", "dateAdded": "2026-11-11", "shortDescription": "x"}]}

class T(unittest.TestCase):
    def test_filter(self):
        r = W.matching(KEV, 14, today=datetime.date(2026, 11, 12))
        self.assertEqual([x["cve"] for x in r], ["CVE-2026-5", "CVE-2026-1"])      # newest first; Android, Windows, old Qt skipped
    def test_bad_dates_ignored(self):
        self.assertEqual(W.matching({"vulnerabilities": [{"cveID": "x", "product": "Chromium", "dateAdded": "bad"}]}), [])
    def test_workflow_present(self):
        wf = open(os.path.join(os.path.dirname(__file__), "..", ".github", "workflows", "threat-watch.yml"), encoding="utf-8").read()
        self.assertIn("threat_watch.py", wf); self.assertIn("gh workflow run auto-patch.yml", wf)
if __name__ == "__main__": unittest.main()
