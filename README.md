# SPS Browser (CEF edition)

A Windows desktop browser on the **Chromium Embedded Framework (CEF)**: real Chromium engine, updated by CEF releases.

| Layer | Language | What it does |
|---|---|---|
| Engine | CEF / Chromium (C++) | Web pages, sandbox, networking |
| Window, tabs, safety hooks, storage | **C++** (`cpp/`) | Tabs, navigation, download guard, bridge, updater, window styling |
| Safety core | **Rust** (`rust/sps_safety`) | Fake-bank / look-alike check, download guard rules, settings audit, Ed25519 update verification. No network, `unsafe` only in the C shim |
| Look and feel | HTML / CSS / JS (`ui/`) | Tab strip, toolbar, side panel (Trust, Lab, AI, Automate, History, Settings), new-tab page, SVG icons |
| Automation, AI, Lab text tools | **Python** (`python/`) | Optional local helper (off by default), frozen to `sps_agent.exe` in releases |

Start with `docs/ARCHITECTURE.md`, `docs/PARITY.md` (what the old Python browser had and what is done here), `docs/SECRETS.md` (GitHub secrets).

## Build (Windows)
Needs Visual Studio 2022 (C++), CMake, Rust, Python 3.12.
```
python tools/get_cef.py --out third_party        # prints the CEF folder
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCEF_ROOT=<that folder>
cmake --build build --config Release
```
Without CEF you can still run all tests: `cmake -S . -B build -DSPS_BUILD_APP=OFF && cmake --build build && ctest --test-dir build`, `cargo test --manifest-path rust/sps_safety/Cargo.toml`, `python python/test_agent.py`.

## Releases and updates (all automatic)
* `cef-update.yml` runs daily, asks the official CEF index for the newest **stable** build, and if it is newer than `cef_version.txt` it builds, tests (including a start-up smoke test), signs the update notice and publishes a release. If anything fails nothing is released and an issue is opened; updates pause while that issue is open.
* The browser checks `SPS_UPDATE.txt` ~25 s after start and every 6 h; the Rust core verifies the Ed25519 signature before it shows "Update available".
* A new browser version only appears after CEF publishes the engine fix: this is the same schedule every CEF/Electron app has, not an instant zero-day patch.

License: GPL-3.0-or-later.
