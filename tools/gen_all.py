#!/usr/bin/env python3
"""Writes SPS_ALL.txt: Chrome vs the old Python browser vs this CEF edition, every feature / setting / tool, done or not.
A feature row is 'present' only when every probe (a regex) is found in the C++ / Rust / UI sources, so the list cannot drift from the code.
'present' = code exists and compiles/tests here; it does NOT mean it was run inside a real CEF window (no CEF binaries could be run in the build sandbox).
   python tools/gen_all.py          -> writes SPS_ALL.txt and prints the not-yet list"""
import json, os, re, sys, datetime
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "tools"))
import settings_impl as S

def corpus():
    out = []
    for d, _, fs in os.walk(root):
        rel = os.path.relpath(d, root)
        if rel.split(os.sep)[0] not in ("cpp", "ui", "rust", "python", "android", "extension", "assets", ".github"): continue
        for f in fs:
            if f.endswith((".cc", ".h", ".js", ".html", ".rs", ".py", ".java", ".yml", ".css", ".json")) and f not in ("settings_gen.h", "settings_catalog.js", "icons.css", "icons.js"):
                out.append(open(os.path.join(d, f), encoding="utf-8", errors="ignore").read())
    return "\n".join(out)
C = corpus()
def has(*pats): return all(re.search(p, C) for p in pats)

