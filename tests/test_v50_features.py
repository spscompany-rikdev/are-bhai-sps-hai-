#!/usr/bin/env python3
"""Verification tests for V50 Free Browser Parity features."""
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def test_settings_generated():
    cat = (ROOT / "ui" / "assets" / "settings_catalog.js").read_text(encoding="utf-8")
    gen_h = (ROOT / "cpp" / "settings_gen.h").read_text(encoding="utf-8")
    expected_keys = [
        "security_level",
        "tracking_prevention_preset",
        "window_letterboxing",
        "de_amp_links",
        "wayback_404_prompt",
        "forgetful_browsing",
        "duck_player_youtube",
        "private_pin_lock",
        "workspaces_enabled",
        "auto_archive_tabs_hours",
        "spatial_navigation",
        "tab_peek_enabled",
        "two_level_tab_stacks",
        "web_panels_enabled",
        "ui_sound_effects",
        "ui_sound_volume",
        "web_shader_preset",
        "panic_button_hotkey",
        "newtab_live_wallpaper",
        "newtab_dashboard_widgets",
        "memory_saver_mode",
        "efficiency_mode",
        "cpu_limiter_pct",
        "ram_limiter_mb",
        "net_limiter_kbps",
        "kids_mode_enabled",
    ]
    for k in expected_keys:
        assert f'"{k}"' in cat, f"Missing {k} in settings_catalog.js"
        assert f'"{k}"' in gen_h, f"Missing {k} in settings_gen.h"


def test_guard_shims():
    g = (ROOT / "ui" / "assets" / "guard.js").read_text(encoding="utf-8")
    for marker in [
        "window_letterboxing",
        "de_amp_links",
        "wayback_404_prompt",
        "web_shader_preset",
        "spatial_navigation",
        "duck_player_youtube",
        "__sps_zap_",
        "__sps_boost_",
    ]:
        assert marker in g, f"Missing {marker} in guard.js"


def test_lab_tools_exported():
    lab = (ROOT / "ui" / "assets" / "lab_tools.js").read_text(encoding="utf-8")
    for name in [
        "Local Page Audit (Lighthouse)",
        "CSS Coverage",
        "Web Vitals & FPS HUD",
        "Distraction Control (Zap)",
        "Page Boost (Visual Editor)",
        "Neural Read Aloud Bar",
        "Responsive Viewport Tester",
        "Pretty-Print View Source",
        "Math solver",
        "Data URI maker",
    ]:
        assert name in lab, f"Missing {name} in lab_tools.js"


def test_ui_modules():
    ch = (ROOT / "ui" / "chrome.html").read_text(encoding="utf-8")
    for marker in ["b-fire", "b-wpan", "sps-ws-bar", "togglePanic", "spsPeekUrl", "playUiSound"]:
        assert marker in ch, f"Missing {marker} in chrome.html"

    nt = (ROOT / "ui" / "newtab.html").read_text(encoding="utf-8")
    for marker in ["sps-live-wp", "sps-nt-widgets", "aurora", "starfield", "cybergrid"]:
        assert marker in nt, f"Missing {marker} in newtab.html"

    ph = (ROOT / "ui" / "panel.html").read_text(encoding="utf-8")
    assert '["power","Power Suite","bolt"]' in ph
    assert "power:vPower" in ph

    pf = (ROOT / "ui" / "assets" / "panel_features.js").read_text(encoding="utf-8")
    for fn in ["openCollections", "openRss", "openGx", "openRecorder", "openUserscripts", "openChains", "openPad", "openImp"]:
        assert fn in pf, f"Missing {fn} in panel_features.js"

    ai = (ROOT / "ui" / "assets" / "ai_panel.js").read_text(encoding="utf-8")
    for marker in ["ai-sum", "ai-at", "ai-hmw"]:
        assert marker in ai, f"Missing {marker} in ai_panel.js"


def test_js_syntax():
    for rel in [
        "ui/assets/guard.js",
        "ui/assets/lab_text.js",
        "ui/assets/lab_tools.js",
        "ui/assets/settings_catalog.js",
        "ui/assets/panel_features.js",
        "ui/assets/ai_panel.js",
    ]:
        r = subprocess.run(["node", "--check", str(ROOT / rel)], capture_output=True, text=True)
        assert r.returncode == 0, f"node --check failed on {rel}: {r.stderr}"




