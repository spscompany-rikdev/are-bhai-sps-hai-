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
    assert "AddOverlayView(ov, CEF_DOCKING_MODE_CUSTOM, true)" in shell_cc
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
    assert 'it->state = "paused"; it->cb->Pause();' in feat
    assert 'it->state = "progress"; it->cb->Resume();' in feat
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

if __name__ == "__main__":
    test_overlay_architecture()
    test_scrollable_panels()
    test_downloads_fixes()
    test_extension_popup_fixes()
    test_profile_picker_and_multi_launch()
    test_vertical_horizontal_tabs_toggle()
    print("OK all v49 fix verifications passed")
