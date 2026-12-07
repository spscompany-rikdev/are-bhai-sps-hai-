# How releases happen (everything runs on GitHub Actions)

## 1. You make a version by hand
`git tag v1.2.0 && git push origin v1.2.0` (or Actions > Build > Run workflow, version + "Publish a GitHub release").
Build checks first (all tests, C++ compile for Linux and Windows, generated files), then builds Windows x64/x86/arm64, Linux x64/arm64, macOS arm64/x64 (macOS may fail without stopping the release), the Android APK and the Chrome extension. Then the release job writes checksums, an SBOM and **one signed update notice per platform** (`SPS_UPDATE_windows-x64.txt`, `..._linux-arm64.txt`, ...) and publishes the release `v1.2.0`.

## 2. New stable Chromium (CEF) appears
Every night at 03:17 UTC `CEF auto-update` asks the official CEF index for the newest **stable** build. If it is newer than `cef_version.txt` it calls the same Build with:
- the next version = highest of `VERSION` and the newest `v*` tag, patch + 1 (a hand-made tag is never reused),
- that CEF version, publishing a release, and writing `VERSION` and `cef_version.txt` back to the repository (so the next night finds nothing new).
If the build or a test fails nothing is released, users keep the old version, and an issue "Automatic update ... failed" is opened; further automatic builds wait until that issue is closed.
The release created by this workflow also creates the tag; the **gate** job stops the tag from starting a second build.

## 3. What users get
Every browser checks its own signed notice every 6 hours. Windows: the installer is downloaded, size and SHA-256 are checked, and it installs silently when the browser is closed (or "Restart and update"). Linux and macOS: the package is downloaded and checked, then ONLY missing or different files are written into the installed folder and the browser offers a restart (a folder you cannot write to gets a notice instead). Help > About > Check files / Repair compares every file with `files.manifest` and repairs the difference in the same way.

## 4. What is needed
Secrets: `SPS_UPDATE_PRIVATE_KEY` (without it no update notices are made), Android keystore secrets (optional), `AUTO_RELEASE_TOKEN` (optional). See `docs/GITHUB_UPLOAD.md` and `docs/SECRETS.md`.
Repository settings: Actions allowed, Workflow permissions "Read and write".
