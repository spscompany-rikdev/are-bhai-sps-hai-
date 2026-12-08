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

# STATUS AT STOP (owner asked to stop and hand over; 2026-11-22)

## STATE AT THE END OF THE LAST BUILD (new tab, extensions, performance, page tools)
Verified in the sandbox (final pass, Linux, no real CEF runtime):
- Rust: `cargo test --locked` 189 passed (one flaky VPN gateway test was fixed: it raced the byte counters); `cargo clippy --all-targets` finishes with warnings only, no errors.
- C++: `bash tools/check_cpp.sh` compiles every non-Windows source against the real CEF headers (after fixing 5 errors found in new code). Windows-only files (platform_win.cc, main_win.cc) were NOT compiled here.
- JS: every `tests/*.test.js` passes, including the new `tests/batch3.test.js` (all images, task manager, site info, lockdown pill, AI hub, clipboard history, extension drop-down) and the repaired `newtab.test.js` / `fav.test.js` (the old new-tab test read a copied array and could not fail; fixed). `tests/test_cef_tools.py` passes. `gen_all.py` and `gen_settings.py --check` are clean (373 settings).
- Screenshots of the new tab (light and dark), chrome bar with site info, extension drop-down, all images, task manager, extensions page and settings are in docs/screenshots (rendered with mocked bridge data, NOT from a running browser).
NEVER RUN (needs a real CEF build / network / hardware): the whole browser itself. So these are written and compile, but unproven at runtime: Chrome Web Store download and CRX unpacking, Google News and weather fetches, energy-saver freeze, hang/lag/crash recovery, wake lock, task-manager memory numbers, DevTools theme/dock preference, picture-in-picture, whole-page screenshot, SPS Lens upload form, site-information certificate fields, install_ai.py download, automatic folder sync, Windows memory/wake-lock code.
Done in the latest batches: new tab redesign (search with live suggestions, Google News, weather, tiles, SVG letter favicons); extension manager, Web Store install, write-your-own extensions, one-icon drop-down; sps://tasks task manager + error log; sleep/energy/hang/lag/crash/session/retention/sync/wake-lock/pip/screenshot/DevTools/update-channel/usage-counter/clipboard-history/work-hint settings; View all images (sps://images); SPS Lens (page by picture, image by address); AI Hub menu; lockdown pill with turn-off; site information drop-down with per-site switches; browser flags page (sps://flags opens the engine-flags settings section); HSTS hosts now saved to disk; tools/install_ai.py; docs/TEST_PORT_MAP.md.
Known limits (honest): store extensions run content scripts, styles and block rules only (no background worker, popup or options page); clipboard history only sees the clipboard while the browser window is in front; DevTools dock may be ignored by the engine in a separate window; beta updates need SPS_UPDATE_BETA.txt on the server; some Python tests (signin, manager, threat_watch, clean_exit, graphics_guard, reader mode, chrome_ext) have no automated port (see docs/TEST_PORT_MAP.md); a profile menu (switch, create, display name, work flag) was added; separate per-profile sync was NOT built (folder sync in Settings > Sync covers the whole browser); the Python "27 saved only" counter in gen_all.py counts Python settings that have no CEF counterpart (removed new-tab sections etc.).


Nothing in this project has been compiled or run since Batch 5. All code below was written but NEVER compiled, tested or run.

## Written, unverified (Batches A-D, this stretch)
- A: policy.rs, shell_policy.cc (error pages, HSTS, https-only, XSS, redirects, cert decisions, CSP log, security log ring), security_log page, app.cc flags, guard.js blocks.
- B: scan.rs (+ sps_scan_json FFI), shell_downloads.cc (limits, quarantine, scan, queue, big-download bar).
- C: shell_omni.cc + omnibox.js (suggestions, keywords, multi-search, smart paste, mic), forms/pw-gen in guard.js, new tab variants, auto sign-in, per-site defaults.
- D: shell_ui.cc, side.html, status.html (side bar, status bar, bookmarks bar, ext buttons, toolbar customizer, tab count/preview, audio indicator, split view, focus mode, zoom, tab groups).
- tools/settings_impl.py marks for A-D; last generator run: 372 settings {live 193, guard 79, restart 24, ui 44, saved 32}.

