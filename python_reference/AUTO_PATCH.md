# Automatic daily patching (free)

**What it does, every day, without you:** looks for newer safe versions of the libraries SPS Browser is built from (above all the Qt / Chromium engine), checks them for known vulnerabilities, runs all tests, and - only if every test passes - raises the version, builds, signs and publishes a release. Every installed browser then updates itself (see `UPDATE_PAGE_FORMAT.md`). You do nothing.

It costs nothing: it runs on GitHub Actions, which is free for public repositories.

## One-time setup (about 2 minutes)

The release needs a **new tag** to start the build. A tag pushed with GitHub's default token does not start other workflows (a GitHub rule), so give the robot a personal token:

1. GitHub -> your profile picture -> **Settings -> Developer settings -> Personal access tokens -> Fine-grained tokens -> Generate new token**.
2. Name: `sps-auto-release`. Expiration: 1 year (put a reminder in your calendar). Repository access: **Only select repositories** -> `sps-browser-uperaction`.
3. Permissions -> Repository permissions: **Contents: Read and write**, **Workflows: Read and write**, **Issues: Read and write**. Generate and copy the token.
4. Repository -> **Settings -> Secrets and variables -> Actions -> New repository secret**: name `AUTO_RELEASE_TOKEN`, paste the token.
5. Repository -> **Actions** tab -> **Auto patch** -> **Run workflow** once to test.

(Also needed, from before: the secret `SPS_UPDATE_PRIVATE_KEY`, so the release signs the update notice.)

## What it will and will not do

It WILL: bump pinned libraries inside the same major.minor (for example Qt 6.11.2 -> 6.11.3), stable releases only, never a downgrade, skip yanked versions; stop and open an Issue if tests fail; open an Issue if a known vulnerability has no safe automatic fix.

It will NOT: fix bugs in SPS Browser's own code, find new viruses or zero-day holes by itself, move to a new Qt minor version (6.11 -> 6.12 is your decision), or know whether the new build runs well on a real Windows PC. The tests and the build's self-test must pass, but they are not the same as a human trying the installer. If you want a safety brake, change `mandatory: yes` to optional in `tools/publish_update.py` runs, or add a manual approval step (GitHub **Environments -> Required reviewers**) to the `release` job.

Malware and phishing block lists are separate: the browser downloads fresh lists by itself about every 3 days (Settings -> Update filter lists automatically).

## What if the new version needs a change in the real code?

That is the normal case for a bigger library jump, and the system is built to fail safe:

| What happens | Result |
|---|---|
| The tests fail with the new library | Nothing is committed or released. An Issue "Auto-patch stopped: tests failed" opens. |
| Tests pass, but the Windows build or its self-test fails | The patch is **reverted on main**, the tag is deleted, an Issue "Auto-patch stopped in build" opens. Nothing reaches users. |
| The build works but the REAL installer does not install, the installed program fails its self-test, or the uninstaller leaves files | The release is stopped and rolled back the same way (this install test runs on every automatic release). |
| Everything passes | Released; browsers update themselves. |

While such an Issue is open, the daily job pauses (no daily repeats). Fix the code (or ask me, with the Issue's link and log), then **close the Issue** and the daily job continues.

What it cannot catch: a bug that tests, self-test and install test do not exercise (for example a rare video or print problem). That is why a human trying a new release on a real PC now and then still matters, and why the previous release always remains available.

## Zero-days
See `docs/ZERO_DAY_PLAN.md`: a threat-watch job asks CISA's list of actively exploited vulnerabilities every 3 hours and starts this auto-patch at once when Chromium / V8 / Qt appears. A fix that does not exist yet cannot be installed - and Qt's Chromium lags Chrome - so the plan also lists manual mitigations.

## If something goes wrong

* A failed run opens an **Issue** with a link to the log.
* The previous release stays available; browsers only move to a release that is newer, signed and passes its SHA-256 check.
* GitHub switches off scheduled workflows after 60 days with no repository activity; each auto-patch commit counts as activity, and you can always press **Run workflow**.
