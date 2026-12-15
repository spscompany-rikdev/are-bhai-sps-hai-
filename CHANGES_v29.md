# v29
- Fix: browser closing (AV in Client::OnBeforeClose after window teardown): router null-guards, `gone_` guard in PushState, `OpenTab("sps://...")` routed to internal pages.
- Windows: install folder gets read access for AppContainer (GPU helper) at install and at first run (icacls) - targets the first-run crash.
- Fix compile: cef_parser.h in shell_downloads.cc.
- AI assistant: Models (download) section with Download/Cancel/Use/Remove + progress (official Hugging Face https addresses, saved in the data folder, .part file until complete);
  AI settings: context window, messages remembered, automatic trimming, temperature, max answer length, CPU threads, reset, apply & reload.
- Linux: Chromium's setuid sandbox helper path was split at the space in 'SPS Browser' (zygote exit 127). Linux folder is now 'SPS-Browser'; sandbox stays on.
- DevTools / extension / pop-up windows now get the SPS icon (Views icon + WM_SETICON on Windows).
- Windows build fix: `small` is a macro in the Windows headers (platform_win.cc). tools/check_cpp_win.sh now really compiles (it was silently skipping when mingw was missing) and defines `small` like MSVC.
- crash_trace.txt now also lists return addresses found on the crashing thread's stack ("-- stack scan"): shows who made a bad call when the normal stack walk ends.
- Restoring old tabs: first tab opens at once, the others one by one (700 ms apart); at most 30 tabs normally, 8 after a crash, 3 after a repeated crash. Less lag and flicker at start.
- Closing tabs / last tab: the per-window event handler kept only a raw pointer to the window object; it now keeps a reference, so closing tabs can no longer touch a freed window (likely cause of the browser closing itself).
- Chrome Web Store: the store's own "Add to Chrome" button opened a bare engine window. That pop-up is now cancelled and the extension is downloaded and installed into SPS Browser directly (also available in the Extensions menu: "Add ... to SPS Browser").
- Three-dot / extensions menu: the view height counted the padding twice (black strip at the bottom); now uses the real height and follows size changes.
- Internal pages whose file name differs from the sps:// name (default-browser, bookmark-manager, recently-closed, security-log, privacy-guide, sync-manager) were not recognised as our own pages, so every call they made to the browser was refused ("Could not reach the browser"). Fixed in internal_pages.cc + test.
- ROOT CAUSE of "closes by itself / first run crash / stuck safe mode" (found with the new stack scan): the file monitor (FileMonitor::ScanOnce) converted file paths with std::filesystem::path::string(), which throws on Windows for file names with characters outside the ANSI code page (e.g. Bengali names in Downloads/Desktop/Documents). The exception was uncaught and ended the browser. Now UTF-8 conversions, per-file try/catch and a catch in the monitor thread.
- One-time reset of startup_stage (stage_epoch.txt = 34): installs stuck in reduced "safe" stages return to full protection.
- Private tabs: a link / window.open / "open in new tab" from a private tab now opens a private tab (same private data, no history, not restored, private look). Tab opened by a page inherits private / profile / untrusted from its opener.
- Extensions: after an install from the Web Store page or a .crx download the toolbar updates at once (no restart); store pop-up handling no longer needs a "user gesture" and installs only once per click.

## v37
- Tab close: view is removed from the window BEFORE CloseBrowser (DetachAndClose); window-close requests within 2 s of a tab close are ignored.
- Update check shows a result (available / latest / error) on sps://about.
- Sidebar settings: "Open the full settings page" button; toast hardened.

## v38
- Sidebar "Deleted"/toast: CSS-animation auto-hide, click or tab switch dismisses it.
- Web Store: a store page's "Remove from Chrome" now removes the extension (was re-installing); bare engine windows opened by store pages are suppressed; toolbar refreshes after add/remove/toggle; right-click an extension icon for its own menu.
- AI sidebar rebuilt like the old browser: chat history (search, pin, rename, export, delete), "..." menu (export, AI settings, Activity log, Memory, Revoke permissions, Models folder), Download button + model list, custom instructions, auto web search, save-chats switch. New commands aiOpenModelsFolder, aiMemory op "del".