def test_android_power_suite():
    ps = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "PowerSuite.java").read_text(encoding="utf-8")
    for m in ["Fire Burn", "Web Shaders", "Zap Popups", "Page Audit", "Collections", "RSS Reader", "Web Vitals HUD", "Security Level", "Math Solver", "Scratchpad", "Clean YouTube", "Wayback 404"]:
        assert m in ps, f"Missing {m} in Android PowerSuite.java"
    ma = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "MainActivity.java").read_text(encoding="utf-8")
    assert "openPowerSuite" in ma, "MainActivity.java missing openPowerSuite"



def test_v51_e2ee_and_banking():
    g = (ROOT / "ui" / "assets" / "guard.js").read_text(encoding="utf-8")
    for m in ["V51 Bank-Grade Security Hardening", "sps-bank-phish", "getDisplayMedia", "Bank-Safe Active"]:
        assert m in g, f"Missing {m} in guard.js"

    sy = (ROOT / "ui" / "pages" / "sync.html").read_text(encoding="utf-8")
    for m in ["PBKDF2-SHA256", "AES-GCM", "310000", "SPSSYNC2:", "e2-exp", "e2-imp"]:
        assert m in sy, f"Missing {m} in sync.html"

    se = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "SyncE2EE.java").read_text(encoding="utf-8")
    for m in ["PBKDF2WithHmacSHA256", "AES/GCM/NoPadding", "310000", "SPSSYNC2:", "sps-e2ee-sync-v2"]:
        assert m in se, f"Missing {m} in SyncE2EE.java"

    ma = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "MainActivity.java").read_text(encoding="utf-8")
    assert "isBankingUrl" in ma and "SyncE2EE.open" in ma



def test_v54_icons_static_and_vpn_crash_fixes():
    # 1. Exact static check from tests/icons.test.js lines 13-15
    js_check = r"""
const path = require('path'), fs = require('fs');
const root = process.cwd();
const files = ['chrome.html', 'panel.html', 'settings.html', 'newtab.html', 'print.html']
  .map(f => path.join(root, 'ui', f))
  .concat(fs.readdirSync(path.join(root, 'ui/assets'))
    .filter(f => f.endsWith('.js') && f !== 'icons.js')
    .map(f => path.join(root, 'ui/assets', f)));
for (const f of files) {
  const t = fs.readFileSync(f, 'utf8');
  if (/class=\?"ic ic-/.test(t)) throw new Error('legacy <i class="ic ic-*"> markup left in ' + path.basename(f));
  const ok = path.basename(f) === 'guard.js' || !/\.(png|gif|jpg)['")]/.test(t.replace(/logo[_0-9a-z]*\.png/g, '').replace(/\.download="[^"]*"/g, '')) || /favicon/.test(t);
  if (!ok) throw new Error('bitmap icon reference in ' + path.basename(f));
}
const css = fs.readFileSync(path.join(root, 'ui/assets/icons.css'), 'utf8');
if (/mask|url\(/.test(css)) throw new Error('icons.css must not use masks or bitmaps');
"""
    r = subprocess.run(["node", "-e", js_check], cwd=str(ROOT), capture_output=True, text=True)
    assert r.returncode == 0, f"icons.test.js static check failed: {r.stderr or r.stdout}"

    # 2. Crash-reload loop breaker in cpp/shell.h & cpp/shell_perf.cc
    sh = (ROOT / "cpp" / "shell.h").read_text(encoding="utf-8")
    assert "int crash_count = 0;" in sh and "long long last_crash_ms = 0;" in sh, "shell.h missing Tab crash_count tracking"

    sp = (ROOT / "cpp" / "shell_perf.cc").read_text(encoding="utf-8")
    for m in ["crash_count", "last_crash_ms", "Tab stopped responding", ">= 3", ">= 2"]:
        assert m in sp, f"shell_perf.cc missing crash-loop breaker token: {m}"

    # 3. VPN disconnect proxy ordering & non-blocking teardown in cpp/shell_settings.cc & cpp/shell_vpn.cc
    ss = (ROOT / "cpp" / "shell_settings.cc").read_text(encoding="utf-8")
    idx_sync = ss.find("VpnSync(false);")
    idx_pref = ss.find("ApplyPreferences();")
    idx_chg = ss.find("VpnSettingChanged(key);")
    assert 0 <= idx_sync < idx_pref < idx_chg, "shell_settings.cc must sync VPN off and ApplyPreferences() before VpnSettingChanged(key)"

    sv = (ROOT / "cpp" / "shell_vpn.cc").read_text(encoding="utf-8")
    assert "ping_pending_ = false; lag_strikes_ = 0;" in sv, "shell_vpn.cc must reset ping/lag state on VPN disconnect"
    assert "std::thread([] { VpnDisconnect(); }).detach()" in sv, "shell_vpn.cc must run VpnDisconnect off the UI thread"

    # 4. Rust VPN manager drops MutexGuard before t.stop()
    rm = (ROOT / "rust" / "sps_safety" / "src" / "vpn" / "manager.rs").read_text(encoding="utf-8")
    assert "fn teardown(&self, s: &mut State, keep_block: bool) -> Option<Tunnel>" in rm, "manager.rs teardown must return Option<Tunnel>"
    assert "if let Some(mut t) = old {" in rm and "t.stop();" in rm, "manager.rs must stop tunnel after dropping lock"



