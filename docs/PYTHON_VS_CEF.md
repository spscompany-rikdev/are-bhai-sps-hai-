# Python browser vs CEF browser: what was compared and what is left

How this was compared: the Python browser was run offscreen in the sandbox (PyQt6) and its menus, panels and patches (`_v33`, `_v34`, `_v36`) were read from source; the CEF browser UI was rendered in headless Chromium with a mocked bridge. The real CEF binary could NOT be started in the sandbox, so every C++ line is only compile-checked against the real CEF headers, never run.

## Added in this round (written, compiles, JS part tested with a mocked bridge; NOT run in real CEF)
| Python feature | CEF now |
|---|---|
| Per-site permissions (about 10) | 39 switches in 4 groups (Permissions, Devices, Page content, SPS protection), searchable in the lock drop-down and as cards in Settings > Site permissions. Applied through CEF content settings (`SetContentRule`) |
| Task manager, Picture-in-picture, clipboard history, site information, all images, SPS Lens, AI Hub, Profiles | menu + palette entries, pages `sps://tasks`, `sps://images` |
| Journeys, price tracker, media hub, backup/restore, import bookmarks from other browsers, internals (components, network, sync, memory/discards, policy file) | page `sps://tools` (aliases: journeys, net-internals, components, sync-internals, discards) + `cpp/shell_extras.cc` |
| Close blank tabs, clear data of this site, open in another browser, export history, coupon search | palette entries + shell_extras |
| Extension reload and manifest view (developer mode) | `extReload`, `extManifest` |
| Crash recovery, energy saver, hang watchdog, error log | `cpp/shell_perf.cc` |

## Added in the latest round (ADDED = written here; compiles for Linux/macOS code; NOT run in a real CEF process)
| Python feature | CEF now | Status |
|---|---|---|
| Default browser dialog, status, "Set as default", first-run bar (20 s) | `sps://default-browser`, Settings > Default browser, menu/palette entry, bar `defbrowser`, setting `default_browser_check` | ADDED |
| Register with OS (Windows registry, Linux .desktop + xdg, macOS LaunchServices + Info.plist) | `platform::RegisterAsBrowser / SetAsDefaultBrowser / QueryDefaultBrowser / UnregisterAsBrowser` | ADDED (Windows code never compiled) |
| "Open with SPS Browser" shell entry, file types html htm xhtml pdf svg webp mhtml, links http https ftp | installer `.iss` (HKCU keys), `installer/linux/install.sh`, `installer/macos/Info.plist.in`, command-line / relaunch handling (`NormalizeOsTarget`, `OnAlreadyRunningAppRelaunch`) | ADDED |
| Phone: open files and links with SPS Browser, share target | `OpenWithActivity`, `OpenWithProvider`, generated manifests in `src/debug` and `src/release` (the 48 original files untouched) | ADDED (not run on a phone) |
| Extension auto-update check | `extCheckUpdates`, Extensions page button, setting `extensions_auto_update` (60 s after start) | ADDED |
| "Name this window" | palette entry + box in `chrome.html` | ADDED |
| Startup profile picker | `sps://profiles`, setting `profile_picker_on_start` | ADDED |
| Document Picture-in-Picture | `docPip` (small always-on-top window) | ADDED |
| Install this site as an app | box + list in `chrome.html`, `appInstall/appList/appRemove/appOpen`, Desktop shortcut, own window `--app-url` | ADDED |
| Safe graphics toggle | setting `safe_graphics` (restart), palette entry `safeGraphicsToggle` | ADDED |
| Quick panel, Easy access bar | toolbar buttons `b-quick`, `b-easy` (switches, tab sleep, tools, search; media / photo / page tools) | ADDED |
| Deep links `sps://journeys`, `net-internals`, `components`, `sync-internals`, `discards`, `policy` | open their own section of `sps://tools` | ADDED |
| Price tracker "add" from the tools page | button "Track the page I came from" (`priceAdd`, `tools_src_`) | ADDED |
| Settings `language`, `reduce_motion` were missing from the Settings page | restored (they were hidden by a wrong merge in `gen_settings.py`) | ADDED |

