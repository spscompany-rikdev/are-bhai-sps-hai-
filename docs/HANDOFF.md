## STATE AT THE END OF THE GAP-CLOSING ROUND (latest, read this first)

## LATEST: WINDOWS BUILD FIXES (from the first real Windows run)
- Fixed: tests used POSIX-only `unistd.h` / `setenv`; Rust on Windows needs `synchronization.lib` (WaitOnAddress, WakeByAddress*); a shadowed variable `pass` (C4456) in shell_tools.cc.
- CEF compiles with /W4 /WX; our own code now only warns (`/WX` removed for our targets, `/utf-8` added). Real errors still stop the build.
- The platform layer (registry, shortcuts, COM, Defender) is in `sps_core`, so unit tests link `shell32 ole32 uuid user32 advapi32 crypt32`.
- `tools/check_cpp_win.sh` (also a CI step and part of the meta job) now cross-compiles the unit tests and the core too.
- Not checkable here: the real MSVC compiler and the macOS compiler. If Windows fails again, send the first 30 lines that contain "error" from the Build step.

## LATEST: CI FIX + RELEASE PIPELINE (all checked the way CI does)
- CI link error fixed: `notify.cc` (core library) needs `platform::RunProcess`; the platform layer is now part of `sps_core` (CMake), not only of the app. `ctest` 7/7 pass locally with the same cmake/ninja commands as ci.yml.
- Unit test for page routes now accepts aliases (several names, one page file) but requires identical bridge lists per page. Route `emergency` stays the old settings section; the controls page is `sps://controls#emergency`.
- Workflows: gate job (a tag already holding a release is not built twice), all `tests/*.test.js` run in the meta job, Windows cross-compile in CI and in meta, macOS Intel runner is now `macos-15-intel` (`macos-13` is retired), update address and platform id are baked in by CMake from the repository name, one signed notice per platform (`SPS_UPDATE_<platform>.txt`), manifest made after the VPN helpers, version and CEF pin written back after an automatic release (it was never written before), next automatic version = newest of VERSION and the newest tag.
- Linux/macOS update and repair: package downloaded, size + SHA-256 + own file list checked, only missing or different files written (Rust `sps_apply_update`), stale files removed, restart offered.
- docs/RELEASE_PROCESS.md explains the whole pipeline. `python_reference/` is not needed by the build or CI.

## LATEST: BANKING SHIELD, THREAT WATCH, AUTO-UPDATE, REPAIR
- `docs/BANKING_SAFETY.md`: what protects a bank session and what no browser can. `sps://controls#bank` for the switches.
- `sps://threat-watch`: daily read of the Chrome release notes; protective switches while an attack is active, restored after the update.
- Updater (Windows): signed notice -> `curl.exe` download -> size + SHA-256 check (Rust) -> silent install when the last window closes, or "Restart and update". Repair: `sps://about` > Check files compares every file with `files.manifest` (made by `tools/make_manifest.py` in CI) and Repair runs the newest signed installer silently.
- Inno: closes the running browser itself (Restart Manager), removes old `ui`, `locales`, `assets` before copying, replaces locked files at restart.
- Not run for real: everything above (needs your Windows test of a real update from one release to the next).

## GITHUB-ONLY WORKFLOW (the owner builds and tests only through GitHub Actions + a Windows PC)
- Every executable comes from `.github/workflows/build.yml` (Windows installer/zip, Linux, macOS, Android APK). The owner tests the Windows build and reports.
- Added in the last round: Widevine auto-detect from installed Chrome/Edge/Brave, PDF ink flag, manual "Scan a file" (`sps://scan-file`), better antivirus lookup (Defender ProgramData path, ClamAV), palette entries "Hide or show the AI button" and "Refresh toolbar buttons", Windows DPI manifest (fixes a Windows compile error), `tools/check_cpp_win.sh` + CI step.
- Unproven: everything inside a real CEF window; macOS-only code never compiled; Widevine and PDF drawing depend on the CEF version.