def test_v55_ext_popup_and_vertical_tabs():
    # 1. Extension popup: OverlayContextHandler + root-relative rewrite + CSP strip + localStorage polyfill + {} msg reply
    sc = (ROOT / "cpp" / "shell.cc").read_text(encoding="utf-8")
    for m in ["OverlayContextHandler", "allow_file_access_from_file_urls", "side_fly_view_", "ShowSideFlyout", "ResizeSideFlyout"]:
        assert m in sc, f"shell.cc missing {m}"

    se = (ROOT / "cpp" / "shell_ext.cc").read_text(encoding="utf-8")
    for m in ["memStore()", "getContexts", "content-security-policy", "<base href=", "root_base"]:
        assert m in se, f"shell_ext.cc missing {m}"

    ov = (ROOT / "ui" / "overlay.html").read_text(encoding="utf-8")
    assert 'else if(d.op==="msg"){rep({})}' in ov, "overlay.html must return {} for msg"

    # 2. Vertical tabs: 54px compact rail + hover flyout + pin toggle
    su = (ROOT / "cpp" / "shell_ui.cc").read_text(encoding="utf-8")
    for m in ["SideExpandedWidth()", "return 54;", "sideHover", "sidePin"]:
        assert m in su, f"shell_ui.cc missing {m}"

    sd = (ROOT / "ui" / "side.html").read_text(encoding="utf-8")
    for m in ["body.rail", "IS_FLY", "sideHover", "sidePin", "vertPinned"]:
        assert m in sd, f"side.html missing {m}"



def test_v57_chrome_bar_omni_and_llama():
    ch = (ROOT / "ui" / "chrome.html").read_text(encoding="utf-8")
    assert "Spaces:</span>" not in ch, "chrome.html must not render the extra top Spaces bar"
    assert 'dropKind!=="omni"&&!$("omni").classList.contains("editing")' in ch, "chrome.html must not re-select #url while typing in omnibox"

    la = (ROOT / "cpp" / "localai.cc").read_text(encoding="utf-8")
    assert r"tar\\.gz|zip" in la, "localai.cc must escape \\. in Linux regex"
    assert "curl.exe -fSL" in la, "localai.cc Windows installer should include curl.exe fallback"

    se = (ROOT / "cpp" / "shell_ext.cc").read_text(encoding="utf-8")
    assert "__sps_opt" in se and "getLastFocused" in se, "shell_ext.cc missing blank-popup fallback or getLastFocused"



