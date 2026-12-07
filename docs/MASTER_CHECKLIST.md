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

## Latest round (system integration) - status
| Item | Status |
|---|---|
| A: extension update check, name window, profile picker, Doc PiP, install as app, safe graphics, Quick panel, Easy access, deep links, price add, language + reduce_motion settings | written; JS parts tested with mocked bridge; C++ compiles (Linux); not run in real CEF |
| B: Android open-with (files, links, share target, web search) | written as 4 new files; not run on a device |
| C: Windows/Linux/macOS registration, set default, first-run bar, installer/uninstaller steps | written; Windows part not compiled; installer scripts not run |
| D: premium look | new pages screenshot-checked; older pages not redesigned |
| Final pass | check_cpp ok, cargo test + clippy ok, 28 JS tests ok, python tests ok |
- DONE and checked: C++ all files compile against real CEF headers (`tools/check_cpp.sh`, all ok); 25 JS tests pass (new: tests/tools_page.test.js; batch3 and settings_page updated); Rust `cargo test` 189 pass, clippy only style warnings; gen_settings --check ok (373 settings).
- WRITTEN but NEVER RUN in real CEF: shell_extras.cc, shell_perf.cc, shell_site.cc, new per-site permission mapping in shell_settings.cc, platform OpenInOtherBrowser, ui/pages/tools.html (UI is tested with a mocked bridge only).
- NOT DONE: see docs/PYTHON_VS_CEF.md section "Still different or missing" (extCheckUpdates, name-window UI, startup profile picker, document PiP, install-as-app, safe graphics toggle, Quick panel, alias deep links, 5 Lab tools, 27 saved-only settings).
- Next step: docs/NEXT_CLAUDE_PROMPT.md has the exact prompt to continue.

# SPS Browser CEF - MASTER CHECKLIST (single tracking file for the 100%-parity migration)

## STATE AT THE END OF THE LAST BUILD (new tab, extensions, performance, page tools)
Verified in the sandbox (final pass, Linux, no real CEF runtime):
- Rust: `cargo test --locked` 189 passed (one flaky VPN gateway test was fixed: it raced the byte counters); `cargo clippy --all-targets` finishes with warnings only, no errors.
- C++: `bash tools/check_cpp.sh` compiles every non-Windows source against the real CEF headers (after fixing 5 errors found in new code). Windows-only files (platform_win.cc, main_win.cc) were NOT compiled here.
- JS: every `tests/*.test.js` passes, including the new `tests/batch3.test.js` (all images, task manager, site info, lockdown pill, AI hub, clipboard history, extension drop-down) and the repaired `newtab.test.js` / `fav.test.js` (the old new-tab test read a copied array and could not fail; fixed). `tests/test_cef_tools.py` passes. `gen_all.py` and `gen_settings.py --check` are clean (373 settings).
- Screenshots of the new tab (light and dark), chrome bar with site info, extension drop-down, all images, task manager, extensions page and settings are in docs/screenshots (rendered with mocked bridge data, NOT from a running browser).
NEVER RUN (needs a real CEF build / network / hardware): the whole browser itself. So these are written and compile, but unproven at runtime: Chrome Web Store download and CRX unpacking, Google News and weather fetches, energy-saver freeze, hang/lag/crash recovery, wake lock, task-manager memory numbers, DevTools theme/dock preference, picture-in-picture, whole-page screenshot, SPS Lens upload form, site-information certificate fields, install_ai.py download, automatic folder sync, Windows memory/wake-lock code.
Done in the latest batches: new tab redesign (search with live suggestions, Google News, weather, tiles, SVG letter favicons); extension manager, Web Store install, write-your-own extensions, one-icon drop-down; sps://tasks task manager + error log; sleep/energy/hang/lag/crash/session/retention/sync/wake-lock/pip/screenshot/DevTools/update-channel/usage-counter/clipboard-history/work-hint settings; View all images (sps://images); SPS Lens (page by picture, image by address); AI Hub menu; lockdown pill with turn-off; site information drop-down with per-site switches; browser flags page (sps://flags opens the engine-flags settings section); HSTS hosts now saved to disk; tools/install_ai.py; docs/TEST_PORT_MAP.md.
Known limits (honest): store extensions run content scripts, styles and block rules only (no background worker, popup or options page); clipboard history only sees the clipboard while the browser window is in front; DevTools dock may be ignored by the engine in a separate window; beta updates need SPS_UPDATE_BETA.txt on the server; some Python tests (signin, manager, threat_watch, clean_exit, graphics_guard, reader mode, chrome_ext) have no automated port (see docs/TEST_PORT_MAP.md); a profile menu (switch, create, display name, work flag) was added; separate per-profile sync was NOT built (folder sync in Settings > Sync covers the whole browser); the Python "27 saved only" counter in gen_all.py counts Python settings that have no CEF counterpart (removed new-tab sections etc.).