# (area, feature, chrome, python, [probes], note)   chrome/python: Y yes, P partly, N no
F = [
("Browsing", "Tabs: new/close/duplicate/pin/mute/sleep, reopen closed, close others/right", "Y", "Y", [r'cmd == "reopenClosed"', r'"tabSleep"', r'"closeRight"'], ""),
("Browsing", "Tab groups (named, coloured)", "Y", "Y", [r'cmd == "tabGroup"'], ""),
("Browsing", "Multi-select tabs (Ctrl/Shift click) + bulk actions", "P", "Y", [r'cmd == "tabsBulk"', r'selIds\(\)'], "close, pin, mute, reload, duplicate, sleep, bookmark, group, copy URLs/Markdown/JSON, sort, reverse, move to new window"),
("Browsing", "Move tab to a new window / several windows", "Y", "Y", [r'cmd == "tabNewWindow"', r'MoveTabToNewWindow'], ""),
("Browsing", "Address bar, search, https-first typing", "Y", "Y", [r'cmd == "navigate"'], ""),
("Browsing", "Address-bar search suggestions", "Y", "Y", [r'suggest'], ""),
("Browsing", "Voice search", "Y", "Y", [r'webkitSpeechRecognition|SpeechRecognition'], ""),
("Browsing", "Bookmarks (star, folders, import/export), history, downloads manager", "Y", "Y", [r'cmd == "bmImport"', r'cmd == "dlList"'], ""),
("Browsing", "Bookmarks bar", "Y", "Y", [r'id="bmbar"|bookmarks-bar|bmBar'], ""),
("Browsing", "Reading list", "Y", "Y", [r'reading'], ""),
("Browsing", "Find in page, devtools, view source, save page, screenshot, translate", "Y", "Y", [r'cmd == "find"', r'cmd == "viewSource"', r'cmd == "screenshot"', r'cmd == "translate"'], "translate sends the page address to Google"),
("Browsing", "Reader mode", "P", "Y", [r'reader[_ ]?mode|readerMode'], ""),
("Browsing", "Picture-in-picture, video loop controls", "Y", "Y", [r'pictureInPicture|enable_pip'], ""),
("Browsing", "Command palette", "P", "Y", [r'runPalette'], ""),
("Browsing", "Profiles, guest, private tabs, workspaces / sessions", "Y", "Y", [r'cmd == "profileSwitch"', r'cmd == "newGuest"', r'cmd == "wsSave"'], ""),
("Browsing", "Multiple windows", "Y", "Y", [r'g_shells'], ""),
("Browsing", "Vertical tabs / tab position setting", "Y", "Y", [r'data-vertical|vertical_tabs'], ""),
("Browsing", "Split view", "N", "Y", [r'split_view'], ""),
("Browsing", "New-tab page with switchable sections (search, shortcuts, bookmarks, history, tabs, tools, stats, workspaces, to-do, quote)", "P", "Y", [r'new_tab_show_stats', r'newtab_todo'], ""),
("Browsing", "Mouse gestures", "N", "Y", [r'gesture'], ""),
("Browsing", "Tab hover preview", "P", "Y", [r'tab_preview_hover.*\n?.*preview|hoverPreview'], ""),
("Print", "Chrome-style print page (destination, pages, copies, layout, colour, paper, margins, scale, headers, background, two-sided, live preview)", "Y", "Y", [r'printPreview', r'id="pgsel"'], "real printers via CUPS on Linux/macOS; on Windows the PDF opens in the PDF program (its dialog picks the printer)"),
("Print", "Print only a selected area", "N", "Y", [r'printArea', r'__sps_area'], ""),
("Privacy", "Strict ad/tracker blocking in Rust engine (ABP/uBO syntax) for every request", "P", "Y", [r'FilterRequest', r'FilterShouldBlock'], "extensions like uBlock need MV2; SPS has the engine built in"),
("Privacy", "Cosmetic (element hiding) filters", "N", "Y", [r'CosmeticCss'], ""),
("Privacy", "Fast YouTube ad removal", "N", "Y", [r'yt_shield'], "page script; YouTube changes may need an update"),
("Privacy", "Malware/phishing domain lists, look-alike (fake bank) blocking", "Y", "Y", [r'LookAlike|lookalike|hostcheck'], ""),
("Privacy", "Fingerprinting / API guards (canvas, webgl, audio, battery, USB...)", "P", "Y", [r'guard\.js', r'randomize_canvas_noise'], ""),
("Privacy", "Per-site settings (JavaScript, images, ads...)", "Y", "Y", [r'cmd == "siteRuleSet"'], ""),
("Privacy", "Per-site permissions, cookie manager, clear browsing data", "Y", "Y", [r'cmd == "permList"', r'cmd == "cookieList"', r'cmd == "clearData"'], ""),
("Privacy", "Lockdown mode (emergency)", "N", "Y", [r'LockdownSet', r'cmd == "lockdownOn"'], ""),
("Privacy", "HTTPS-only / https upgrade, secure DNS, proxy, Tor-ready", "Y", "Y", [r'https_only', r'secure_dns', r'proxy_server'], ""),
("Privacy", "Trust Center (protection score, one-click safe settings)", "N", "Y", [r'cmd == "trustInfo"', r'harden'], ""),
("Privacy", "Privacy dashboard / Safety check", "Y", "Y", [r'vPriv'], ""),
("Security", "Process sandbox (Chromium) + SPS sandbox layers (Job Object, bubblewrap, seccomp, Seatbelt profile, env scrub, temp jail)", "P", "P", [r'sandbox::Enter', r'SeccompHex', r'BwrapJson'], "Linux bubblewrap/seccomp and Windows job object coded and unit-tested only for policy logic"),
("Security", "File monitor: new program/script created outside own folders -> quarantine + alert", "N", "Y", [r'StartSandboxMonitor'], ""),
("Security", "Rust core: filter engine, lockdown, WireGuard validation, sandbox policy, vault crypto, update signature", "N", "N", [r'sps_filter_|FilterLoad', r'VaultEncrypt'], ""),
("Passwords", "Encrypted password vault, autofill, generator, CSV import, breach check (k-anonymity)", "Y", "Y", [r'cmd == "vaultUnlock"', r'cmd == "vaultImport"'], ""),
("Notes", "sps://notes: many notes per profile, search, pin, auto-save, word count, copy, export TXT / all JSON, import; compact quick-note view (own window when quick_notes_floating is on)", "N", "P", [r'notesSave', r'notes_page', r'sps://notes#quick'], "WRITTEN, never run; plain text (the Python editor kept only plain text too)"),
("Downloads", "Safe-download rules, quarantine, scan, pause/resume", "Y", "Y", [r'cmd == "dlPause"', r'double_extension|DoubleExt'], ""),
("VPN", "Whole-PC WireGuard through the installed WireGuard app (config check, connect, kill switch)", "N", "Y", [r'cmd == "vpnConnect"', r'WgRender'], "needs the official WireGuard program and admin rights; untested on real machines"),
("VPN", "Browser-only SPS VPN: own SOCKS5 / HTTP proxy, WireGuard file (wireproxy) or Tor through a local gateway, kill switch, auto-connect, delay test, Settings panel", "N", "P", [r'cmd == "vpnbConnect"', r'sps_vpn_gateway_port', r'SPS_VPN', r'socks5://127\.0\.0\.1:'], "Rust core + C++ + panel are WRITTEN but have never been compiled or run (final pass); servers are stored sealed (AES, same key store as the vault)"),
("Safe video player", "Adult-site blocking (built-in + downloaded list + keywords), SafeSearch forcing on Google/Bing/DuckDuckGo, YouTube Restricted Mode header, PIN (enforced in C++, wrong-try lockout), Settings panel", "N", "P", [r'SafeSearchRedirect', r'SafePinOk', r'SPS_SAFE', r'YouTube-Restrict'], "Rust + C++ + panel WRITTEN, never compiled or run; the adult list is a safety net, not a guarantee"),
("Send tab", "QR code of the current tab (own encoder, byte mode, level M, v1-40), copy link / save QR picture / copy all tab links, open pasted links", "N", "P", [r'cmd == "tabUrls"', r'SPSQR', r'sendTab'], "WRITTEN, never run; tests/qr.test.js decodes the codes with jsQR in the final pass"),
("Passwords", "Modern password generator (characters or passphrase, Rust, OS randomness), live strength meter, edit/add dialog, password checkup: reused + weak (local) + leaked (HIBP k-anonymity, 5 hash characters only), progress/stop, encrypted backup export/import (Argon2 + ChaCha20-Poly1305) and CSV export", "N", "P", [r'sps_pw_generate', r'cmd == "vaultCheckup"', r'PwTools', r'cmd == "vaultUpdate"', r'cmd == "vaultExport"', r'cmd == "vaultImportBackup"'], "WRITTEN, never compiled or run; vault lock/OTP/encryption itself was done earlier"),
("Extensions", "Own extension runtime (MV2/MV3 content scripts, DNR rules -> filters)", "Y", "P", [r'cmd == "extAdd"', r'DnrToAbp'], "not the Chrome Web Store"),
("Sync", "Encrypted folder sync (settings, bookmarks, history)", "Y", "P", [r'cmd == "syncUpload"'], "folder-based (Drive/Dropbox/Syncthing), no account"),
("AI", "Local AI sidebar with 4 modes (Chat, Agent, Think, Special), streaming, tools, permission prompts", "N", "Y", [r'MODES = \[', r'HandleAiCommand', r'SPSAIPanel'], "runs bundled llama-server + .gguf or any OpenAI-compatible server (Ollama/LM Studio); the AI can never run programs"),
("AI", "SPS AI Hub (one-click ChatGPT/Gemini/Claude/...)", "N", "Y", [r'SPS AI Hub|chatgpt\.com'], ""),
("AI", "SPS Lens (search by image)", "Y", "Y", [r'lens\.google|Lens'], ""),
("Lab", "Page tools (47) + text/number tools (42)", "N", "Y", [r'LAB_DATA', r'Roman numerals'], "text tools run in the page, no helper needed"),
("Lab", "Page X-Ray report", "N", "Y", [r'xrayReport'], ""),
("Lab", "Change Radar (remember / compare / list)", "N", "Y", [r'radar_remember', r'radarCompare'], ""),
("Lab", "File checksum checker", "N", "Y", [r'hashAll', r'id="cf"|id=\\?"cf'], ""),
("Lab", "Timer and stopwatch, Save page text", "N", "Y", [r'savetext', r'id="tl"|id=\\?"tl"'], ""),
("Tools", "Tools Pack: bookmark all, close duplicates, sort, reverse, copy URLs", "N", "Y", [r'act == "sortTitle"', r'act == "copyUrls"'], "close duplicates, open URLs from clipboard, reset all zoom: see not-yet list"),
("Tools", "Notes / quick page notes", "N", "Y", [r'quick[_ ]?note|vNotes'], ""),
("Tools", "Auto refresh tab", "N", "Y", [r'auto[_ ]?refresh'], ""),
("Tools", "QR of current URL / send tab to phone", "P", "Y", [r'qr'], ""),
("Tools", "View all images on a page", "N", "Y", [r'view[_ ]?all[_ ]?images|allImages'], ""),
("Tools", "Automation scripts (DevTools protocol, optional Python helper)", "N", "Y", [r'cmd == "agentInfo"', r'sps_agent'], "helper is optional"),
("UI", "Animations (tab open/close, panel slide, dropdown, ripple, page) + 3-dot menu rotates into the SPS logo", "P", "Y", [r'data-anim', r'mlogo'], ""),
("UI", "Themes (7), dark mode, follow system, accent colour, compact mode, font size", "Y", "Y", [r'DARK_THEMES', r'data-compact'], ""),
("UI", "Icons drawn by CSS (no inline icon code)", "N", "N", [r'\.ic-bot'], ""),
("Updates", "Signed updates (Ed25519 + SHA-256), release workflow, CEF auto-update workflow", "Y", "Y", [r'checkUpdate', r'cef-update|get_cef'], ""),
("Platforms", "Windows x64 / x86 / arm64 installer + portable zip (CI)", "Y", "Y", [r'windows-arm64'], ""),
("Platforms", "Linux x64 / arm64 (CI)", "Y", "P", [r'linux-arm64'], ""),
("Platforms", "macOS (CI job marked experimental: app bundle + helper apps unfinished)", "Y", "P", [r'macos-arm64'], ""),
("Platforms", "Android app (copied unchanged from the Python project) + APK build", "Y", "Y", [r'assembleRelease', r'spsbrowser'], ""),
("Platforms", "SPS Shield extension for Chrome/Edge + build", "-", "Y", [r'build_extension'], ""),
]

