# What's new in SPS Browser v40

## Trust Center - banking and payment safety (latest)
* **Fake-bank detection:** about 100 well-known banks, payment apps and brands. Main-page visits to look-alike addresses (swapped letters, `hdfcbank-login.com`, `hdfcbank.com.evil.xyz`, international look-alike letters, `@` tricks) are blocked with a warning page.
* **Bank-site chip in the status bar:** green "checks passed", amber "be careful" or red "possible fake site", with the real registered name.
* **Menu -> Trust Center:** this page's check, protection score, one-click banking-safe settings, engine version, update status, banking checklist.
* New `TRUST.md` (what is verifiable, what is not), SBOM attached to every release, plus tests for all of it.

## Fixes and a real update system (latest)
* **Print - Selected area no longer freezes.** The drag box on the page is now light (the old one used a huge shadow that froze some graphics drivers), the picture is taken in three safe ways, and any error is shown as a short note instead of closing the browser.
* **Automatic updates, nothing to click.** The release workflow now signs the update notice and attaches it to every GitHub release (`SPS_UPDATE.txt`). The browser checks it 10 seconds after start and every 3 hours (the Google Sites page stays as a backup source), downloads the installer quietly, verifies size, SHA-256 and the Ed25519 signature, and shows the update window next start. If one source is down the other is used; a failed check is silent.
* **Installer removes the old version first, every time.** It stops running SPS Browser processes, runs the old uninstaller (your data is kept), also finds old copies registered under another key (per-user / 32-bit), and removes a leftover program folder before installing.
* **SPS Lab grew to 94 tools** (Menu -> SPS Lab, Ctrl+Alt+L): cookies and storage viewer, word frequency, readability score, page weight, load timing, JSON-LD viewer, highlight a word, color-blind views, high contrast, keyboard-focus outline, copy selection as quote, save page text; and utilities: password strength test, JWT decoder, CSV/JSON converters, number bases, Roman numerals, Morse, ROT13, slug maker, date difference, age, tip split, GST and loan EMI calculators, dice/coin/random, decision picker, file checksum checker, timer and stopwatch.
* **Existing tools are smarter:** Page X-Ray also flags fingerprinting hints; All links shows inside/outside counts; JSON formatter shows the exact error position, sorted keys and minified form; password generator has `nosym` / `noamb` options; every tool window has Paste and Clear; Enter in the search box runs the first match; Change Radar ignores lines that only changed in numbers (counters, clocks) and has a "my pages" list with Forget.

## SPS Lab - first 54 tools (Menu -> SPS Lab, or Ctrl+Alt+L)
* **Page X-Ray** (new idea): one click shows who the page really talks to - other sites, known trackers, hidden frames, 1x1 tracking pixels, forms that send your typing to another site - with a 0-100 privacy score. Works from inside the page, nothing is sent anywhere.
* **Change Radar** (new idea): press *Remember this page*, come back later, press *What changed?* and see the new and removed lines. Saved only on your computer.
* **32 page tools**: all links / images / e-mails & phones, word count, headings outline, page colors, fonts, meta tags, accessibility check, copy page text / Markdown / table as CSV, unlock copy & right-click, focus paragraph, reading ruler, auto-scroll, dyslexia-friendly text, bigger text, narrow column, warm night filter, invert, grayscale, remove sticky banners, hide images, stop animations & autoplay, mute all media, outline elements, edit page, show passwords, highlight links.
* **20 utilities**: password and passphrase generator, hash calculator, Base64, URL encode/decode/inspector, tracking-link cleaner, JSON formatter, time converter, text case, sort & de-duplicate, UUID, color converter, regex tester, text compare, text statistics, percent and unit calculators.
* Everything runs on your computer; the Lab makes no network request.

