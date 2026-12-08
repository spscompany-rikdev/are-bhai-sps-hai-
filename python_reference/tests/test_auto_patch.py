import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
import auto_patch as A

def rel(*vs, yanked=()):
    return {v: [{"yanked": v in yanked}] for v in vs}

class T(unittest.TestCase):
    def test_stays_in_minor_and_stable(self):
        r = rel("6.11.2", "6.11.3", "6.11.4rc1", "6.12.0", "6.11.5", "7.0.0")
        self.assertEqual(A.pick_newest("6.11.2", r, "minor"), "6.11.5")
    def test_never_downgrades_or_crosses_minor(self):
        self.assertIsNone(A.pick_newest("6.11.2", rel("6.10.9", "6.12.0", "6.11.2"), "minor"))
    def test_yanked_is_skipped(self):
        self.assertEqual(A.pick_newest("6.11.2", rel("6.11.3", "6.11.4", yanked=("6.11.4",)), "minor"), "6.11.3")
    def test_calendar_versions(self):
        self.assertEqual(A.pick_newest("2026.7.22", rel("2026.9.1", "2026.8.2"), "major"), "2026.9.1")
    def test_plan_and_apply_keep_comments(self):
        text = "# c\nPyQt6==6.11.0\nPyQt6-Qt6==6.11.2   # engine\nflask==1.0\n"
        ch = A.plan(text, fetch=lambda p: rel("6.11.1", "6.11.3") if p == "PyQt6-Qt6" else rel("6.11.0"))
        self.assertEqual(ch, {"PyQt6-Qt6": ("6.11.2", "6.11.3")})
        out = A.apply_changes(text, ch)
        self.assertIn("PyQt6-Qt6==6.11.3   # engine", out); self.assertIn("flask==1.0", out); self.assertIn("PyQt6==6.11.0", out)
    def test_pypi_down_is_not_fatal(self):
        def boom(p): raise OSError("offline")
        self.assertEqual(A.plan("PyQt6==6.11.0\n", fetch=boom), {})
    def test_next_version(self):
        self.assertEqual(A.next_version("40.2.0"), "40.2.1"); self.assertEqual(A.next_version("41.0"), "41.0.1")
    def test_real_requirements_file_is_understood(self):
        pins = A.read_pins(open(A.REQ, encoding="utf-8").read())
        self.assertIn("PyQt6-WebEngine-Qt6", pins)
        self.assertTrue(set(A.POLICY) >= {"PyQt6", "PyQt6-Qt6", "PyQt6-WebEngine", "PyQt6-WebEngine-Qt6"})

    def test_workflows_fail_safe(self):
        root = os.path.join(os.path.dirname(__file__), "..", ".github", "workflows")
        b = open(os.path.join(root, "build.yml"), encoding="utf-8").read(); a = open(os.path.join(root, "auto-patch.yml"), encoding="utf-8").read()
        self.assertIn("auto-patch-rollback", b); self.assertIn("git revert --no-edit", b)
        self.assertIn("Install test of the real installer", b); self.assertIn("--selftest", b)
        self.assertIn("Auto-patch stopped", a); self.assertIn("steps.test.outcome == 'failure'", a)

if __name__ == "__main__":
    unittest.main()