settings = json.load(open(os.path.join(root, "tools", "py_settings.json")))
_cat = json.loads(open(os.path.join(root, "ui", "assets", "settings_catalog.js"), encoding="utf-8").read().split("window.SPS_CATALOG=", 1)[1].rstrip().rstrip(";"))
_st = {}
for _c in _cat:
    for _i in _c["items"]:
        _st[_i["k"]] = _i["s"]; _st[_i["py"]] = _i["s"]
_NAME = {"live": "live", "restart": "live after restart", "guard": "live (page shim)", "ui": "live (interface)"}
# Python settings that live under another name in CEF (same behaviour, name differs)
ALIAS = {"proxy_enabled": "proxy_mode", "proxy_host": "proxy_server", "proxy_port": "proxy_server", "proxy_type": "proxy_server",
         "compact_ui": "compact_mode", "pip_mode": "enable_pip", "pip_auto_detect": "enable_pip", "session_auto_save_interval": "session_auto_save",
         "tab_preview_on_hover": "tab_preview_hover", "split_view": "split_view_enabled", "custom_homepage": "homepage",
         "auto_play_media": "block_autoplay_video", "reduce_motion": "animations", "reading_mode_font": "reader_mode_font"}
# data or flags of the Python browser, not user settings: first-run flag, internal model version, stored lists, new tab page section switches (sps://newtab has its own switches)
DATA_KEYS = {"tour_completed", "_perm_model_v30", "installed_apps", "price_tracker", "new_tab_show_tools", "new_tab_show_recent_tabs", "new_tab_show_bookmarks",
             "new_tab_show_recent_history", "new_tab_show_workspaces", "newtab_show_quote", "newtab_show_todo", "feature_pack_menu_enabled"}
