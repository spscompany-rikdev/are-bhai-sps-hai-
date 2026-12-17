"""Verify security workflows, Dependabot config, and core browser hardening invariants."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent


def check_files_exist():
    required = [
        ".github/dependabot.yml",
        ".github/workflows/codeql.yml",
        ".github/workflows/security.yml",
        ".github/workflows/cef-update.yml",
        ".github/workflows/ci.yml",
        "SECURITY.md",
    ]
    for rel in required:
        p = ROOT / rel
        assert p.exists() and p.stat().st_size > 50, f"Missing or empty security file: {rel}"


def check_yaml_if_available():
    try:
        import yaml  # type: ignore
    except ImportError:
        print("note: PyYAML not installed; skipping YAML parse check")
        return
    for rel in [
        ".github/dependabot.yml",
        ".github/workflows/codeql.yml",
        ".github/workflows/security.yml",
        ".github/workflows/cef-update.yml",
        ".github/workflows/ci.yml",
    ]:
        data = yaml.safe_load((ROOT / rel).read_text(encoding="utf-8"))
        assert isinstance(data, dict) and data, f"Invalid YAML structure in {rel}"


def check_dependabot():
    txt = (ROOT / ".github/dependabot.yml").read_text(encoding="utf-8")
    for eco in ("cargo", "github-actions", "pip"):
        assert f'package-ecosystem: "{eco}"' in txt, f"Dependabot missing ecosystem: {eco}"


def check_codeql():
    txt = (ROOT / ".github/workflows/codeql.yml").read_text(encoding="utf-8")
    for lang in ("javascript-typescript", "python", "cpp"):
        assert lang in txt, f"CodeQL missing language: {lang}"
    assert "DSPS_BUILD_APP=OFF" in txt, "CodeQL C++ build must disable CEF app dependency"


def check_security_workflow():
    txt = (ROOT / ".github/workflows/security.yml").read_text(encoding="utf-8")
    for marker in (
        "-fsanitize=address,undefined",
        "cargo clippy",
        "cargo audit",
        "bandit",
        "semgrep scan",
        "gitleaks/gitleaks-action",
    ):
        assert marker in txt, f"security.yml missing check: {marker}"


def check_browser_hardening():
    shell_h = (ROOT / "cpp/shell.h").read_text(encoding="utf-8")
    shell_cc = (ROOT / "cpp/shell.cc").read_text(encoding="utf-8")
    settings_cc = (ROOT / "cpp/shell_settings.cc").read_text(encoding="utf-8")

    # Thread-safe Store + Copy on Save
    assert "recursive_mutex mu_" in shell_h, "Store must guard access with recursive_mutex"
    assert "v->SetDictionary(root_->Copy(false));" in shell_cc, "Store::Save must copy root_"

    # Isolated DevTools client & safe DoClose
    assert "class DevToolsClient" in shell_cc, "DevTools must use an isolated DevToolsClient"
    assert "class DevToolsLifeSpan" in shell_cc, "DevTools must use an isolated DevToolsLifeSpan"
    assert "if (shell_->IsDevToolsBrowser(b) || shell_->IsPopupWinBrowser(b)) return false; return !shell_->WindowCloseRequested();" in shell_cc

    # Regular browser contexts must NEVER enable universal/file access from file URLs
    assert re.search(
        r'PrefBool\(ctx,\s*"webkit\.webprefs\.allow_universal_access_from_file_urls",\s*false\)',
        settings_cc,
    ), "Normal tab context must keep allow_universal_access_from_file_urls=false"
    assert re.search(
        r'PrefBool\(ctx,\s*"webkit\.webprefs\.allow_file_access_from_file_urls",\s*false\)',
        settings_cc,
    ), "Normal tab context must keep allow_file_access_from_file_urls=false"

    # WebRTC leak protection & Safe Browsing phone-home disabled
    assert 'PrefBool(ctx, "webrtc.nonproxied_udp_enabled", false)' in settings_cc
    assert 'PrefBool(ctx, "safebrowsing.enabled", false)' in settings_cc

    # Renderer IsOwnUi strict prefix & traversal check
    app_cc = (ROOT / "cpp/app.cc").read_text(encoding="utf-8")
    assert 'platform::FileUrl(platform::ExeDir() + "/ui/")' in app_cc, "IsOwnUi must match exact exe_dir/ui/ prefix"

    # Math solver must use ast.parse, never eval()
    lab_py = (ROOT / "python/sps_agent/lab_core.py").read_text(encoding="utf-8")
    assert "eval(expr" not in lab_py and "_ast.parse" in lab_py, "lab_core.py must use AST evaluation, not eval()"

    # RSS reader must enforce http(s) scheme before openUrl
    pf_js = (ROOT / "ui/assets/panel_features.js").read_text(encoding="utf-8")
    assert "test(a.dataset.rlk)" in pf_js and "https?:" in pf_js, "RSS reader must allow only http(s) URLs"


if __name__ == "__main__":
    check_files_exist()
    check_yaml_if_available()
    check_dependabot()
    check_codeql()
    check_security_workflow()
    check_browser_hardening()
    print("OK all security pipeline & hardening checks passed")
