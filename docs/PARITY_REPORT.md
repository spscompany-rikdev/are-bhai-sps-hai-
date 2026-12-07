# Parity report: Python browser vs CEF browser

## How it was checked (and what it cannot prove)
- The Python browser was started for real (offscreen, software rendering). Its main menu, the Settings window and about 100 dialog functions were opened by a script; 194 different menu entries and 57 dialog titles were recorded (`tools/parity/python_inventory.py`).
- The CEF side could NOT be started as a real window in the build sandbox (the CEF engine cannot be downloaded there). Its pages were run in headless Chromium with a mocked bridge (`tools/parity/cef_inventory.js`), and its commands were read from the C++ sources.
- An automatic word-match found 100 of the 251 names without a counterpart by wording. Each was then checked by hand against the CEF sources.

## Result of the hand check
| Group | Items | Outcome |
|---|---|---|
| Exists under other words | most of the 100 (Clear cache = Clear browsing data; Trust Center; Developer tools F12; Journeys; Lens; Run on startup; Open externally; Import from Chrome/Firefox; Profile backup/restore; extension store; Claude and Grok in the AI hub; accent colour; custom fonts; pop-up exceptions; Content policy / Group policy view = `sps://tools#internals`) | OK |
| Missing, added now | Emergency controls (lockdown, WebRTC off, WASM off, force HTTPS, strict isolation, blocked sites), Theme store, Per-site zoom levels, Auto-open file types, Privacy sandbox, Protected content info, Wipe all browser data, Quit, Copy link to highlight, Security dashboard route | `sps://controls` (+ aliases emergency, themes, zoom-levels, auto-open, privacy-sandbox, protected-content, wipe), palette and menu entries |
| Missing, added earlier | Help, Support links, Terms, Privacy, Licenses, About, Tour, Dashboard, Tools pack, Tab organizer, Privacy guide, Bookmark manager, Recently closed, Snapshots, Sync manager, Open file, Images off, Full-page screenshot, Paste and go, Autofill page, Read aloud, Colour picker, extension permissions and shortcuts | see docs/PYTHON_VS_CEF.md |
| Better than Python | Widevine: Python needed a hand-typed path and did not include the module; CEF now finds the Widevine that Chrome / Edge / Brave already keep on the computer and uses it (setting `widevine_auto`, status on `sps://protected-content`). Nothing of Google's is shipped. | best effort, untested |
| Different on purpose | PDF viewer is the built-in Chromium viewer (view, search, print, save, fill forms, draw and highlight with `PdfInk2`) instead of Python's own; AI file tools stay inside the AI sandbox folder | documented |
| Added | Manual "Scan a file" (`sps://scan-file`): built-in content scan + the antivirus engine of the computer (Microsoft Defender via MpCmdRun, newest platform copy first; ClamAV on Linux); nothing is deleted. Downloads were already scanned the same way. "Hide local AI sidebar" = palette entry "Hide or show the AI button"; "Refresh toolbar buttons" = palette entry of the same name | done |

## What is still unproven
Nobody has run the CEF window next to the Python window yet. Compile checks, Rust tests and mocked-bridge page tests pass, but behaviour inside real CEF (dialogs, accelerators, file dialog, image blocking, installers on Windows/macOS/Android) is untested.

## Windows build safety
Every C++ source is now cross-compiled for Windows with mingw-w64 against the real CEF headers (`tools/check_cpp_win.sh`, also a CI step). This found one real build breaker (`CefEnableHighDPISupport` no longer exists; high-DPI awareness now comes from the manifest). macOS-only code could not be checked here.