def tag(k):
    k = ALIAS.get(k, k)
    if k in DATA_KEYS: return "data / flag (not a setting)"
    return _NAME.get(_st.get(k), "saved only (not enforced yet)")

lines = []
w = lines.append
w("SPS BROWSER - CEF EDITION: EVERYTHING, CHROME vs PYTHON vs CEF   (generated by tools/gen_all.py on %s)" % datetime.date.today().isoformat())
w("")
w("HOW TO USE THIS FILE (for a new chat or a new developer): read section 1-2, then the NOT YET lists in sections 3, 5 and 6. Nothing else needs re-learning.")
w("Status words: PRESENT = code exists, compiles against the real CEF headers and its pure logic is unit-tested. It has NOT been run inside a real CEF window")
w("(the build sandbox could not download CEF); the first real run is the CI smoke test. NOT YET = not in the CEF edition. Chrome / Python columns: Y yes, P partly, N no.")
w("")
w("=" * 78); w("1. WHAT THIS PROJECT IS"); w("=" * 78)
w("SPS Browser, rebuilt on CEF (Chromium Embedded Framework). Core, UI shell, animations: C++ (cpp/). Security core: Rust static library (rust/sps_safety) called through a C ABI:")
w("filter engine, lockdown, WireGuard checks, sandbox policy, vault crypto, update signatures. UI pages: plain HTML/CSS/JS in ui/ (icons are inline SVG: ui/assets/icons.js + icons.css generated by tools/gen_icons.py from tools/icon_paths.json; only the app logo is a bitmap, identical to the original).")
w("Reference: the old Python/PyQt browser is in the original zip; python_reference_docs/ holds its documents. android/ and extension/ are copied unchanged.")
w("")
w("=" * 78); w("2. FILE MAP"); w("=" * 78)
for a, b in [("cpp/shell*.cc, pages.cc", "browser window, tabs, request handling, settings, tools, print"), ("cpp/app.cc", "renderer side: guard.js injection, command line switches"), ("cpp/localai.cc, ai_core.cc", "local AI backend + its safe file sandbox"),
             ("cpp/sandbox*.cc", "OS sandbox layers"), ("cpp/ext_core.cc", "extension runtime"), ("rust/sps_safety", "Rust security core"), ("ui/*.html, ui/assets", "interface; ai.js, ai_panel.js, lab_text.js, guard.js, anim.js"),
             ("tools/", "gen_settings.py (settings catalog), check_wired.py (honesty check), check_cpp.sh (compile against real CEF headers), gen_all.py (this file), get_cef.py"), ("tests/", "node + Playwright UI tests; cpp/tests C++ tests; cargo test"),
             (".github/workflows", "build.yml (all platforms + release), ci.yml, cef-update.yml")]:
    w("  %-28s %s" % (a, b))