> STOPPED EARLY: see docs/STATUS_AT_STOP.md (authoritative status; Batches A-D written unverified, Batch E and the listed tools not started).

Source of truth: `python_reference/` (verbatim copy of the Python project: src/ 37,143 lines). Status: [x] done and tested, [~] present but incomplete / unverified, [ ] not started.
Rule: nothing is ticked [x] unless code exists AND a test or compile-check that actually ran covers it. Android (48 files) is byte-identical to the original and must stay untouched.

## STRICT RULES (added by the owner after Batch 1 - apply to every batch)
- RULE A (clarified by the owner) - TWO parts:
  A1. Brand logo only: the app / window / taskbar / shortcut / installer icon (assets/sps_browser.ico, sps_browser.png, sps_browser_256.png) is the exact original Python logo everywhere (exe resource, window icon, installer, Linux .desktop, macOS .icns, about page). Verified by a test against python_reference/assets.
  A2. Every other icon (toolbar buttons, tab icons, menus, settings, feature buttons) is a modern, crisp INLINE <svg> (Chrome/Edge/Brave style, currentColor, 24px grid), with smooth hover/active animations. Do NOT reuse the original Python bitmap/Material icons or emoji glyphs for UI buttons.
- RULE B - Everything on this checklist is built completely, zero placeholders: all ~35 sps:// pages, browser-only VPN modes, vault parity, SPS Lens, QR, and every other item below. No `// TODO`, no stub functions, no "saved only" settings left.

## CURRENT STATE (read this first; updated at the end of Batch 6)
Batch 6 (written, NOT compiled or run): Safe video player. Setting safe_player_on is now live; the PIN is enforced in the browser process (setSetting / resetSetting / settings import / pinChange), not only in the page. The adult list is downloaded with the other lists (StevenBlack porn-only hosts) plus a built-in seed list and keywords; it is a safety net, not a guarantee.

