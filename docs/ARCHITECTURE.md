# Architecture

```
SPS Browser.exe (CEF bootstrap, Chromium sandbox on) -> sps_browser.dll
  C++  App (cef_app) ── Shell ──┬─ chrome view  ← ui/chrome.html (tabs, address bar, buttons)
                                ├─ side panel   ← ui/panel.html  (Trust, Lab, AI, Automate, History, Bookmarks, Settings)
                                └─ tab views    ← one CefBrowserView per tab (web pages, ui/newtab.html)
  Bridge:  window.cefQuery (JSON) ⇄ Shell::OnQuery        — only the two ui/ browsers (checked by browser identity) may use it
  Rust  libsps_safety.a  via C ABI (cpp/sps_safety.h): page_check, download_check, audit, update verify
  Python (optional, off by default): sps_agent.exe on 127.0.0.1:<random> + secret token; DevTools protocol port only when enabled
```
Safety flow: every top-level navigation passes `OnBeforeBrowse` → Rust `page_check` → on "high" the request is cancelled before it leaves the PC and a warning page is shown (`pages.cc`). Downloads pass `OnBeforeDownload` → Rust file-name rules.

Why the UI is HTML: CEF itself only provides the web view, windows and (basic) native widgets. Modern rounded tabs, dark mode, animations and icons are drawn by `ui/` — our own design — so it looks the same on every Windows version and can be restyled with CSS only.

Windows 11 touches (`cpp/platform_win.cc`): rounded window corners, caption colour = toolbar colour, dark title bar when Windows is dark.
