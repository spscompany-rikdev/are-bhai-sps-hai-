# SPS Browser - Security & Update Policy

*Plain English. Maintained by one person (GitHub: `spscompany-rikdev`). Where this file makes a promise, it is a promise a single maintainer can keep - nothing more.*

## 1. What engine is inside, and how do I see its version?

SPS Browser is built on **Qt WebEngine**, which embeds **Chromium**. The exact versions are not written in a document that can go stale: the browser reads them from the running engine and shows them in **Menu → About → Engine**. The **Copy version** button there includes the same line, so you can paste it into a bug report.

The versions we build with are pinned in `requirements-build.txt` (PyQt6, PyQt6-Qt6, PyQt6-WebEngine, PyQt6-WebEngine-Qt6). Each release's notes name the pinned versions.

**Honest limits.** Qt WebEngine's Chromium is *not* the same as the Chrome you get from Google:

- It is an older Chromium branch that the Qt project ships in each Qt release and patches with security backports. It usually **lags desktop Chrome**, sometimes by several major versions.
- A fix reaches SPS Browser only after (1) Qt ships it, (2) PyQt publishes wheels using it, and (3) we rebuild and release. We do not control steps 1 and 2.
- If you need the fastest possible Chromium patching (e.g. you are a likely target of attackers), a browser made by a large vendor is the better choice. We would rather say that than hide it.

## 2. How updates reach you

1. The maintainer publishes a new installer on **GitHub Releases** (built by the public GitHub Actions workflow).
2. The release workflow signs a short announcement (version, installer address, SHA-256) with a private **Ed25519** key and attaches it to the release as `SPS_UPDATE.txt` (the same notice can also be posted on the project's Google Sites update page as a backup source).
3. Your browser checks that page **about every 3 hours** (first check about 10 seconds after start). It sends an ordinary HTTPS request with no identifier.
4. The browser only accepts an announcement if **all** of these are true: the address is `https`; the Ed25519 signature matches the public key built into the browser (`src/sps_updater.py`); the version is **newer** than yours; after download, the installer's **SHA-256** matches the signed value.
5. When an update is ready, the browser shows an update window on the next start. Updates are not silent: you see them.

What this protects against: a hacked or edited update page cannot push a file (no private key, no valid signature); a swapped download is rejected (hash mismatch); a downgrade is rejected.

What it does **not** protect against: theft of the signing key (we keep it offline, outside the repo; if it is ever lost or leaked, we must ship a new installer by hand with a new key and say so publicly); a compromised maintainer machine; both update sources going offline (you would then get no notice - you can always check the Releases page by hand).

**Turn it off:** Settings → *Check for browser updates automatically*, or set the environment variable `SPS_DISABLE_UPDATER=1`. Then you update by hand from Releases (checksums are in `SHA256SUMS.txt`).

## 3. How fast do security fixes ship?

We do **not** publish a fixed number of days, because one person cannot guarantee it. What we do:

- Security problems reported to us are acknowledged, and a fix for problems in **our own code** is prioritised over new features.
- For engine (Chromium) problems, we release a new build **when a patched Qt/PyQt version is available to us**. Release notes say which engine versions are inside.
- Only the **newest release** is supported. Older versions get no fixes - please update.

Targets the maintainer intends to aim for (a goal, not a guarantee): acknowledge a private report within **7 days**; ship a fix for a confirmed high-severity bug in our own code in the next release.

- A daily automated job (`AUTO_PATCH.md`) moves pinned libraries - including the Qt / Chromium engine - to the newest *patch* version inside the same minor release, runs the tests, and releases only if they pass. It cannot fix bugs in our own code and never jumps to a new Qt minor by itself.

## 4. Reporting a vulnerability

Use **Security → Report a vulnerability** on the GitHub repository (private). Please do not open a public issue for a security bug before it is fixed. We will credit you in the release notes if you want.

## 5. Verifying a download

- Check the installer's SHA-256 against `SHA256SUMS.txt` on the release page.
- Releases are built from the public repository by the public workflow; there are no hand-built binaries.
- The installer is not yet code-signed (a signing application is pending), so Windows SmartScreen may warn on a new file. This is a reputation warning, not a malware verdict; the checksum is how you confirm the file is the one we published.

## 6. Related documents

- `PRIVACY_POLICY.md` - every connection the browser makes and how to turn it off
- `docs/THREAT_MODEL.md` - what we defend against, and what we do not
- `UPDATE_PAGE_FORMAT.md` - the signed update notice format
