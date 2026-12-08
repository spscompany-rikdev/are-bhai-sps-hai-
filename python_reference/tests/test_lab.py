import os, subprocess, sys, unittest
HERE = os.path.dirname(os.path.abspath(__file__))

class SpsLab(unittest.TestCase):
    def test_lab_tools_work_on_a_real_page(self):
        r = subprocess.run([sys.executable, "-W", "ignore", os.path.join(HERE, "lab_check.py")], capture_output=True, text=True, timeout=180)
        out = (r.stdout or "") + (r.stderr or "")
        self.assertEqual(r.returncode, 0, "\n".join(l for l in out.splitlines() if l.startswith("FAIL"))[-1500:] or out[-1500:])

if __name__ == "__main__":
    unittest.main()
