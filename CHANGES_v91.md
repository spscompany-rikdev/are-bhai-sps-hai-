# SPS Browser v91 Changes

- **Extension Popup Metadata & Native Route (`cpp/shell_ext.cc`):**
  - `extList` now returns `default_popup` and `has_popup` for every installed extension so the custom toolbar knows which extensions have real popups.
  - Added `extOpenNativePopup` command that validates the extension ID & manifest relative path and opens `chrome-extension://<id>/<default_popup>` inside the browser's `CEF_RUNTIME_STYLE_CHROME` context.
- **Cross-Platform Prebuilt-CEF CI (`.github/workflows/build.yml`):** Kept Windows x64, Linux x64, and macOS ARM64 jobs capped at 2 parallel jobs (`CARGO_BUILD_JOBS=2`, `--parallel 2`) with zero Chromium source compilation.
- **DRM Status:** Zero-cost local Widevine L3 detection (`FindWidevineCdmDir()`) stays intact; strict VMP-protected streaming DRM (Netflix/Disney+) is left as-is without paid certificates.
