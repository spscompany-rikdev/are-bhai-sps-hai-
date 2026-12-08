# Zero-day plan - what is possible, honestly

A **zero-day** is a flaw that attackers use before anyone has a fix. A fix that does not exist yet cannot be installed automatically - by us, by Chrome, by anyone. What we CAN do is react fast and reduce the damage.

## What runs automatically (free)
| Layer | What it does | Speed |
|---|---|---|
| `threat-watch.yml` | Every 3 hours asks CISA's list of vulnerabilities **exploited in the wild** whether a Chromium / V8 / CEF entry is new. If so: opens an Issue (once per CVE) and starts the CEF auto-update immediately. | hours |
| `cef-update.yml` | Runs daily and on demand: looks for a newer stable CEF (= newer Chromium security fixes), builds on every platform, runs the tests, releases. If a build or test fails nothing is released and an Issue is opened. | when CEF publishes the build |
| Browser updater | Checks for releases every 3 hours and downloads quietly; the update notice must carry a valid Ed25519 signature (verified in the Rust core). | hours |
| Browser block lists | Phishing / malware lists refresh about every 3 days. | days |
| Sandbox | Chromium process sandbox plus the SPS layers (Windows Job Object, bubblewrap + seccomp on Linux, Seatbelt on macOS), permission prompts and lockdown mode limit what a hijacked page can do. | always |

## The real limit
SPS Browser uses **CEF**, which ships Chromium **after** Google Chrome. When Chrome fixes a zero-day on Monday, the matching CEF build may appear days to weeks later. Until then SPS has the hole while Chrome does not. No script can close that gap; only a newer CEF build can, and the CEF project decides the schedule.

## What you can do the day a real zero-day is announced
1. Read the Issue the watcher opened (it names the CVE and our engine version).
2. If CEF has a fixed build, `cef-update` is already building it (run it by hand with "force" if it is not).
3. If CEF has NOT: tell users (website banner, README note), and consider a temporary mitigation shipped as a normal release: for V8 flaws start the engine with `--js-flags=--jitless` (slower pages, removes most JIT bugs), turn on **Lockdown mode** (Settings > Emergency lockdown) to disable JavaScript except for a whitelist, or raise site isolation. These are manual decisions - they hurt speed and compatibility.
4. Keep the signed update channel ready: a mandatory update notice reaches every browser within hours.

## What we do not promise
No guarantee of a patch time, no automatic invention of fixes, no protection from a zero-day on a page you open before the fix exists. Browsers from big vendors patch faster; if you are a likely target, use one of them.
