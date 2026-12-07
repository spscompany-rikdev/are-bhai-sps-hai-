# What Chrome, Edge and Brave have that SPS Browser does not (checked November 2026)

Sources: the feature pages of Google (blog.google, Jan 2026), Microsoft (explore.microsoft.com/edge, betanews "Edge explained" Nov 2026) and Brave (brave.com/features, support.brave.app, Brave Origin news June 2026), compared with the SPS sources (palette, menus, settings catalog, C++ commands, Python browser). "Missing" means no trace in the SPS code; the check is by search of the sources, not by running both browsers.

## A. Cannot be done in this browser engine (CEF) or needs the vendor's servers
| Feature | Who has it | Why SPS cannot just add it |
|---|---|---|
| Sign in with a Google / Microsoft account, sync of passwords, history, tabs and bookmarks through that account | Chrome, Edge | Needs the vendors' sync servers and API keys. SPS has encrypted folder sync (cloud drive / USB) instead. |
| Gemini in Chrome (side panel, auto browse, Personal Intelligence, Nano Banana image edits) | Chrome (US, partly paid) | Google service. SPS has its own AI assistant with page tools and a sandbox. |
| Copilot, Copilot Vision, Copilot connectors, AI Theme Generator | Edge | Microsoft service. |
| Web push notifications from sites (when the site is closed) | Chrome, Edge, Brave | Google/Apple push servers are not available to CEF apps. Notifications while a tab is open work. |
| Cast to TV / Chromecast | Chrome, Edge | Media router is not part of CEF. |
| Live Caption (on-device subtitles) | Chrome, Edge | Google on-device model, not in CEF. |
| Protected video (Netflix etc.) | all three | Widevine is closed; SPS now reuses the one Chrome/Edge/Brave leave on the computer (untested). |
| Passkeys that sync between devices | Chrome, Edge | Needs the account and the OS credential manager. Passkeys through the operating system may work; not verified. |
| Native messaging and full Chrome extension APIs for background workers | Chrome, Edge, Brave | See B1: SPS has its own extension system. |

## B. Missing and possible to build
| # | Feature | Who has it | Notes |
|---|---|---|---|
| B1 | Full Chrome extension support (Manifest V3: chrome.* APIs, service workers, popups, side panels) so that any Web Store extension works (Bitwarden, uBlock Origin Lite, Dark Reader ...) | Chrome, Edge, Brave | SPS installs store extensions but runs them as scripts and styles on pages (content scripts, user scripts). Extensions that need a background worker or popup will not work. This is the biggest practical gap. |
| B2 | AI agent that clicks and types on web pages for you ("auto browse") | Chrome (preview), Edge | SPS AI can read pages, search, and use the sandbox folder, but does not control pages. |
| B3 | Scareware blocker (detects fake virus / support-scam full-screen pages) | Edge | SPS has phishing and malware lists and fullscreen settings; no scam-page detector. |
| B4 | Game mode / PC gaming boost (cuts browser resources while a game runs) | Edge | Memory saver and energy saver exist; no game detection. |
| B5 | Collections (save pieces of pages) and Drop (send files between your devices) | Edge | SPS has notes, reading list and send-tab by QR. |
| B6 | Edge Search Bar (desktop search box outside the browser) | Edge | Not built. |
| B7 | PDF: summarize, built-in editing beyond drawing, highlights saved in the file | Edge, Chrome | SPS uses the engine viewer with ink; summaries could come from the AI panel. |
| B8 | Brave Rewards / BAT, Brave Wallet and Web3 domains, IPFS | Brave | Not built. Also not wanted by many users (Brave itself now sells "Origin" without them). |
| B9 | Brave Talk (video calls in the browser) | Brave | Service of Brave. |
| B10 | Playlist (queue of videos and music) | Brave (iOS only now) | Media hub exists, no queue. |
| B11 | Email aliases (hide-my-email) | Brave | Needs a mail relay service. |
| B12 | Wayback Machine "page is gone" banner | Brave | Easy to add with the archive.org availability API. |
| B13 | Media keys (play / pause / next on the keyboard) | all three | Just switched on in this version (`HardwareMediaKeyHandling`); untested. |
| B14 | Tor window in one click | Brave | The Tor helper exists with the VPN; no "New private window with Tor" entry verified. |
| B15 | One-click "scan a page for AI tab organising" and natural-language history search | Chrome, Edge | SPS has tab organizer and history search by text. |

## C. Present in SPS but different or smaller (not gaps, but worth knowing)
- Vertical tabs, split view, workspaces, tab groups, reading mode, read aloud, screenshot, picture-in-picture, password manager with breach check, VPN, ad / tracker blocker, shopping helper, themes: all exist.
- Protection quality vs Brave Shields: SPS uses ABP/uBO rule engine, fingerprint protection and per-site switches; Brave's "farbling" and debouncing (skip tracker redirects) are only partly matched.

## D. Where SPS goes beyond them
Sandboxed AI agent with confirmation prompts, lockdown mode with emergency switches, per-site permission bar with "Allow once", tools pack (30+ bulk tab actions), SPS Lab (94 page and text tools), encrypted folder sync without any server, no accounts and no analytics.

## Update (after the gap work)
Done, free of cost: scareware blocker (`block_scareware`), game mode (Windows full-screen game freezes background tabs), IPFS / IPNS addresses (public gateway), video call (Jitsi Meet, no account), Wayback Machine copy, save selection to notes (collections), media keys, AI page tools (scroll, click by text, fill a field; each asks first, never passwords or card fields, never on bank pages), Threat watch, Banking shield, automatic update install, installation repair.
Still open: full Chrome extension API (MV3), Brave Rewards / Wallet, Brave Talk (replaced by Jitsi), email aliases (needs a mail service), Cast, web push, Live Caption (engine limits), Edge Drop and Edge Search Bar, Playlist, one-click Tor window.