## v39
- Themes: the UI views now receive a "settings" event when a setting changes (it was never sent), so Forest/Ocean/etc. apply at once.
- Profile button (avatar) in the toolbar with a dropdown (switch, add, manage cards).
- Stray engine windows (extension pages, store dialogs): App::GetDefaultClient adopts them (web pages become tabs, chrome:// and extension pages are closed).
- New tab: suggestions above the news; "Add shortcut" dialog no longer squeezed (global form rule).
- AI menu/buttons explicit colours; toast hides by display:none too.
- macOS: OpenPath/ShowInFolder use `open` (was xdg-open).

## v40
- Toast: anim.css kept every `.toast` permanently visible (animation fill "both" ended at opacity 1) -> the black empty bar over the menu. Fixed in anim.css and panel.html.
- AI sidebar: menu was painted under the chat (stacking) and confirm()/prompt() do not exist in the panel -> own dialog; delete / delete all / rename / pin work (tests/ai_menu.test.js).
- AI: a downloaded model is selected by default; clear message when the engine is missing; CI now bundles llama-server (tools/install_ai.py --os/--arch) into every package that has a llama.cpp build.
- Start-up profile cards (Chrome-like) when a second profile exists; setting default on.
- batch3 test: "(current)" label restored in the profile dropdown.

## v41
- Tab close crash/"browser closes": Client::DoClose now returns true unless the whole window is being closed (Shell::WindowCloseRequested). The default (false) made CEF send a close request to the top-level window when the closed tab became ready (after unload handlers / renderer shutdown, seconds later) -> whole window closed, UI froze, libcef CHECK on shutdown.

## v42
- Profile picker is now a separate small window (like Chrome) shown at start-up when extra profiles exist; the main browser starts after you choose. Menu → "Switch profile…" reopens it any time.

## v43
- Downloads: no more Explorer "Save as" box by default (setting "Ask where to save" now defaults to off); a name that is taken becomes "name (1).ext" instead of a replace prompt that froze the window; the progress list is sent at most 4x per second.
- Passwords: "Import CSV" and "Import backup" use the native file dialog (the page file chooser did not open in the panel).
- Memory watchdog (settings `memory_watchdog`, `memory_watchdog_limit_mb`): checks browser + AI engine memory every 15 s; stage 1 stops the AI engine, stage 2 restarts the browser in the same profile with the same tabs (not during downloads, not in the first 3 min, max once per 10 min).
- AI: "Set everything up automatically" (default on): `aiAuto` reads RAM/free RAM/cores and picks model, context, threads; one-time confirmed model download when none is installed; the plan shrinks after the watchdog had to stop the engine.

## v44
- CI: removed the deprecated `u8path` calls (they made the Linux/macOS check fail).
- Downloads: the default "download_path" was "/root/Downloads" (taken from the machine that generated the settings table), so Windows saved into C:\root\Downloads. Default is now empty = the real Downloads folder; paths like "/root/..." are ignored on Windows.
- Extensions: Web Store "Add to Chrome"/"Remove from Chrome" is handled inside the page (click captured, label rewritten from this browser's own list), so no engine/Chrome window opens any more; toolbar button of a store extension opens its own popup page (chrome.* helper with storage, i18n, tabs) in a drop-down under the toolbar; options page from inside the popup.
- AI: calls to the local engine go through the browser process (`aiHttp`): the engine's key is no longer sent by the page, which the cross-origin check refused (no answer). Engine output is kept in local_ai/server.log and shown when the engine quits. Claude-style white/off-white interface, switches (This page / Web search / Memory / Files / Browser actions), greeting, smoother streaming.

## v45
- Windows build fix: `std::max` in platform_win.cc collided with the `max` macro of windows.h on MSVC (C2589); now `(std::max)` and `NOMINMAX` is defined for every Windows target in CMakeLists.txt.
- AI: the engine (llama-server) can now be fetched from inside the browser (`aiInstallEngine`, official llama.cpp release; asks once); AI logo is the browser logo; install_ai.py also knows the older "avx2" Windows asset name.
- Web Store button: own `__spsStoreCmd` bridge so it works even when the page guard is off.

## v46
- Downloads: a failed download now says why ("Failed · no permission to write in the Downloads folder" ...), the reason is written to the error log, and when the automatic save fails for a file reason the system Save-as box opens once so the user can pick a folder that works.
- Profiles: every window has its own profile (several profiles at the same time). Starting the exe again shows the picker with the profiles that are already open greyed out; choosing one opens a new window in that profile (the first keeps running). Menu "Switch profile" does the same. One request context per profile for the whole process.
- Extensions: popup page text `__MSG_x__` is substituted (name, HTML); real extension icon in the toolbar and lists (from manifest icons); one extension = its own icon, two or more = ONE puzzle button with a list (click a row to open its popup); "Manage" footer in the popup.
- Chrome Web Store: the page button label ("Add to Chrome"/"Remove from Chrome") is now rewritten through shadow DOM too, polled every 0.9 s; the "Switch to Chrome" banner is hidden.
- Sign-in: window.open() with a size, and known OAuth addresses (Google, Microsoft, GitHub, Facebook, Discord, ...) open in their own small window (opener kept). The user agent no longer loses its "Chrome/<version>" token (user_agent_product removed), which is what made Google show "this browser may not be secure".
- Themes: the setting `theme` only allowed 7 names, so Violet/Graphite/Mint/Gold/Paper were rejected; all are allowed now plus "Custom". Every theme is a full palette (anim.js), the Theme store shows real previews, and "Make your own theme" has 6 colour pickers, live preview, dark flag, copy/paste theme code.

## v47 (includes v46)
- Title bar like Chrome: the tab strip is the title bar and carries minimise / maximise / close (setting `custom_titlebar`, restart needed; standard Windows title bar when off). With vertical tabs or tabs at the bottom the buttons move to the end of the toolbar.
- Toolbar button to switch between horizontal and vertical tabs.
- Our own pages (themes, help, tools ...) open as a drop-down under the toolbar (setting `pages_in_dropdown`), with "Open in a tab".
- New-tab background picker: categories, 80 built-in pictures (planets, birds, mountains, ocean, galaxy, forest, desert, city, aurora, abstract), "Upload from this computer" (saved in the profile folder), Default; the build downloads public-domain photos (tools/fetch_wallpapers.py, credits in docs/WALLPAPER_CREDITS.md).
- Profile picker is shown at every start, also with a single profile (setting profile_picker_on_start).
- The 3-dot menu is a drop-down (panel.html in a scrolling frame under the toolbar). Settings and all our sps:// pages now open as drop-downs too (`pages_in_dropdown`); "Open in a tab" still available. Only sign-in pop-ups, the profile picker and DevTools get windows.
- No sound on YouTube: the audio handler captured every stream and played nothing (GetAudioParameters returned true). Now false, sound plays; the tab sound indicator no longer updates.
- Right-click menu like Chrome (page / link / image / video / selection / text field) with Inspect opening DevTools on the clicked element, View page source, copy link, save as, search the selection. `platform::SetClipboardText`.
