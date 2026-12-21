#!/usr/bin/env python3
"""Verification tests for the 8 browser fixes and full-window HTML overlay architecture."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")

def test_overlay_architecture():
    shell_h = read("cpp/shell.h")
    shell_cc = read("cpp/shell.cc")
    chrome = read("ui/chrome.html")
    overlay = read("ui/overlay.html")

    assert "cef_overlay_controller.h" in shell_h
    assert "overlay_view_" in shell_h and "overlay_ctrl_" in shell_h
    assert "AddOverlayView(ov, CEF_DOCKING_MODE_CUSTOM, false)" in shell_cc
    assert 'cmd == "openOverlay"' in shell_cc
    assert 'cmd == "resizeOverlay"' in shell_cc
    assert 'cmd == "closeOverlay"' in shell_cc
    assert 'cmd == "patchOverlay"' in shell_cc
    assert 'cmd == "overlayAction"' in shell_cc
    assert "OnGotFocus" in shell_cc and "HideOverlay(true)" in shell_cc

    # chrome.html reportHeight must NOT include #drop so tab viewport never resets
    rh_line = [l for l in chrome.splitlines() if "function reportHeight()" in l][0]
    assert "!HAS_OVERLAY&&$(\"drop\")" in rh_line
    assert 'ok("{\\"overlay\\":true}")' in shell_cc
    assert 'if(r&&r.overlay)HAS_OVERLAY=true' in chrome
    assert 'send("openOverlay"' in chrome
    assert 'send("closeOverlay")' in chrome
    assert 'sps.on("overlayAction"' in chrome

    # overlay.html must have flex column + min-height:0 scrolling
    assert "min-height:0;overflow-y:auto" in overlay
    assert 'sps.on("overlayOpen"' in overlay
    assert 'sps.on("overlayPatch"' in overlay

def test_scrollable_panels():
    panel = read("ui/panel.html")
    side = read("ui/side.html")
    assert "html,body{height:100%;overflow:hidden" in panel
    assert "main{flex:1 1 auto;min-height:0;overflow-y:auto" in panel
    assert "min-height:0;overflow-y:auto" in side

def test_downloads_fixes():
    dl = read("cpp/shell_downloads.cc")
    feat = read("cpp/shell_features.cc")
    pf = read("ui/assets/panel_features.js")

    # Native Windows path separator in DownloadBegin
    assert "make_preferred().string()" in dl
    assert "drop_retry_id" in dl
    assert "state_changed" in dl
    assert 'EmitTo(overlay_view_, "downloads"' in dl
    # Immediate state update on pause/resume
    assert 'it->state = "paused";' in feat and 'it->cb->Pause();' in feat
    assert 'it->state = "progress";' in feat and 'it->cb->Resume();' in feat
    assert 'a==="dlPause"||a==="dlResume"||a==="dlCancel"' in pf

def test_extension_popup_fixes():
    overlay = read("ui/overlay.html")
    ext = read("cpp/shell_ext.cc")
    assert 'd.op==="msg"' in overlay
    assert "browserAction:" in ext
    assert "pageAction:" in ext

def test_profile_picker_and_multi_launch():
    shell_cc = read("cpp/shell.cc")
    app_cc = read("cpp/app.cc")
    chrome = read("ui/chrome.html")
    profiles = read("ui/pages/profiles.html")

    assert "if (app_mode_ || picker_) {\n    chrome_view_->SetVisible(false);\n    status_view_->SetVisible(false);\n  }" in shell_cc
    assert "ApplyLayout();\n    return;" in shell_cc
    assert 'OpenTab("sps://profiles", false, false)' not in shell_cc
    assert "HasMultipleProfiles()" in app_cc and "HasMultipleProfiles()" in shell_cc
    assert 'send("openProfilePicker")' in chrome
    assert "cursor:not-allowed" in profiles or "busy" not in profiles.split("function draw")[1]
    assert 'data-nw="' in profiles

def test_vertical_horizontal_tabs_toggle():
    settings_cc = read("cpp/shell_settings.cc")
    feat = read("cpp/shell_features.cc")
    assert 'key == "vertical_tabs"' in settings_cc and "ApplyLayout();" in settings_cc
    assert "std::max(44, std::min(220, h))" in feat


def test_round2_fixes():
    shell_cc = read("cpp/shell.cc")
    shell_ui = read("cpp/shell_ui.cc")
    shell_more = read("cpp/shell_more.cc")
    app_cc = read("cpp/app.cc")
    shell_ext = read("cpp/shell_ext.cc")
    side = read("ui/side.html")
    chrome = read("ui/chrome.html")
    overlay = read("ui/overlay.html")
    cat = read("ui/assets/wallpapers/catalog.js")

    # 1. Vertical tabs + New tab button + startup visibility
    assert 'id="vadd"' in side and 'sps.send("newTab")' in side
    assert 'SettingBool("vertical_tabs")' in shell_cc and "side_view_->InvalidateLayout()" in shell_ui

    # 2. Omnibox invisible text & lag fix
    assert "not(.editing) #url{color:transparent}" in chrome
    assert 'if(HAS_OVERLAY&&dropKind==="omni"){patchDrop("#dc",html);' in chrome and 'resizeOverlay' in chrome
    assert "const bool same_omni" in shell_cc
    assert 'dropKind!=="omni"' in overlay

    # 3. Profile picker delete confirm() native dialog fallback
    assert "if (picker_ || app_mode_ || !chrome_view_ || !chrome_view_->IsVisible()) return false;" in shell_more

    # 4. Chrome Web Store Add to Chrome + direct .crx download fallback
    assert "aria-label" in app_cc and "fireStore" in app_cc
    assert "StoreDownloadUrl(id)" in shell_ext and "Starting direct .crx download instead." in shell_ext

    # 5. New Tab wallpapers expanded
    for cid in ("landscapes", "minimal", "seascapes", "art"):
        assert f'"{cid}"' in cat

if __name__ == "__main__":
    test_overlay_architecture()
    test_scrollable_panels()
    test_downloads_fixes()
    test_extension_popup_fixes()
    test_profile_picker_and_multi_launch()
    test_vertical_horizontal_tabs_toggle()
    test_round2_fixes()
    
# Round 3 fixes:
# 1. Chrome-style downloads toolbar dropdown
chrome = Path("ui/chrome.html").read_text()
assert 'showDownloadsDrop' in chrome and 'downloadStarted' in chrome and 'openDownloadsDrop' in chrome
assert 'dl:{align:"right"' in chrome
dl_cc = Path("cpp/shell_downloads.cc").read_text()
assert 'EmitTo(chrome_view_, "downloadStarted"' in dl_cc
feat_cc = Path("cpp/shell_features.cc").read_text()
assert 'dlRetry' in feat_cc and 'dlOpenFolder' in feat_cc

# 2. Local AI llama.cpp installer, streaming, 3-dot dancing animation, and smarter UI
localai = Path("cpp/localai.cc").read_text()
assert 'struct InstallProc' in localai and 'expanded_assets' in localai and 'install_engine.log' in localai
ai_js = Path("ui/assets/ai.js").read_text()
assert 'reasoning_content' in ai_js and 'feedLine' in ai_js
ai_panel = Path("ui/assets/ai_panel.js").read_text()
assert 'aidots' in ai_panel and ('aidance' in ai_panel or 'spsSpin' in ai_panel) and 'startEngineInstall' in ai_panel and 'aiqchips' in ai_panel

# 3 & 4. DevTools sidebar docking, Inspect fix, and Menu DevTools button
shell_h = Path("cpp/shell.h").read_text()
assert 'devtools_panel_' in shell_h and 'AttachDevToolsView' in shell_h and 'IsDevToolsBrowser' in shell_h
shell_cc = Path("cpp/shell.cc").read_text()
assert 'if (is_devtools) { shell_->AttachDevToolsView(opener, popup); return true; }' in shell_cc
assert 'IsDevToolsBrowser(b)' in shell_cc
assert 'else if (cmd == "devtools") { HideOverlay(true); CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<Shell> s) { if (s && !s->gone_) s->Command(kDevTools); }, CefRefPtr<Shell>(this))); ok(); }' in shell_cc
panel_html = Path("ui/panel.html").read_text()
assert 'spsmenu:"close"' in panel_html and 'send("devtools")' in panel_html

print("OK all v49 fix verifications passed")
