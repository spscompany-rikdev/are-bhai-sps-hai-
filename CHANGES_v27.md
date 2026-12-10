# SPS Browser — fixes applied

Drop these 3 files back into your source tree at the same paths and rebuild.

## 1. cpp/shell.cc — Tour page "ERR_UNKNOWN_URL_SCHEME" on first run
First-run tour launch called `OpenTab("sps://tour", ...)` directly instead of
`OpenInternal("sps://tour")`. OpenTab navigates Chromium to the literal string;
only OpenInternal translates sps:// into a real local page first.

## 2. cpp/shell_features.cc — "Set as default browser" button
Same bug: the bar's "Set as default" action called OpenTab with the raw
sps:// string instead of OpenInternal.

## 3. ui/panel.html — "New private tab" opens Privacy Policy instead
"New private tab" and "Privacy Policy" menu rows both used the action id
'priv'. The menu-binding object literal defines 'priv' twice, so the second
definition (Privacy Policy) silently overwrote the first (new private tab).
Renamed the private-tab row's id to 'privtab' and added its own handler.

## Same bug pattern found elsewhere, NOT yet fixed (needs a build to verify
each one's activate/private-tab behavior is preserved):
- cpp/shell.cc: profile picker on startup, Help page
- cpp/shell_extras.cc: a generic sps:// opener, "Set as default" from another
  entry point, tools-pack sections
- cpp/shell_perf.cc: openTasks command
- cpp/shell_site.cc: images viewer
Search for `OpenTab("sps://` in those files and switch to `OpenInternal(...)`,
adjusting for whether the original call needed a non-default activate/priv
flag (OpenInternal always activates and never opens as private).

---
# Round 2

## cpp/shell_downloads.cc — extensions downloaded but never installed
Chrome Web Store "Add extension" downloads a .crx. The download handler saved it
to the Downloads folder and stopped. FinishDownload now detects .crx (or the
clients2.google.com ".../service/update2/crx" URL), installs it with
InstallExtensionData, shows "Extension installed", and deletes the package.

## ui/assets/panel_features.js — download card flicker
Every progress tick rebuilt the whole list with innerHTML. Now, if only the
percent/bytes changed, the bar width and text are updated in place.

## cpp/shell_features.cc — "file:/// wants to use your clipboard"
Permission prompts for SPS Browser's own pages (file://, internal tabs/UI)
asking for the clipboard are now allowed silently. Normal tabs are still asked.

## Auto-close after ~15 min (tab sleep) — cpp/settings_gen.h, tools/py_settings.json, ui/assets/settings_catalog.js
"Memory saver" and "Tab sleep" were ON by default and CLOSE the browser of any
background tab after 15 (or 50) minutes. Defaults are now OFF. Turn them on in
Settings > Memory and energy if you want them.

## Why the same DuckDuckGo search kept coming back
After an unclean exit (running.flag left behind) the browser restores the last
session (tab_restore_on_crash). So the search reopening is a symptom of the
browser having crashed/closed unexpectedly the time before.

## Still unknown: a real crash
Please send these files from the browser's data folder after it closes by itself:
crash_trace.txt and the error log (sps://tasks shows it). They show what ran last.
Not done yet: AI panel settings/model download button, remaining sps:// OpenTab calls.

---
# Round 3 (v28): crash logs analysed

## cpp/main_win.cc — crash names were never filled in
ResolveTrace stopped at the first "== resolved" marker, so only the very first
crash was ever named. It now resolves everything after the LAST marker.

## What your crash_trace.txt / error_log.txt show
- error_log: 18 "did not close normally" lines, several seconds apart
  (10:08:25, :35, :44, :50, 10:09:13 and 19:18:50, :58, 19:19:56 ...). Each start
  died soon after, which is the "closes on first run / restores the same search".
- crash_trace: one access violation (0xc0000005) inside SPS Browser.dll
  (rva 0xacf87, called from a libcef callback), and about 15 breakpoint crashes
  (0x80000003) inside libcef.dll on the main thread. A Chromium CHECK failure in
  a release build has no log text, which is why debug.log shows no FATAL line.
- debug.log (last run): DevTools was opened at 19:33:12 and CEF logged
  "GetBrowserRuntimeStyle() requested Alloy style; only Chrome style is supported
  for DevTools popups". The app forces CEF_RUNTIME_STYLE_ALLOY (shell.cc lines
  99 and 136). This may be related but is NOT confirmed.
- Names cannot be given without sps_symbols.txt (install folder). Send it and
  these rvas can be turned into function names:
  0xacf87 0x1ded9f 0x23cc98 0x1e1e36 0xbadd6 0xbe240 0xb89dc 0xb6a78 0x237f11 0x1de8d5