DONE and tested earlier (tests were run before the "no intermediate testing" rule): icons (inline SVG), brand logo, sps:// registry + whats-new/support/dino, Rust vault lock/OTP/key/PIN (86 lib tests + FFI test passed under real cargo), vault C++ (compile-check passed), Passwords panel UI (vault_panel.test.js passed).
WRITTEN BUT NEVER COMPILED OR RUN (the final test pass must do this) - the whole browser-only VPN:
 - Rust: rust/sps_safety/src/vpn/* + sps_vpn_* FFI + sha2 dependency (Batch 4).
 - C++ (Batch 5): cpp/shell_vpn.cc (servers.json store, vpnb* commands, VpnStartup/VpnSync/VpnSettingChanged/VpnBrowserAuto/VpnAutoConnect), hooks in shell.cc (ApplyPreferences proxy = socks5 gateway or a closed port when the kill switch is on and the gateway cannot start; Create() calls VpnStartup before the first context preference), shell_settings.cc (VpnSettingChanged, WebRTC disable_non_proxied_udp, DoH off + no pre-resolve when vpn_dns_leak_protection), shell_features.cc (VpnShutdown on exit), shell_tools.cc (vpnb dispatch; old VpnAutoConnect moved), CMakeLists.txt.
 - UI: ui/assets/vpn_panel.js + CSS in settings.html + wiring in settings_page.js (network category). vpn_dns_leak_protection is now a live setting (catalog regenerated: 83+1 live, 157 saved-only).
 - Packaging: tools/sps_vpn_fetch.py (adds --arch override, x86 MSI), tools/fetch_vpn_components.py, build.yml step before the smoke test (--strict only on windows-x64 and linux-x64).
 - Test: tests/vpn_panel.test.js (Playwright, model of the C++ commands) - WRITTEN, NEVER RUN; likely needs small fixes (e.g. the .toast selector if two toasts overlap).
VPN limits fixed after Batch 5 (still unverified, never compiled): (1) server passwords / WireGuard configs are now SEALED in servers.json (VSeal/VOpen, data key in vpn/store.key bound to the OS user via KeyFileLoad shared with the vault; no master password so auto-connect works; old plain entries are migrated on save; an unreadable list is never overwritten); (2) crash orphans: helper.rs writes helpers.pid, reap_stale() at the first configure() checks that the pid is still wireproxy/tor and kills it (+2 Rust unit tests); (3) vpnbSystem no longer touches vpn_mode, browser VPN and whole-PC WireGuard can run together; (4) the .toast selector in tests/vpn_panel.test.js uses .last().
Remaining honest limits: the whole-PC config is still copied into the vpn_conf setting (settings.json, plain, existing behaviour); pid reaping uses ps/tasklist/kill/taskkill (no Job Object / PDEATHSIG, those would need unsafe in ffi.rs); a crash that kills the browser leaves helpers running until the next start; no real server or helper was ever connected (impossible without a server and network access here).
Deviation from HANDOFF (kept on purpose): VpnStartup runs in Shell::Create because the first ApplyPreferences needs the gateway port; auto-connect still runs after the first tab (VpnAutoConnect).
Other gaps found in Batch 4: the Safe video player feature itself (toggle, filters, PIN dialog UI; only the Rust PIN module + pinCheck/pinChange commands exist), vault "forgot" grant lasts 5 minutes by design (parity).
Toolchain recipe for the final pass (Rust is NOT preinstalled): curl micromamba from https://conda.anaconda.org/conda-forge/linux-64/micromamba-2.10.0-0.tar.bz2, extract bin/micromamba, run MAMBA_ROOT_PREFIX=/tmp/rt/mroot micromamba create -y -q -p /tmp/rtenv -c conda-forge --override-channels rust, then PATH=/tmp/rtenv/bin:$PATH CARGO_TARGET_DIR=/tmp/target CARGO_HOME=/tmp/cargohome cargo test --locked (in rust/sps_safety). C++ check: bash tools/check_cpp.sh. Node: NODE_PATH=/opt/npm-tools/node_modules node tests/X.test.js.

## 0. Batch log
- [x] Batch 1: audit, verbatim Python reference tree restored (103 files, src+tools hash-verified), threat-watch + docs + installer licence + assets + model-link checker ported, this checklist written.
- [x] Batch 2 (icons): all UI icons are inline SVG from tools/icon_paths.json via tools/gen_icons.py (91 icons, hover/press animations, off with data-anim=off); brand logo files rebuilt from the original .ico/.png (pixel-identical); tests/icons.test.js (49 checks).
- [x] Batch 4: vault parity DONE (Rust vaultlock/vaultkey/pin/secret/vaultapi + FFI + C++ + Passwords panel + sync adaptation); browser-only VPN Rust core WRITTEN (unverified).
- [~] Batch 6: Safe video player (Rust detection + SafeSearch + YouTube Restricted header, C++ enforcement, PIN lockout enforced in C++, Settings panel, panel test) WRITTEN, never compiled or run.
- [~] Batch 5: browser-only VPN C++ + settings panel + helper packaging + panel test WRITTEN, all unverified (see CURRENT STATE).
- [x] Batch 3 (sps:// pages, part 1): internal-page registry (cpp/internal_pages.*, 77 unit checks), sps:// routing in the omnibox and from our own pages, least-privilege bridge per page, sps://whats-new, sps://support, sps://dino, 10 aliases into settings/panels/actions, Rust support-form validator (src/support.rs), uiSettings/appVersion/supportInfo commands, CI now runs every Node test. tests/internal_pages.test.js (45 checks, mutation-checked).

## 1. Restore / migrate non-code items
- [x] python_reference/ (src, tools, tests, workflows, build scripts, docs) verbatim
- [x] tools/threat_watch.py (CEF word list) + test, .github/workflows/threat-watch.yml (triggers cef-update.yml)
- [x] docs/THREAT_MODEL.md, docs/ZERO_DAY_PLAN.md (CEF edition)
- [x] installer: LicenseFile + licence texts + License start-menu entry; assets/sps_browser.ico/png/256
- [x] tools/check_model_links.py + CHECK_MODEL_LINKS.bat
- [x] auto-patch.yml / make_update_keys / use_my_key / publish_update: superseded by cef-update.yml + tools/make_notice.py + Rust update.rs (originals kept in python_reference/)
- [~] tools/fetch_vpn_components.py port WRITTEN + wired into build.yml (unverified)
- [ ] tools/install_ai.py port -> fetch llama-server binary (local AI) - with AI batch
- [ ] ci_build.py/BUILD.bat/SPS_Browser.spec: Python-packaging only; CMake + build.yml replace them (decision: reference only)
- [ ] Port Python tests to CEF equivalents next to each feature: trust, vault, vpn, updater, qr, pwcheck, signin, sandbox_policy, privacy_policy, safety, manager, lab, print, reader, youtube_shield, chrome_ext, threat_watch(done)
- [x] ci.yml: runs gen_icons --check and every tests/*.test.js

## 2. Settings: 158 'saved only' settings must become enforced (catalog status 's: saved')
- [ ] **tabs** (28): enable_tab_groups, tab_grouping_auto, tab_emoji_favicon, tab_preview_hover, middle_click_new_tab, tab_audio_indicator, tab_audio_waveform, color_per_tab, open_links_in_background, open_bookmarks_in_background, confirm_before_close, confirm_on_form_close, confirm_bulk_tab_actions, close_duplicate_keep_active, bulk_reload_skips_about_pages, tab_sort_ignores_prefix_icons, copy_tabs_include_incognito, clipboard_multi_url_open_limit, markdown_export_include_titles, auto_bookmark_folder_prefix, overscroll_navigation, url_bar_show_etld, smart_paste_url, omnibox_calculator, unit_converter, emoji_picker, shortcuts_cheatsheet, default_qr_service
- [ ] **security** (25): error_pages, custom_error_pages, xss_auditing, local_remote_access, block_top_level_redirect, block_iframe_sandbox_escape, extension_sandbox, content_security_audit, tracking_protection, total_cookie_protection, block_third_cookies_incognito, block_etag_tracking, breach_check, https_upgrade_strict, hsts_preload_check, certificate_errors, certificate_transparency, block_mixed_audio_video, sandbox_untrusted_sites, block_autoplay_video, block_autoplay_audio, quiet_notification_ui, force_safe_search, safe_player_on, safe_player_pin
- [ ] **appearance** (19): custom_theme, zoom_factor, page_zoom_step, per_site_zoom, vertical_tabs, tab_position, sidebar_visible, sidebar_width, sidebar_bookmarks_tree, show_bookmarks_bar, show_status_bar, show_tab_count, immersive_fullscreen, toolbar_customizable, extensions_toolbar_visible, ext_toolbar_overflow, focus_mode, split_view_enabled, touch_mode
- [ ] **downloads** (18): download_path, max_concurrent_downloads, auto_open_download_folder_after_save, download_progress_in_title, open_pdf_in_browser, auto_open_types, fast_download_scanning, scan_archives_before_saving, skip_safe_file_deep_scan, max_download_scan_mb, download_scan_sample_kb, ask_before_large_downloads, large_download_warning_mb, allow_trusted_download_domains, keep_download_scan_log, block_unknown_executable_sources, quarantine_blocked_downloads, block_insecure_downloads
- [ ] **performance** (18): tab_sleep_enabled, tab_memory_limit, memory_saver, energy_saver, wake_lock, performance_monitor, task_manager_enabled, flags_webrtc_h264, widevine_cdm_path, auto_restart_on_hang, hang_timeout_seconds, auto_restart_on_lag, auto_recover_crashed_tabs, tab_restore_on_crash, session_auto_save, history_retention_days, local_sync_enabled, local_sync_interval_min
- [ ] **general** (17): custom_search_engines, search_shortcuts, instant_answers, voice_search, address_suggestions, search_suggestions, multi_search, startup_page, restore_last_workspace, save_last_workspace, always_on_top, auto_translate_offer, address_autofill_enabled, form_autofill, save_form_data, auto_signin, website_password_gen
- [ ] **pages** (16): screenshot_tool_v2, screenshot_format, screenshot_include_scrolled, clipboard_history_enabled, clipboard_history_max, quick_notes_floating, enable_pip, devtools_theme, devtools_dock, profile_display_name, work_domains, is_work_profile, pinned_extensions, extension_dev_mode, update_channel, send_usage_stats
- [ ] **newtab** (7): new_tab_page, newtab_show_weather_widget, newtab_weather_city, newtab_classic_white, newtab_nature_bg, newtab_nature_style, custom_new_tab_html
- [ ] **adblock** (2): filter_auto_update, notify_blocked
- [ ] **access** (2): caret_browsing, screen_reader_mode
- [ ] **sync** (2): , 
- [ ] **persite** (2): , 
- [ ] **anim** (1): 
- [ ] **network** (1): 

Also: SPS_ALL.txt says 172 saved / 348 total; the catalog really has 372 total (158 saved, 82 live, 75 guard, 17 restart, 40 ui). Regenerate SPS_ALL.txt from the catalog at the end.

## 3. Chrome / browsing UI
- [ ] Vertical tabs + tab position
- [ ] Bookmarks bar (+ toggle button)
- [ ] Status bar
- [ ] Split view
- [ ] Tab groups full (auto-group, collapse)
- [ ] Tab hover preview
- [ ] Tab organizer
- [ ] Omnibox extras: calculator, unit converter, Paste & Go / Paste & Search, voice search
- [ ] Zoom: per-site zoom, step, reset all zoom
- [ ] Session auto-save / restore last workspace / startup page
- [ ] Memory: tab memory limit, memory saver, energy saver, task manager (sps://tasks)
- [ ] Reopen closed window + Recently Closed window (reopen selected/all)
- [ ] Name this window
- [ ] Install site as app
- [ ] Open all in bookmark folder
- [ ] Copy link to highlight (#:~:text=)
- [ ] Close duplicate tabs, open URLs from clipboard
- [ ] Custom title bar tabs, toolbar customizer, extension overflow menu
- [x] Dino game (sps://dino)

## 4. Missing Python features
- [ ] Voice search
- [ ] SPS AI Hub (ChatGPT, Gemini, Claude, Meta AI, Perplexity, Grok)
- [~] SPS Notes page (sps://notes) + quick note window: ui/pages/notes.html, ui/assets/notes_page.js, notesGet/notesSave, tests/notes_page.test.js WRITTEN, never run
- [ ] View all images on a page
- [ ] SPS Lens (search by image) - SPS_ALL said PRESENT but NO code found
- [~] QR generator / send tab to phone: ui/assets/qr.js (own encoder) + Send tab tool in the Tools panel + cmd tabUrls + tests/qr.test.js WRITTEN, never run (final pass decodes with jsQR)
- [x] What's New page, Support page (Google Form link; the support page reads data/error_log.txt, which nothing writes yet: see 'crash/error log' below)
- [~] Browser-only SPS VPN: wireproxy / SOCKS5 / HTTP / Tor + kill switch + VPN UI - WRITTEN end to end, UNVERIFIED (not compiled, not run)
- [ ] Vault parity: wrong-attempt lockout, one-time-code forgot-password flow, change PIN, OS-bound default key when no master password (CEF requires a master password today)
- [~] Password analyzer (leaked / reused / weak), edit password, modern generator, strength meter: rust/sps_safety/src/pwcheck.rs + C++ (vaultCheckup*, vaultUpdate, pwStrength, pwGenerate) + ui/assets/pw_tools.js + tests/pw_tools.test.js WRITTEN, never run. The old JS-side breach check (page hashed passwords itself) was REMOVED.
- [ ] Blocked-requests log viewer, Lockdown banner, Site Information dialog + site panel
- [ ] Profile selector (Who is browsing), profile edit with photo/colour, local profile sync push/pull
- [ ] Chrome flags dialog UI, Toolbar customizer
- [ ] Userscripts manager, install extension from URL/.json, extension permissions review, dev mode, shortcuts, load unpacked
- [ ] Media Hub (global media controls) + built-in media file player
- [ ] Journeys (history by topic), Price tracker / Shopping assistant
- [ ] Profile backup/restore (.zip), import bookmarks from installed browsers, search-engine manager, theme store, customizable keyboard shortcuts editor, saved addresses
- [ ] Set as default browser, register protocol handlers, crash/error log, update channels, group policy (ADMX-style), malware/cleanup scanner, quick panel (Ctrl+Shift+Space), clipboard history, emoji picker, privacy guide
- [ ] AI: model download dialog with licence prompts, AI settings dialog, AI permission dialog parity, Read aloud
- [ ] Remaining Tools Pack modules

## 5. Internal pages (Python: ~35 sps:// names, all registered in cpp/internal_pages.cc as they become real)
- [x] sps://whats-new, sps://support, sps://dino (own pages)
- [x] sps://settings, sps://extensions, sps://sync, sps://emergency, sps://unlock, sps://permissions, sps://isolation (settings sections; each verified against the real settings page)
- [x] sps://security (side-panel Privacy tab), sps://local-ai (AI tab), sps://history (History tab)
- [x] sps://lockdown (action: turns lockdown on, then shows the Emergency page), sps://version (About page)
- [ ] sps://policy, sps://flags, sps://toolbar, sps://tour, sps://tasks, sps://components, sps://discards, sps://net-internals, sps://sync-internals, sps://inspect, sps://open-file, sps://pdf-viewer, sps://video-controls, sps://screen-capture, sps://reading-mode, sps://proceed-unsafe, sps://proceed-threat
- Note: Python's sps://security is a full dashboard dialog; the Privacy tab is the closest existing CEF view and may need a dedicated dashboard later.

## 6. UI fixes
- [x] Side-panel dropdown: 2-way scrolling + pinned corner x + Esc (tests/dropdown.test.js)
- [~] Multi-select + bulk actions: wired in Reading list, Bookmarks, History; [ ] Downloads, [ ] Passwords

## 7. Architecture check
- [x] Security core in Rust (filter, lockdown, WireGuard check, sandbox policy, vault crypto, update signature); C++ only executes OS calls
- [x] Vault lock, OTP, key file, PIN and VPN gateway logic are in Rust (VPN unverified)
- [ ] Move any new security logic (vault lockout/OTP, VPN config validation, download scan rules, trust/lookalike checks) into Rust with tests

## 8. Verification actually possible in the build sandbox
- Node/Playwright UI tests: yes (15 files). Python tool tests: yes. C++ header compile-check (tools/check_cpp.sh): yes, passes. internal_pages_test (pure C++): yes, passes. `cargo test`: NOT possible here (no Rust toolchain). Rust added in Batch 3 (src/support.rs, ffi export) is hand-checked but UNVERIFIED until CI runs `cargo test`.