def test_v58_fixes():
    # 1. Fire button actions wired in overlay.html + flame SVG in chrome.html
    ov = (ROOT / "ui" / "overlay.html").read_text(encoding="utf-8")
    for m in ['dropKind==="webpanel"', 'act==="wp-add"']:
        assert m in ov, f"overlay.html missing {m}"

    ch = (ROOT / "ui" / "chrome.html").read_text(encoding="utf-8")
    for m in ['data-i="flame"', 'data-i="webpanel"', 'openDrop("webpanel"', 'data-a="fire-tab"', 'data-a="fire-all"', 'data-a="fire-ephem"']:
        assert m in ch, f"chrome.html missing {m}"

    # 2. Icons & vertical tabs hover-intent + transition
    ip = (ROOT / "tools" / "icon_paths.json").read_text(encoding="utf-8")
    for m in ['"tabsh"', '"flame"', '"webpanel"']:
        assert m in ip, f"icon_paths.json missing {m}"

    sd = (ROOT / "ui" / "side.html").read_text(encoding="utf-8")
    for m in ["fillIcons", "fly-open", "sideFly", "180", "220"]:
        assert m in sd, f"side.html missing {m}"

    # 3. DevTools client_ non-null & DoClose guard
    sc = (ROOT / "cpp" / "shell.cc").read_text(encoding="utf-8")
    assert "ShowDevTools(wi, new DevToolsClient(this), CefBrowserSettings(), CefPoint())" in sc, "shell.cc ShowDevTools must use DevToolsClient and initialized CefWindowInfo"
    assert "if (shell_->IsDevToolsBrowser(b) || shell_->IsPopupWinBrowser(b)) return false; return !shell_->WindowCloseRequested();" in sc, "shell.cc DoClose must guard DevTools/popup browsers without closing main window on tab close"

    # 4. PiP & videoFullscreen with userGesture:true
    sp = (ROOT / "cpp" / "shell_perf.cc").read_text(encoding="utf-8")
    assert "videoFullscreen" in sp and 'SetBool("userGesture", true)' in sp, "shell_perf.cc missing videoFullscreen with userGesture"

    pf = (ROOT / "ui" / "assets" / "panel_features.js").read_text(encoding="utf-8")
    assert '"videoFullscreen"' in pf and '"js:pip"' not in pf, "panel_features.js must use native pip and videoFullscreen"

    # 5. Extension MV3/MV2 background runner & i18n placeholder localization
    se = (ROOT / "cpp" / "shell_ext.cc").read_text(encoding="utf-8")
    for m in ["__sps_bg.html", "__spsBgBus", "declarativeNetRequest", "ResolveMsg"]:
        assert m in se, f"shell_ext.cc missing {m}"

    # 6. Support Form URL & Android New Tab / Wallpapers / Legal
    sf = "https://docs.google.com/forms/d/e/1FAIpQLSdaE6lOwXHdDy3WJ5_ZjK0QdLt79omPyTG__wISWb9J9C8eeg/viewform?usp=header"
    assert sf in (ROOT / "support_form.txt").read_text(encoding="utf-8")
    # 7. Make Me Safe uses SPS Company (not "browser owner")
    for rel in ["extras/TERMS_AND_CONDITIONS.md", "extras/SPS_BROWSER_GUIDE.md", "ui/pages/sync.html", "ui/assets/legal_data.js", "android/app/src/main/java/com/spscompany/spsbrowser/MainActivity.java", "android/app/src/main/java/com/spscompany/spsbrowser/SyncE2EE.java"]:
        txt = (ROOT / rel).read_text(encoding="utf-8")
        assert "SPS Company" in txt, f"{rel} must reference SPS Company"
        assert "browser owner" not in txt.lower(), f"{rel} still contains 'browser owner'"
    for tool_k in ["js:wordcount", "js:links", "js:opendys", "js:muteall", "Anti-fingerprinting", "Reading & comfort"]:
        assert tool_k in pf, f"panel_features.js missing {tool_k}"
    assert sf in (ROOT / "cpp" / "shell_tools.cc").read_text(encoding="utf-8")

    ma = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "MainActivity.java").read_text(encoding="utf-8")
    for m in [sf, "NT_WALLPAPERS", "chooseWallpaper", "showSupport", "showLegalPage", "EXPERIMENTAL E2EE SYNC"]:
        assert m in ma, f"Android MainActivity.java missing {m}"

    assert (ROOT / "ui" / "assets" / "wallpapers" / "photos.js").exists(), "photos.js missing"
    # 8. Native Network-Layer Blocking & Deep C++/Rust/Android Fingerprint Defense
    rs = (ROOT / "rust" / "sps_safety" / "src" / "blocker.rs").read_text(encoding="utf-8")
    assert "is_cname_tracker_subdomain" in rs, "blocker.rs missing CNAME tracker subdomain blocking"

    pol = (ROOT / "cpp" / "shell_policy.cc").read_text(encoding="utf-8")
    for m in ["StripTrackingParams", "Sec-GPC", "X-Client-Data", "DropRespHeader", "Reporting-Endpoints", "Set-Cookie"]:
        assert m in pol, f"shell_policy.cc missing {m}"

    sh = (ROOT / "cpp" / "shell.cc").read_text(encoding="utf-8")
    assert "RT_PING" in sh and "RT_CSP_REPORT" in sh, "shell.cc missing RT_PING/RT_CSP_REPORT blocking"

    gd = (ROOT / "ui" / "assets" / "guard.js").read_text(encoding="utf-8")
    for m in ["farbleRect", "enumerateDevices", "globalPrivacyControl"]:
        assert m in gd, f"guard.js missing {m}"

    ash = (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "spscompany" / "spsbrowser" / "Shield.java").read_text(encoding="utf-8")
    assert "isTrackerSubdomain" in ash and "isTrackingBeaconUrl" in ash, "Android Shield.java missing CNAME/beacon blocking"

    assert "FP_DEFENSE_JS" in ma and "injectFingerprintDefense" in ma, "Android MainActivity.java missing deep fingerprint defense"




