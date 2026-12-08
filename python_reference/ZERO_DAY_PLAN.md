# Zero-day plan - what is possible, honestly

A **zero-day** is a flaw that attackers use before anyone has a fix. A fix that does not exist yet cannot be installed automatically - by us, by Chrome, by anyone. What we CAN do is react fast and reduce the damage.

## What runs automatically (free)
| Layer | What it does | Speed |
|---|---|---|
| `threat-watch.yml` | Every 3 hours asks CISA's list of vulnerabilities **exploited in the wild** whether a Chromium / V8 / Qt entry is new. If so: opens an Issue (once per CVE) and starts the auto-patch immediately. | hours |
| `auto-patch.yml` | Runs daily and on demand: moves Qt/Chromium libraries to the newest safe patch version, tests, builds, installs-tests, releases. | when Qt publishes the fix |
| Browser updater | Checks for releases every 3 hours and downloads quietly; shows the update window on next start. | hours |
| Browser block lists | Phishing / malware lists refresh about every 3 days. | days |
| Sandbox | Chromium process sandbox, Windows Job Object, permission prompts limit what a hijacked page can do. | always |

## The real limit
SPS Browser uses **Qt WebEngine**, which ships Chromium **later** than Google Chrome. When Chrome fixes a zero-day on Monday, Qt may publish the matching fix weeks later. Until then SPS has the hole while Chrome does not. No script can close that gap; only moving to a newer Qt WebEngine can, and Qt decides the schedule.

## What you can do the day a real zero-day is announced
1. Read the Issue the watcher opened (it names the CVE and our engine version).
2. If Qt has a fixed release, `auto-patch` is already building it (run it by hand if it is not).
3. If Qt has NOT: tell users (website banner, README note), and consider a temporary mitigation shipped as a normal release: for V8 flaws start the engine with `--js-flags=--jitless` (slower pages, removes most JIT bugs), or raise site isolation / block JavaScript on untrusted sites. These are manual decisions - they hurt speed and compatibility.
4. Keep the signed update channel ready: a mandatory update notice reaches every browser within hours.

## What we do not promise
No guarantee of a patch time, no automatic invention of fixes, no protection from a zero-day on a page you open before the fix exists. Browsers from big vendors patch faster; if you are a likely target, use one of them.
