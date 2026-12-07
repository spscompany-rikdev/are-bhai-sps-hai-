# Trust - how SPS Browser earns it (and where it does not yet)

Trust is not a claim. It is something you can check. This page lists what you can verify yourself, what SPS does to protect banking and payments, and what it cannot promise.

## Can I use SPS for banking?
Yes, with the protections below, for ordinary use. SPS uses the same open-source Chromium engine family as Chrome, with its process sandbox on. Three honest differences:

* **Engine patch speed.** Chrome gets Chromium security fixes first; SPS gets them when Qt publishes them (see `SECURITY.md`). A daily and an emergency auto-patch job closes the gap as fast as Qt allows, but it cannot be faster than Qt.
* **One maintainer, not yet independently audited.** The code is open so anyone can audit it; nobody has formally yet.
* **Installer not yet code-signed** (application pending), so Windows may show an "unknown publisher" warning. Check the SHA-256.

For very large transfers, or if you may be a target of attackers, use your bank's official app or a vendor-supported browser as well.

## What SPS does for banking and payments (built in, local, no network)
| Protection | What it does |
|---|---|
| **Fake-bank detection** | ~100 well-known banks, payment apps and big brands (India, US, UK, EU, Asia). The browser blocks main-page visits to look-alike addresses: swapped letters (`paypa1.com`), brand tricks (`hdfcbank-login.com`, `hdfcbank.com.evil.xyz`), international look-alike letters (punycode), `@` tricks. A warning page explains why. |
| **Bank-site chip** | On a bank or payment site the status bar shows a green "checks passed" chip, an amber "be careful" or a red "possible fake site" chip, with the real registered name. |
| **Trust Center** (Menu -> Trust Center) | This page's check, your protection score, one click to apply the banking-safe settings (HTTPS-only, no insecure content, tracker/cookie/fingerprint protection, download scanning, auto-update ...), engine version, update status, and a banking checklist. |
| **HTTPS-only option, certificate errors blocked** | A bad certificate is rejected unless you add an exception yourself. |
| **Private tab** | One button to open banking in a tab that keeps no cookies, history or saved logins. |
| **Passwords** | Local encrypted store, optional master password, breach check that sends only 5 characters of a hash. |

## What you can verify yourself
* **Source code:** the whole browser, the build and the update system are public (GPL-3.0).
* **Releases are built by a public workflow** (no hand-built binaries) with build-provenance attestation and `SHA256SUMS.txt`.
* **SBOM:** every release carries `SBOM_v<version>.cdx.json` listing every library and version inside.
* **Every connection the browser makes** is listed in `PRIVACY_POLICY.md`, and a test fails if the code uses a host that is not listed.
* **Updates are signed** (Ed25519) and checked (SHA-256) before they run; details in `SECURITY.md`.
* **Engine version** is shown in Menu -> About and in the Trust Center.
* **Threat model:** `docs/THREAT_MODEL.md`, `docs/ZERO_DAY_PLAN.md`.

## What would raise trust further (help wanted)
1. An independent security review or audit (a university group, a bug-bounty platform, a volunteer reviewer).
2. A code-signing certificate (SignPath Foundation application pending).
3. More maintainers, so fixes do not depend on one person.
4. A public bug-bounty / responsible-disclosure acknowledgment list.
5. Reproducible builds (so anyone can rebuild a release and get the same bytes).

## What SPS will never claim
That it is "unhackable", "100% safe", or "safer than Chrome". No browser is. We say what is checked, show how, and list what is not covered.