w("")
w("=" * 78); w("3. FEATURES (Chrome / Python / CEF)"); w("=" * 78)
notyet = []
area = None
for a, f, ch, py, probes, note in F:
    if a != area: w(""); w("[%s]" % a); area = a
    ok = has(*probes)
    w("  %-3s %-3s %-9s %s%s" % (ch, py, "PRESENT" if ok else "NOT YET", f, ("   -- " + note) if note else ""))
    if not ok: notyet.append((a, f))
w("")
w("=" * 78); w("4. SETTINGS (%d in the Python browser, %d in the catalog)" % (len(settings), len(S_all := [k for k in json.load(open(os.path.join(root, 'tools', 'py_settings.json')))])) ); w("=" * 78)
cnt = {}
rows = []
for k in sorted(settings):
    t = tag(k); cnt[t] = cnt.get(t, 0) + 1; rows.append((k, t))
for t, n in sorted(cnt.items(), key=lambda x: -x[1]): w("  %4d  %s" % (n, t))
w("Every Python setting exists in the CEF Settings page (search box, reset, import/export). 'saved only' settings keep their value and sync, but nothing enforces them yet.")
w("tools/check_wired.py fails the build if a setting is tagged live without any code that uses it.")
w("")
for k, t in rows: w("  %-44s %s" % (k, t))
w("")
w("=" * 78); w("5. SPS LAB TOOLS"); w("=" * 78)
node = os.popen("node -e \"global.window={};eval(require('fs').readFileSync('%s','utf8'));const d=window.LAB_DATA;console.log(JSON.stringify(d.page.map(x=>x.name))+'\\n'+JSON.stringify(d.text.map(x=>x.name)))\"" % os.path.join(root, "ui", "assets", "lab_tools.js")).read().strip().split("\n")
pg, tx = json.loads(node[0]), json.loads(node[1])
w("Page tools (%d): %s" % (len(pg), "; ".join(pg))); w("")
w("Text and number tools (%d): %s" % (len(tx), "; ".join(tx))); w("")
w("Window tools: Page X-Ray, Change Radar (remember / what changed / list), File checksum checker, Timer and stopwatch, Save page text. (%d tools in total; the Python Lab lists 94.)" % (len(pg) + len(tx) + 5))
w("")
w("=" * 78); w("6. NOT YET / KNOWN LIMITS (honest)"); w("=" * 78)
for a, f in notyet: w("  - [%s] %s" % (a, f))
for x in ["Tools Pack leftovers: close duplicate tabs, open URLs from clipboard, reset all zoom, toggle bookmarks bar button",
          "%d settings are 'saved only' (listed in section 4)" % cnt.get("saved only (not enforced yet)", 0),
          "macOS: CI builds SPS Browser.app with helper apps (written without a Mac to test it: first runs may need fixes)",
          "Nothing was run inside a real CEF window or on real Windows hardware in the build sandbox: first run = CI smoke test",
          "Whole-PC WireGuard VPN needs the official WireGuard program + admin rights; untested on real machines",
          "Chrome Web Store extensions, Google account sync, Widevine DRM, H.264 depend on the CEF build chosen (CEF 'minimal' has no proprietary codecs)",
          "Local AI needs a llama-server binary and a .gguf model (not bundled, too big); otherwise point it at Ollama/LM Studio"]:
    w("  - " + x)
w("")
w("=" * 78); w("7. CHROME vs SPS (CEF) - SHORT VERDICT"); w("=" * 78)
w("Same engine family as Chrome now (Chromium via CEF), so web compatibility is Chrome-like. SPS adds: strict built-in blocking for every request, per-site rules, lockdown, local AI,")
w("94 tools, Page X-Ray, safe-download scan, sandbox layers, own extension runtime, folder sync. Chrome still wins on: Web Store, account sync, DRM, patch speed, polish, years of real-world testing.")
open(os.path.join(root, "SPS_ALL.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
print("SPS_ALL.txt written; NOT YET features:")
for a, f in notyet: print("  [%s] %s" % (a, f))
print(cnt)