## Trust & transparency (latest)
* **Window can be resized to any size** - the minimum is now 640x480 (it was 1200x800, too big for many laptops). The toolbar folds away the least-used buttons when narrow; the address bar and the menu (⋮) always stay.
* **Engine version shown** - Menu → About → Engine shows the exact Qt WebEngine / Chromium version. "Copy version" includes it.
* **Update check can be switched off** - Settings → *Check for browser updates automatically* (or `SPS_DISABLE_UPDATER=1`).
* **New `PRIVACY_POLICY.md`** in plain English: every connection the browser makes by itself, what is sent, how to turn it off. A test fails if the code uses a host that is not listed.
* **New `SECURITY.md`** (update policy, honest note that Qt's Chromium lags Chrome) and **`docs/THREAT_MODEL.md`** (what is protected, what leaves the browser and when).
* **Fixed false claims** - the About box and Privacy Guide said "no data sent to any server"; now they say exactly what is contacted.
* **Privacy fix** - the new-tab page no longer asks Google's icon service for site icons; icons come from the site itself.
* **Reader mode fixed** - works inside the page (the old external service no longer exists).


## Desktop
* **Chrome-style tab bar** - the tabs now sit at the very top of the window, to the left of the minimise / maximise / close buttons. Tabs are round (pill shaped). Drag the empty space to move the window; double-click it to maximise.
* **Round address bar** - the search / address bar in the toolbar is now round.
* **Search suggestions everywhere** - both the toolbar address bar and the New Tab search box show real options while you type (what you typed, your bookmarks, your history, search suggestions). The suggestion card under the address bar is solid and sharp, rows light up under the mouse, and it closes when you move the window or switch to another program. The New Tab box can only read your history inside the browser's own page - websites cannot.
* **Site controls button (🎚️)** - next to the lock icon. For the website you are on, switch each permission on or off: camera, microphone, location, notifications, screen sharing, clipboard, pop-ups, sound, JavaScript, images and more. Everything starts as "Ask first" - a website can do nothing until you allow it. "Block all" and "Reset" are one click. Some device features (USB, Bluetooth, Serial, HID, MIDI, motion sensors) are not offered by the browser engine at all, so they are always blocked.
* **Menu (⋮) button animation** - when you open the menu, the three dots spin half a turn and turn into the SPS Browser logo; they turn back when the menu closes.
* **Menu (⋮) drops down properly** - it now hangs right under the button, slides and fades in, and a long menu scrolls (mouse wheel or scroll bar) inside its own box instead of jumping to the top of the screen. The sub-menus (More Features, Help & About, Files & Media) scroll and stay fully on the screen too, and so does every other long menu of the browser.
* **Safer saved passwords** -
  * When you log in on a website, a small **"Save password?" card drops down under the toolbar** (top right): Save / Not now / Never for this site. You can peek at the password with 👁 before saving. Private tabs never save or fill.
  * In the Password Manager there is now **🔒 Set password**. Press it, the browser sends a **6-digit code as a normal Windows notification**, you type the code, then choose your password. After that, the Password Manager and auto-fill stay closed until you enter it (once each time you start the browser). Five wrong tries make you wait 30 seconds.
  * **Forgot password?** (on the lock screen): the browser sends a new code as a notification; with the right code the lock is switched off and you can choose a new password. **Your saved passwords are not lost.**
  * Works on **Windows, macOS and Linux**: the code appears as that system's own notification (Windows toast, macOS Notification Centre, Linux desktop notification - on Linux the `notify-send` tool, part of libnotify, is used if the tray cannot show it). If notifications are off, no code is shown and nothing is unlocked.
  * On macOS/Linux the saved-password key is protected by file permissions (only your user can read it), which is weaker than Windows' own account protection - the new password lock adds a second door there too.
  * Codes work once, last 5 minutes, and allow 5 tries.
  * Please note: your saved passwords are always encrypted with a key tied to your Windows account. The lock is an extra door. Because the "forgot" code arrives on the same computer, it keeps out people who are not at your computer, but not someone sitting at it while you are logged in - lock your Windows (Win + L) when you leave.
* **Password Checkup (🛡️)** - menu ⋮ → "Password Checkup…" or the 🛡️ Checkup button in the Password Manager. Press **Check now**: it finds saved passwords that are **leaked** in known data breaches, **reused** on several sites, or **weak**, and a "Change…" button opens the site. Nothing is checked until you press the button. For the leak check only the first 5 characters of a scrambled fingerprint of each password are sent to the Have I Been Pwned service - never the password. Without internet, reused and weak passwords are still checked.
* **Chrome extensions** - installed extensions show with their real logo in the toolbar. Several can be installed one after another.
* **Easy-access video panel** - roomy window with compact buttons: play / pause, previous / next, ±10 s, volume, all speeds (0.5× - 2×), Loop, PiP and Full screen are all visible at once, nothing is cut off, even on YouTube with long titles.
* **No more error box on exit**, no more mouse-flicker restart loop, and "Restart now" after removing an extension always works.
* A tab that crashed and is reloaded automatically can no longer take the whole browser down if you close it at the same moment.

## Also in this release
* Google sign-in window, safer updater, guest mode fix, lighter monitors (see `README.md`).

## Not in this release yet
* Android: installing several add-ons / user scripts one after another, and a final check of the Android easy panel.

## Honest notes
* All of this was tested automatically on Linux. It has not been tested on every Windows PC yet - if the tab bar misbehaves on yours, start the browser with the setting `SPS_NATIVE_FRAME=1` to get the normal window frame back, and tell us.
