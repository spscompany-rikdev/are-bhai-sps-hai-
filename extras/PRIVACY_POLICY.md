# SPS Browser - Privacy Policy (plain English)

*Applies to SPS Browser (Windows, Linux, macOS, Android), SPS VPN and the SPS Shield extension.*

## The short version

- **No accounts. No analytics. No telemetry.** The project runs **no server that receives your data**, so there is nothing for us to sell, lose or hand over.
- Your passwords, history, bookmarks, notes and settings stay **on your own computer**.
- The browser does make a few network requests that are **not** websites you opened. All of them are listed below, with what is sent and how to switch them off. If a request is not on this list, it is a bug - please report it.
- When you visit a website, that website (and your internet provider, and your VPN or proxy if you use one) can see your visit. That is how the internet works; no browser can change it.

## Every connection the browser makes by itself

| When | Who is contacted | What is sent | Switch it off |
|---|---|---|---|
| You type in the address bar and **Search suggestions** is on | Your search engine's suggestion service: `suggestqueries.google.com`, `duckduckgo.com` or `api.bing.com` (the engine you picked) | The text you typed, so it can suggest completions | Settings → turn off **Search suggestions** |
| In the background, about every 3 days | Public block-list hosts: `easylist.to`, `ublockorigin.github.io`, `urlhaus.abuse.ch`, `phishing.army`, `raw.githubusercontent.com` | An ordinary download request (the host sees your IP address) | Settings → turn off **Update filter lists automatically** |
| In the background, about every 3 hours | `github.com` (the signed update notice `SPS_UPDATE.txt` of the latest release), `sites.google.com` (the SPS update page), and later the installer address inside the signed notice (GitHub Releases) | An ordinary request. No identifier, no list of what you do | Settings → turn off **Check for browser updates automatically** (you can still update by hand) |
| You press **Check now** in Password Checkup, or open Safety Check | `api.pwnedpasswords.com` (Have I Been Pwned) | Only the **first 5 characters** of each password's SHA-1 fingerprint. Your passwords never leave your computer. The service cannot tell which password you have | Runs only when you press the button |
| You switch on the VPN and a helper program is missing | `github.com`, `api.github.com`, `download.wireguard.com`, `www.torproject.org` | An ordinary download request for the helper program | Runs only when you use the VPN |
| You choose to download an optional local AI model | The model host shown in the download window | An ordinary download request | Runs only when you ask |
| You ask the built-in AI to search the web or read a page | Search pages such as `html.duckduckgo.com`, `www.bing.com`, `en.wikipedia.org`, or the page you asked about | The search words or the address you asked for | Runs only when you use that AI tool |
| You add an extension from a web address | The address you typed | An ordinary download request | Runs only when you add it |
| You open the AI hub, translate or search buttons | The service you choose (ChatGPT, Gemini, Claude, Meta AI, Perplexity, Grok, Google Translate, search engines) | What you type there, handled under **that service's** privacy policy | Runs only when you open them |
| You use **Secure DNS** (off by default) | The DNS-over-HTTPS resolver you pick: `cloudflare-dns.com` (default), `dns.google`, `dns.quad9.net`, `doh.opendns.com`, `dns.adguard.com` | The names of the sites you visit (that is what a DNS resolver does) | Settings → Secure DNS off |
| You use **Show page as QR code** | `api.qrserver.com` (a third-party QR service) | **The address of the current page** | Runs only when you use that command; do not use it on private addresses |
| You ask the built-in AI to create an image | `image.pollinations.ai` (only after you allow internet for the AI) | Your image description | Runs only when you ask and allow it |
| You open a page through **Translate** | `translate.goog` / `www.translatetheweb.com` (Google / Microsoft translation) | The page address | Runs only when you press Translate |
| The new-tab page shows an icon for a site | The site itself (`https://<site>/favicon.ico`) - **not** a third-party icon service | A normal request to a site you already visited | Settings → turn off **New tab history** and **New tab bookmarks** |

## What stays on your computer

- **Trust Center** (fake-bank detection, banking checks, settings audit) is built into the browser and runs on your computer with no network request; the list of well-known bank domains is inside the program.
- **SPS Lab tools** (Page X-Ray, Change Radar, generators, converters) run entirely on your computer and make no network requests. Change Radar keeps page text you chose to remember in `change_radar.json` in your profile folder; delete the file to erase it.
- **Passwords** are stored encrypted. On Windows the key belongs to your Windows account. On macOS and Linux the key is a private file only your user can read. You can add a master password with a one-time code for the password manager.
- **History, bookmarks, notes, cookies, settings, downloads list** are plain files in your profile folder. Private (incognito) tabs are never written to disk.
- **Crash and update logs** (`error_log.txt`, `update_log.txt`) are written to your computer only. Nothing sends them anywhere; if you report a bug you may choose to attach one.

## Who can see what

- **You visit a website:** that website. Your internet provider sees the site's name unless you use Secure DNS (the browser has a setting for it) and a VPN.
- **You use SPS VPN:** the WireGuard, SOCKS5, HTTP server or Tor network **you** chose can see your traffic. SPS VPN has no servers of its own. Use only servers you trust.
- **You use an AI service in the AI hub:** that company, under its own policy.
- **We, the project:** nothing. We have no server that receives your data.

## SPS Shield extension

- Settings (switches, paused sites, dark-mode sites) are kept only in your own browser (`chrome.storage`).
- SPS Shield makes no network requests of its own. It only blocks or edits requests your browser already makes.
- Area print takes a picture of the visible tab only when you press it; the picture stays on your computer.
- Permissions: `declarativeNetRequest` (block trackers), `storage` (settings), `scripting` + `activeTab` (tools you start), `alarms` + `tabs` (memory saver), `privacy` (WebRTC and cookie hardening).

## Children

SPS Browser does not ask for any personal information and has no accounts, so it collects nothing about anyone, including children.

## Changes to this policy

This file is part of the source code. Every change is visible in the project's history on GitHub. A test in the project fails if the code starts using a new server that is not listed in the table above.

## Contact

Open an Issue on the project's GitHub page (public), or use *Report a vulnerability* in the *Security* tab for security problems (private).