## Found already done (the older list was out of date)
- Lab tools: 89 in the page + the 5 window tools (Change Radar remember / what changed / list, File checksum, Timer and stopwatch) = 94, same as Python.
- Python settings "stored but not enforced": every one is now live, an alias of a CEF setting (`tools/gen_all.py` ALIAS table), or data/flag that is not a setting (12). `gen_all.py` reports 0 "saved only".


## Added in the last round (Help, legal, Python parity) - written; checked with mocked-bridge tests and the CEF-header compile; NOT run in a real CEF
| Python feature | CEF now |
|---|---|
| Help menu, F1, shortcuts list | `sps://help` (searchable guide, tiles, shortcuts), F1 key, "Help" section in the menu panel |
| Support form | `sps://support` (already there), now also linked from Help, About, Legal, menu and palette |
| License and legal, GPL-3.0, notices | `sps://licenses`, `sps://notice`, `sps://third-party` (CEF, Chromium, 39 Rust crates, helpers) |
| Terms and conditions, privacy policy | `sps://terms`, `sps://privacy` (texts in `extras/`, packed by `tools/gen_legal.py`) |
| About dialog and update check | `sps://about` |
| First-run tour | `sps://tour` (12 steps, shown once, replay from Help) |
| Privacy Dashboard, Browser Stats, Usage statistics, Crash Reports | `sps://dashboard` (+ aliases privacy-dashboard, stats, usage-stats, crash-reports); blocked counts by kind |
| Tools Pack (30+ bulk actions), Tab Organizer | `sps://toolspack`, `sps://organizer` |
| Privacy Guide | `sps://privacy-guide` (six steps) |
| Bookmark Manager | `sps://bookmark-manager` (search, folders, edit, delete, open all, import, export) |
| Recently Closed Tabs, Reopen Closed Window, Session Snapshot | `sps://recently-closed`, `reopenWindow`, `snapshotSave/Restore` |
| Profile Sync Manager | `sps://sync-manager` |
| Open File / Open Media File | native dialog, `openFile`, Ctrl+O entry in menu and palette |
| Toggle Images | `tabImagesToggle` (blocks image requests of the tab) |
| Full Page Screenshot | palette entry, `screenshot {full:true}` |
| Paste & Go, Paste & Search | palette entries (`? text` forces a search) |
| Autofill This Page, address details | drop-down "Address details for autofill", `autofillPage` |
| Read Aloud, Colour Picker | `readAloud` (speech synthesis), `pickColor` (EyeDropper) |
| Extension permissions, extension shortcuts | "Permissions" and "Shortcut" buttons on the Extensions page, `extShortcutSet` (real accelerators) |
| Soft, classic look with blurred background | `ui/assets/soft.css` + calmer palette in `theme.css` for all pages |

### Not identical to Python (honest)
- PDF: the built-in Chromium PDF viewer is used (form filling and ink annotation of the engine); Python had its own annotator.
- Usage statistics: a stored choice only; this version contains no sender (neither had Python's).
- Bookmark folders: created by giving a bookmark a folder name; empty folders are not kept.
- Everything above has never been run inside a real CEF window or on Windows/macOS/Android; the next comparison against the Python browser should start with a real run.

## Still different or missing (honest list)
1. Nothing in the C++ shell has ever run in a real CEF process. Windows-only files (`platform_win.cc`, `main_win.cc`) were not compiled here (Linux sandbox).
2. The Python browser was NOT re-run offscreen in this round: no screenshot-by-screenshot comparison of every Python dialog and sub-page was made. The comparison is by feature list and source.
3. Windows 10/11 never lets a program set the default browser silently: SPS Browser registers itself and opens the Default apps page; the user must confirm. (Same for Python.)
4. Android "Open with": `content://` loading and PDF page images depend on the WebView settings of `MainActivity`; not run on a device.
5. Visual polish: the new pages (default browser, profiles, Quick panel, Easy access, install-as-app) were designed and screenshot-checked; the older pages (settings, extensions, tools, task manager, new tab) were only checked for errors, not redesigned.
6. Prices are read from page product data (JSON-LD/meta); shops without it are reported as "no price found".
7. Content-setting types for the 29 per-site keys come from the CEF API; whether each really changes behaviour in the shipped CEF version is unverified.
