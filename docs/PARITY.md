# Old Python browser vs this CEF edition (honest status)

Legend: ✅ done and tested here · 🟡 done in code, first real run happens in CI/Windows · ⬜ not yet (planned) · ➖ replaced by something equivalent

| Area | Status | Notes |
|---|---|---|
| Real Chromium engine, process sandbox | 🟡 | CEF + bootstrap sandbox (needs first Windows run) |
| Tabs: new, close, switch, middle-click close, popups open as tabs, pin, mute, duplicate, close others/right, reopen closed, sleeping tabs, right-click menu | 🟡 | tab groups (coloured, named), drag-to-reorder 🟡; move tab to a new window ⬜ |
| Address bar, search (DuckDuckGo default), https-first typing | 🟡 | suggestions, voice search ⬜ |
| Back / forward / reload / stop / home / dev tools / print | 🟡 | |
| Bookmarks (star, list, new-tab tiles), history (1000 entries, clear) | 🟡 | folders, import/export (Netscape HTML, works with Chrome/Edge/Firefox files) 🟡; bookmark bar ⬜ |
| New-tab page | 🟡 | speed-dial sections ⬜ |
| Fake-bank / look-alike blocking (~100 brands), bank chip | ✅ | Rust, identical results to the Python version on 1210 test URLs |
| Warning page before the fake site loads | 🟡 | |
| Protection score + one-click banking-safe settings | ✅ (logic) 🟡 (UI) | only settings the engine really enforces are marked as such |
| Safe-download rules (double extension, programs, RTL trick) | ✅ | scan-before-save / quarantine / archive scan ⬜ |
| Pop-up blocker, third-party cookies, Do-Not-Track, HTTPS upgrade | 🟡 | Chromium preferences / features |
| SPS Lab: 47 page tools + 42 text/number tools (89) | ✅ tools, 🟡 panel | the 5 window-only utilities of the Python Lab ⬜ |
| Page X-Ray, Change Radar | 🟡 X-Ray / ⬜ Radar UI | Radar code exists in `lab_core.py` |
| Signed updates (Ed25519, SHA-256, https only) | ✅ verify, 🟡 check | download + silent install ⬜ (opens the signed link for now) |
| Automatic CEF update + release + rollback | 🟡 | `cef-update.yml` |
| AI assistant | 🟡 | any OpenAI-compatible server; Ollama on the same PC by default |
| Automation (Python scripts through DevTools protocol) | ✅ helper, 🟡 browser | |
| Ad & tracker blocker with filter lists, malware-domain list, per-site switch, counter | ✅ rules (Rust, tested) 🟡 hook | StevenBlack hosts + URLhaus, refreshed every 3 days; YouTube ad shield is a page script and may need updates when YouTube changes |
| Password manager: encrypted vault, save/autofill, CSV import, generator, breach check | ✅ crypto (Rust, tested) 🟡 UI/hooks | master password cannot be recovered; autofill only on https, never in private tabs; browser-password import from the old Python vault ⬜ |
| Private tabs, profiles, restore last tabs | 🟡 | guest tab (= isolated private tab, nothing saved, no bookmarks shown) and workspaces (named sets of tabs) 🟡 |
| Per-site permission prompts + panel, cookie manager, Clear browsing data (time range), safety check, clear on exit | 🟡 | per-site content settings page (JS/images per site) ⬜ |
| Find in page, per-site zoom, command palette, shortcuts, screenshot, save page, save as PDF, view source, translate (via Google), reader, PiP | 🟡 | Chromium has a built-in PDF viewer |
| Proxy (manual), Tor (needs Tor running), secure DNS | 🟡 | browser-only; whole-PC WireGuard VPN ⬜ |
| Download manager (progress, pause/resume/cancel, open, show in folder, delete), reading list, notes | 🟡 | Windows Defender scan after download (flagged files are deleted, open is blocked while scanning); needs Defender present, otherwise shows "no scanner" |
| Linux / macOS | ⬜ | code is portable, CI builds Windows only |
| SPS Shield extension, Android app | ➖ | stay separate projects |

Rule for this table: a ✅/🟡 means code exists; nothing is claimed as "tested on Windows" before a CI run has passed.

Privacy notes: the blocker downloads two public lists (raw.githubusercontent.com, urlhaus.abuse.ch); Translate sends the page address to Google; Breach check sends only the first 5 characters of a SHA-1 hash to haveibeenpwned.com. All three are user-triggered or can be switched off.

Still not done (honest list): move tab to a new window, per-site JavaScript/image settings, whole-computer WireGuard VPN (a browser cannot create one; use a VPN app), page alert/confirm/prompt show in the bar under the toolbar (prompt returns the default text, no typing yet), extension support, sync, Android.

## Update (2026-11-17)
- Multi-select (checkbox, Ctrl/Shift range, select all, Ctrl+A, Esc, sticky bulk bar) in History, Bookmarks, Reading list (`ui/assets/multilist.js`, tests/multilist.test.js). Bulk: delete, open all, copy links / Markdown / JSON, bookmark, add to reading list, delete whole site, move to folder.
- Address-bar dropdowns scroll both ways with an × close button (chrome.html); panel dropdowns use native scrolling.
- 24 more settings now enforced by guard.js (timezone/language spoof, CSP meta, miner/social-tracker blocking, data: link block, auto dark sites, word highlight, auto refresh, JSON/CSV/Markdown viewers, colour picker Alt+Shift+C, text-to-speech Alt+Shift+S, speed reader Alt+Shift+R, keyboard hints Alt+F, link preview, smooth scroll).
- STILL "saved only": 158 catalog settings (172 Python keys) — mainly download-scan options, vertical tabs / tab position, bookmarks bar, status bar, split view, tab groups UI, search/omnibox extras, new-tab options, zoom/session/memory options. Listed one by one in SPS_ALL.txt. certificate_transparency, xss_auditing, send_usage_stats, devtools_theme/dock are not applicable to CEF.