## NOT STARTED (Batch E = the remaining 32 "saved only" settings)
tab_sleep_enabled, memory_saver, tab_memory_limit, energy_saver, wake_lock, auto_restart_on_hang, hang_timeout_seconds, auto_restart_on_lag, auto_recover_crashed_tabs, tab_restore_on_crash, session_auto_save, history_retention_days, performance_monitor, task_manager_enabled (sps://tasks), local_sync_enabled, local_sync_interval_min, sync_auto, sync_encrypt, screenshot_tool_v2, screenshot_format, screenshot_include_scrolled, clipboard_history_*, enable_pip, devtools_theme, devtools_dock, profile_display_name, work_domains / is_work_profile, extension_dev_mode, update_channel, send_usage_stats.
Plan: new cpp/shell_perf.cc (5 s tick: tab sleep, energy-saver freeze via CDP Page.setWebLifecycleState, session auto-save, history pruning, sync timer), watchdog thread + error_log.txt writer, OnRenderProcessTerminated handling, wake_lock in platform.h/_posix/_win, sps://tasks page. Python reference: python_reference/src/sps_perf.py.

## NOT STARTED (tools)
View all images, SPS Lens, AI Hub, lockdown banner, Site Information dialog + site panel, profile selector/edit/sync, Chrome flags dialog, tools/install_ai.py port, ports of Python tests (trust, vault, vpn, updater, qr, pwcheck, signin, sandbox_policy, privacy_policy, safety, manager, lab, print, reader, youtube_shield, chrome_ext), HSTS persistence flag (hsts_dirty_).

## Known risks for the final pass (expect compile/test fixes)
CefAudioHandler / OnFullscreenModeChange signatures; SetFlexForView on panel layout; CefBoxLayout name; visibility of HostOf/IsWeb/JsonEscape/PctEncode/FetchText in new .cc files; SettingNum/SettingStr; UpdateWindowTitle replacement in shell.cc; Verdict enum names in shell_downloads.cc; platform::ShowInFolder/OpenPath; qr.js version table; pw_tools.test.js and omnibox.test.js expectations; ext_test.cc vs WrapScript default param; gen_all.py needs rows for policy/scan.
Caveats: tab_position "bottom" = strip under toolbar; tab hover preview shows title/URL/state (no thumbnail); voice search only if SpeechRecognition exists; default_qr_service intentionally unused.

## Settings UI architecture (answer to the owner's question)
Generated catalog: tools/settings_impl.py -> tools/gen_settings.py -> ui/assets/settings_catalog.js, cpp/settings_gen.h, docs/SETTINGS.md. Rendered generically by ui/assets/settings_page.js (bool/int/choice/range/str controls, list/dict as JSON textarea, grouped by category) plus custom panels (vpn_panel.js, safe_panel.js, pw_tools.js, notes, QR, security log). Side panel, new tab, side bar, status bar are separate HTML components.

## Verification run (2026-11-22, done at the owner's request)
- Rust: cargo test --locked = 189 tests pass; cargo clippy --all-targets has no errors (ffi.rs got an explained allow for the C-ABI raw-pointer arguments). Many clippy style WARNINGS remain (not cleaned).
- C++: tools/check_cpp.sh syntax check passes for every .cc file after 3 fixes (CefBoxLayout include in shell.h, WipeStr forward declaration, CefString + operator). This is a syntax/type check against CEF headers only: it was NOT linked and NOT run, so runtime behaviour of the C++ is still unverified. Windows files (platform_win.cc, main_win) are not covered by the check on Linux.
- JS (Playwright): all 22 tests/*.test.js pass after fixing 2 REAL bugs (bookmarks bar replaced the main tab-state handler so no tabs showed; custom_theme code wiped accent_color), 1 UX bug (VPN row double-click lost after repaint) and 4 stale test expectations.
- python3 tests/test_cef_tools.py passes; gen_settings.py regenerated (372 settings: live 192, guard 79, restart 24, ui 44, saved 33).
- Screenshots of the UI came from the HTML files in a headless browser with a mocked bridge, not from the real CEF window.