## PARITY RUN (side-by-side check): see docs/PARITY_REPORT.md and tools/parity/
- Real Python browser started offscreen and inventoried (194 menu entries, 57 dialogs). CEF window could not be started here (engine download blocked): its UI pages were run in headless Chromium with a mock bridge.
- Gaps found and closed this round: `sps://controls` (emergency, themes, zoom levels, auto-open types, privacy sandbox, protected content info, wipe data, quit), copy link to highlight. Final pass green again.
- Still unproven: behaviour in a real CEF window; manual malware file scan is not available.

## LATEST ADDITIONS (after the Help/legal round)
- AI agent: 8 tools added to reach the Python list (find_files, copy_file, move_file, open_path, clipboard_get/set, open_browser_page, image_gen). File tools stay inside the AI sandbox folder on purpose (safer than Python's whole-disk tools); each one that changes things asks first.
- Site permission bar now has Allow / Allow once / Block (Allow and Block are remembered per site, Allow once is not).
- Fixed: Linux `install.sh` looked for the wrong program name (`sps_browser` is right). `.iss` also ships Terms and Privacy. `build.yml` packs LICENSE, notices, terms, privacy, `install.sh`, the `.desktop` file (Linux) and `Info.plist` (macOS). `ci.yml` checks settings, legal texts and Android manifests are up to date.
- New guide: `docs/GITHUB_UPLOAD.md` (repository, token, upload, Actions, secrets).
- Final pass run after this: all green (compile check, Rust 189 tests + clippy, 30 JS test files, Python test, generators).
- Parity statement (honest): feature-by-feature comparison was made from the Python source (menus, settings, routes, dialogs, AI tools); it is NOT proven identical. The two browsers have never been run side by side. Remaining known differences are in docs/PYTHON_VS_CEF.md.

## STATE AT THE END OF THE LAST ROUND (read first)
- Final pass GREEN here: `tools/check_cpp.sh` (all sources against real CEF headers, Linux/macOS side), Rust 189 tests + clippy clean, 30 JS test files, `test_cef_tools.py`, `gen_all.py`, `gen_settings.py --check` (379), `gen_android_openwith.py --check`, `gen_legal.py --check`. Screenshots: `docs/screenshots/`.
- NEW this round: Help/Support/Legal/Terms/Privacy/About/Tour pages, Dashboard, Tools pack + Tab organizer, Privacy guide, Bookmark manager, Recently closed + snapshots, Profile sync manager, Open file, images toggle, full-page screenshot, paste and go, address autofill, read aloud, colour picker, extension permissions and shortcuts, soft blurred look (`soft.css`).
- NEVER RUN in a real CEF window / on Windows / on a phone: all C++ above, `platform_win.cc` (not compiled), installer scripts, Android open-with, extension shortcuts (accelerators), file dialog, image blocking, window reopening.
- First thing to do on the user's computer: build with CMake, start the browser, click through `sps://help`, `sps://toolspack`, `sps://dashboard`, the menu panel and the palette (Ctrl+K), and report what does not work.

## STATE AT THE END OF THE SYSTEM-INTEGRATION ROUND (latest, read this first)
- DONE and checked here: `tools/check_cpp.sh` all Linux/macOS sources compile against real CEF headers; Rust `cargo test` 189 passed and `cargo clippy` clean (toolchain 1.100 from conda-forge; Ubuntu's 1.75 is too old); every `tests/*.test.js` passes (new: default_browser, profiles_page, quick_easy); `tests/test_cef_tools.py` ok; `gen_all.py`, `gen_settings.py --check` (379 settings), `gen_android_openwith.py --check` ok; screenshots in `docs/screenshots/`.
- WRITTEN but NEVER RUN in real CEF / on Windows / on a phone: default-browser and registration code (`platform_*.cc`, `shell_extras.cc`), Windows registry + IShellLink code (not even compiled), installer additions (`SPS_Browser_Setup.iss` - Inno never run), Linux `install.sh` (syntax-checked only), macOS `Info.plist.in` (parsed only), Android `OpenWithActivity/OpenWithProvider` + manifests (XML parsed only), app windows, Document PiP, extension auto-update, profile picker, deep links.
- NOT DONE: Python browser not re-run offscreen for a one-by-one dialog comparison; older pages not redesigned (see docs/PYTHON_VS_CEF.md "Still different or missing").
- Rules kept: the 48 original android files are untouched (4 new files only); no ZIP except the final one.

- DONE and checked: C++ all files compile against real CEF headers (`tools/check_cpp.sh`, all ok); 25 JS tests pass (new: tests/tools_page.test.js; batch3 and settings_page updated); Rust `cargo test` 189 pass, clippy only style warnings; gen_settings --check ok (373 settings).
- WRITTEN but NEVER RUN in real CEF: shell_extras.cc, shell_perf.cc, shell_site.cc, new per-site permission mapping in shell_settings.cc, platform OpenInOtherBrowser, ui/pages/tools.html (UI is tested with a mocked bridge only).
- NOT DONE: see docs/PYTHON_VS_CEF.md section "Still different or missing" (extCheckUpdates, name-window UI, startup profile picker, document PiP, install-as-app, safe graphics toggle, Quick panel, alias deep links, 5 Lab tools, 27 saved-only settings).
- Next step: docs/NEXT_CLAUDE_PROMPT.md has the exact prompt to continue.

# HANDOFF - how to continue in a new chat

## STATE AT THE END OF THE LAST BUILD (new tab, extensions, performance, page tools)
Verified in the sandbox (final pass, Linux, no real CEF runtime):
- Rust: `cargo test --locked` 189 passed (one flaky VPN gateway test was fixed: it raced the byte counters); `cargo clippy --all-targets` finishes with warnings only, no errors.
- C++: `bash tools/check_cpp.sh` compiles every non-Windows source against the real CEF headers (after fixing 5 errors found in new code). Windows-only files (platform_win.cc, main_win.cc) were NOT compiled here.
- JS: every `tests/*.test.js` passes, including the new `tests/batch3.test.js` (all images, task manager, site info, lockdown pill, AI hub, clipboard history, extension drop-down) and the repaired `newtab.test.js` / `fav.test.js` (the old new-tab test read a copied array and could not fail; fixed). `tests/test_cef_tools.py` passes. `gen_all.py` and `gen_settings.py --check` are clean (373 settings).
- Screenshots of the new tab (light and dark), chrome bar with site info, extension drop-down, all images, task manager, extensions page and settings are in docs/screenshots (rendered with mocked bridge data, NOT from a running browser).
NEVER RUN (needs a real CEF build / network / hardware): the whole browser itself. So these are written and compile, but unproven at runtime: Chrome Web Store download and CRX unpacking, Google News and weather fetches, energy-saver freeze, hang/lag/crash recovery, wake lock, task-manager memory numbers, DevTools theme/dock preference, picture-in-picture, whole-page screenshot, SPS Lens upload form, site-information certificate fields, install_ai.py download, automatic folder sync, Windows memory/wake-lock code.
Done in the latest batches: new tab redesign (search with live suggestions, Google News, weather, tiles, SVG letter favicons); extension manager, Web Store install, write-your-own extensions, one-icon drop-down; sps://tasks task manager + error log; sleep/energy/hang/lag/crash/session/retention/sync/wake-lock/pip/screenshot/DevTools/update-channel/usage-counter/clipboard-history/work-hint settings; View all images (sps://images); SPS Lens (page by picture, image by address); AI Hub menu; lockdown pill with turn-off; site information drop-down with per-site switches; browser flags page (sps://flags opens the engine-flags settings section); HSTS hosts now saved to disk; tools/install_ai.py; docs/TEST_PORT_MAP.md.
Known limits (honest): store extensions run content scripts, styles and block rules only (no background worker, popup or options page); clipboard history only sees the clipboard while the browser window is in front; DevTools dock may be ignored by the engine in a separate window; beta updates need SPS_UPDATE_BETA.txt on the server; some Python tests (signin, manager, threat_watch, clean_exit, graphics_guard, reader mode, chrome_ext) have no automated port (see docs/TEST_PORT_MAP.md); a profile menu (switch, create, display name, work flag) was added; separate per-profile sync was NOT built (folder sync in Settings > Sync covers the whole browser); the Python "27 saved only" counter in gen_all.py counts Python settings that have no CEF counterpart (removed new-tab sections etc.).


> STOPPED EARLY at the owner's request. READ docs/STATUS_AT_STOP.md FIRST: it lists exactly what is written-but-unverified, what is not started, and the risks.

Files to give the next Claude: (1) SPS_Browser_CEF_progress_batch4.zip (this project), (2) SPS_BUILD_v40_FINAL.zip (the original Python browser, 37,143 lines; a verbatim copy is also in python_reference/).
Read first: docs/MASTER_CHECKLIST.md (CURRENT STATE section), then this file.

Rules from the owner (never break): Android folder (48 files) untouched. Only the app/window logo equals the original .ico/.png (assets/sps_browser*.png/ico); every other icon is inline SVG (tools/gen_icons.py -> ui/assets/icons.js/css) with hover/press animation that switches off with data-anim=off. No placeholders or TODO. Security logic in safe Rust (unsafe only in ffi.rs). Browser/UI in C++/CEF. Build in batches; update docs/MASTER_CHECKLIST.md and make a backup ZIP at the end of every batch. The owner said: NO tests during build batches; ONE full test + auto-fix pass at the very end, then regenerate SPS_ALL.txt (python3 tools/gen_all.py) and package SPS_Browser_CEF_FINAL.zip.

Architecture facts the next Claude needs:
- Rust crate rust/sps_safety has no JSON parser, only json::esc. C++ owns JSON via CEF (CefParseJSON/CefWriteJSON). FFI = C strings in/out, declared in cpp/sps_safety.h, wrapped in cpp/safety.h/.cc.
- Internal pages: cpp/internal_pages.* registry (sps://name -> own page / settings section / panel / action). Pages get only the bridge commands listed for them. Never give a page getSettings (it holds secrets); use uiSettings.
- Vault: Rust vaultlock.rs (lock, 5 wrong tries = 30 s wait, one-time code 6 digits/5 min/5 tries/20 s resend, forgot-password removes lock and keeps passwords), vaultkey.rs (sps2: ChaCha20-Poly1305 token, key file DPAPI1:/RAW1:), pin.rs (safe-player PIN 4-12 chars). C++ in shell_features.cc (VaultStartup/VaultOpen/HandleVaultCommand/HandlePinCommand). The one-time code goes only to notify::Show, never into a page.
- VPN (Rust, unverified): rust/sps_safety/src/vpn/*.rs. Gateway = local SOCKS5 on 127.0.0.1 with kill switch and local-address bypass; upstreams: direct, SOCKS5, HTTP CONNECT, wireproxy (WireGuard), Tor. FFI: sps_vpn_configure/gateway_port/check_server/connect/disconnect/status/queue_clear/queue_add/auto/test_all/fetch/shutdown.

NEXT WORK, in this order:
1. (DONE in Batch 5, unverified) Browser-only VPN C++ side, panel, packaging, test: see CURRENT STATE in the checklist. Files: cpp/shell_vpn.cc, ui/assets/vpn_panel.js, tools/fetch_vpn_components.py, tests/vpn_panel.test.js.
2. (DONE in Batch 6, unverified) Safe video player: rust/sps_safety/src/safeplayer.rs, C++ hooks in shell.cc (OnBeforeResourceLoad / OnBeforeBrowse), PIN rules in shell_features.cc + shell_settings.cc, ui/assets/safe_panel.js, tests/safe_panel.test.js. Deliberate deviation from Python: SafeSearch is also forced on google.com / duckduckgo.com (Python's trusted-host exemption was a bug).
3. (NO intermediate ZIPs: the user wants only SPS_Browser_CEF_FINAL.zip at the very end.) Everything else still open in docs/MASTER_CHECKLIST.md: 158 saved-only settings, Chrome UI (vertical tabs, bookmarks bar, status bar, split view, tab groups, hover preview, omnibox extras), Voice search, AI Hub, Notes, View all images, Lens, QR, Downloads/Passwords multi-select, remaining sps:// pages, Section B dialogs, Python test ports, crash/error log writer (support page reads data/error_log.txt).
4. Final pass: install Rust (recipe in the checklist), cargo test --locked, cargo clippy, check_cpp.sh, every tests/*.test.js, tools tests; fix everything found; python3 tools/gen_all.py; zip SPS_Browser_CEF_FINAL.zip.