def test_downloads_history_print_fixes():
    dl_cc = (ROOT / "cpp" / "shell_downloads.cc").read_text(encoding="utf-8")
    assert "speedBps" in dl_cc and "etaSec" in dl_cc
    assert "GetCurrentSpeed()" in dl_cc

    ov = (ROOT / "ui" / "overlay.html").read_text(encoding="utf-8")
    assert "fmtDlBytes" in ov and "fmtDlEta" in ov and 'dropKind==="dl"' in ov

    ch = (ROOT / "ui" / "chrome.html").read_text(encoding="utf-8")
    assert "if(HAS_OVERLAY&&sig===dlDropSig)return;" in ch
    assert "dlStatusText" in ch

    pf = (ROOT / "ui" / "assets" / "panel_features.js").read_text(encoding="utf-8")
    assert 'SPSMulti.attach($("dll")' in pf
    assert 'SPSMulti.attach($("hl")' in pf
    assert "data-dlf=" in pf and "data-hf=" in pf

    pr = (ROOT / "ui" / "print.html").read_text(encoding="utf-8")
    assert 'id="printBtn"' in pr and 'id="go"' in pr
    assert 'sps.on("printArea"' in pr

    st = (ROOT / "cpp" / "shell_tools.cc").read_text(encoding="utf-8")
    assert 'active->internal == "print" && print_source_ > 0' in st
    ss = (ROOT / "cpp" / "shell_settings.cc").read_text(encoding="utf-8")
    assert 'EmitTo(pt->view, "printArea"' in ss and 'name == "areaCancel"' in ss



def test_all_ui_icons_exist():
    import json as _json, re as _re
    icons = set(_json.loads((ROOT / "tools" / "icon_paths.json").read_text(encoding="utf-8")).keys())
    for f in sorted(list((ROOT / "ui").glob("*.html")) + list((ROOT / "ui" / "assets").glob("*.js"))):
        if f.name == "icons.js":
            continue
        t = f.read_text(encoding="utf-8")
        for m in _re.finditer(r'\bicon\(\s*["\']([a-zA-Z0-9_-]+)["\']', t):
            assert m.group(1) in icons or m.group(1) == "does-not-exist", f"Unknown icon {m.group(1)} in {f}"
        for m in _re.finditer(r'data-i=["\']([a-zA-Z0-9_-]+)["\']', t):
            assert m.group(1) in icons, f"Unknown data-i icon {m.group(1)} in {f}"
        for m in _re.finditer(r'\bpa\(\s*["\'][^"\']+["\']\s*,\s*["\']([a-zA-Z0-9_-]+)["\']', t):
            assert m.group(1) in icons, f"Unknown pa() icon {m.group(1)} in {f}"

if __name__ == "__main__":
    test_settings_generated()
    test_guard_shims()
    test_lab_tools_exported()
    test_ui_modules()
    test_js_syntax()
    test_android_power_suite()
    test_v51_e2ee_and_banking()
    test_v54_icons_static_and_vpn_crash_fixes()
    test_v55_ext_popup_and_vertical_tabs()
    test_v57_chrome_bar_omni_and_llama()
    test_v58_fixes()
    test_downloads_history_print_fixes()
    test_all_ui_icons_exist()
    print("OK all v50 free feature parity tests passed")
