# SPS Browser threat model - what is protected, what leaves the browser, and when

*Written for ordinary users and reviewers, in plain English. Companion to `PRIVACY_POLICY.md` (the exact list of connections) and `SECURITY.md` (updates and patching).*

## The one-paragraph version

SPS Browser is a Chromium-based browser (via CEF, the Chromium Embedded Framework) with extra privacy tools built in. It has **no accounts and no server of ours**, so we never receive your browsing data. It defends you against **trackers, ads, phishing/malware sites, weak or reused passwords, and sites asking for more permissions than they need**. It does **not** make you anonymous, does not hide you from the sites you visit, and does not protect you from malware already on your computer.

## 1. What we are protecting

| Asset | Where it lives |
|---|---|
| Saved passwords | Encrypted file in your profile folder (Windows: key tied to your Windows account; macOS/Linux: private key file readable only by you; optional master password + one-time code) |
| Browsing history, bookmarks, notes, downloads list, settings | Plain files in your profile folder; private tabs are not written to disk |
| What you do on the web | Visible to the sites you visit (see 3) |
| The integrity of the browser itself | The installer you download and the updates that follow |

## 2. Who we worry about (and who we do not)

**In scope**
- **Trackers and ad networks** following you across sites - addressed by the built-in blocker and filter lists.
- **Malicious or phishing websites** - addressed by block lists (URLhaus, Phishing Army) and the engine's sandbox.
- **Websites asking for camera, microphone, location, notifications** - addressed by the per-site permission panel (you decide per site; you can see and revoke them).
- **Password reuse / leaked passwords** - addressed by Password Checkup (see 4 for what leaves your computer).
- **A tampered update** - addressed by the signed-update design (see 5).
- **Someone with brief access to your unlocked browser window** - partly addressed by the optional master password.

**Out of scope - we cannot protect you from**
- **Malware or a keylogger already on your computer.** If your operating system is compromised, your passwords are too.
- **Someone who can use your logged-in Windows account** (the Windows-bound key opens for them).
- **The sites you visit**, your **internet provider**, or the **VPN/proxy you choose** seeing your traffic. A VPN moves trust from your ISP to the VPN operator; SPS VPN has no servers of its own.
- **Browser fingerprinting by determined sites.** We reduce some tracking, not all.
- **Engine bugs not yet patched.** Our Chromium comes from CEF, which follows Chrome's stable releases but still lags desktop Chrome by days to weeks (see `SECURITY.md` and `docs/ZERO_DAY_PLAN.md`).
- **A state-level attacker.** This is a solo-maintained project; use a hardened, vendor-supported browser if that is your risk.

## 3. What leaves the browser, and when

Short answer: **requests you make by browsing, plus a small, listed set of background requests.** Nothing goes to us.

| Kind | When | Who sees it | Can you stop it? |
|---|---|---|---|
| Web pages you open | Every visit | The site, your ISP, your VPN/proxy if any | Use Secure DNS + VPN to reduce what the ISP sees |
| Search suggestions | While you type in the address bar | The search engine you chose | Yes - Settings |
| Block-list downloads | About every 3 days | List hosts see your IP | Yes - Settings |
| Update check | About every 3 hours | GitHub (release notice) and the update page host (Google Sites) see your IP | Yes - Settings |
| Password Checkup | Only when you press the button | Have I Been Pwned gets 5 characters of a hash | Do not press it |
| VPN helper download | Only if you use the VPN and a helper is missing | GitHub / WireGuard / Tor project | Do not use it |
| AI tools | Only when you use them | The AI service you picked, under its own policy | Do not use them |

Anything not in `PRIVACY_POLICY.md` is a bug. The project test suite fails if the code contacts a host that is not listed there.

We found and fixed two of our own mistakes while writing this: the About text once said "no data sent to any server" (untrue - the table above exists), and the new-tab page used a third-party icon service that revealed visited sites. Icons are now fetched from the site itself.

## 4. How the password breach check works

1. Your password is turned into a SHA-1 fingerprint on your computer.
2. Only the **first 5 characters** of that fingerprint are sent to `api.pwnedpasswords.com`.
3. The service returns every known leaked fingerprint beginning with those 5 characters (hundreds).
4. Your browser compares the rest locally.

The service never learns your password or which of the returned entries was yours (k-anonymity). It does learn that *someone* at your IP address ran a check.

## 5. How you can trust updates

See `SECURITY.md` for the full flow. The key points for the threat model:

- **Trust anchor:** the public key built into the Rust security core (`rust/sps_safety/data/update_pubkey.txt`, checked in `rust/sps_safety/src/update.rs`). Whoever holds the matching private key can ship code to every user who has updates on.
- **Single point of failure:** that private key. It lives offline and outside the repository. Compromise would be serious; the recovery plan is a hand-shipped installer with a new key, announced publicly.
- **Transport:** the update page is only an *announcement*. Hosting it on Google Sites does not give Google or an attacker the power to push files, because every announcement must carry a valid signature.
- **Weakness:** if the page disappears or is blocked, users silently stop learning about updates.

## 6. The per-site permission panel

For each website you can allow, block or ask for camera, microphone, location, notifications and similar powers. The default is to **ask**, decisions are stored per site on your computer, and you can review or revoke them at any time. This limits the damage a single site can do even if you visit it by mistake.

## 7. What we are still working on

- Code signing of the Windows installer (application pending; until then, check the SHA-256).
- Faster Chromium patching is limited by how quickly CEF publishes a build for each Chrome stable release (`cef-update.yml` checks daily).
- More maintainers: one person is a bus-factor risk for both fixes and the update key.

## 8. Found something wrong in this document?

Open an issue, or use the private *Report a vulnerability* form for security problems. Corrections to this threat model are welcome.
