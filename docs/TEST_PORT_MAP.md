# Python tests -> where the same behaviour is checked now

Honest map. "Checked by" lists the test that covers the same rules in the Rust / JS suites (these were green at the last full run before the latest batches; the newest batches are not yet covered by their own tests).

| Python test | Checked by |
|---|---|
| test_trust, test_safety, test_privacy_policy | rust `policy.rs`, `hostcheck`, `parity.rs`, `features.rs` |
| test_vault | rust `vaultlock.rs`, `vaultkey.rs`, `vaultapi.rs`, `tests/vault_ffi.rs`, `tests/vault_panel.test.js` |
| test_vpn | rust `wireguard.rs`, `vpn/`, `tests/vpn_panel.test.js` |
| test_updater, test_auto_patch | rust `tests/update.rs` |
| test_qr | `tests/qr.test.js` |
| test_pwcheck | rust `pwcheck.rs`, `tests/pw_tools.test.js` |
| test_sandbox_policy | rust `sandbox.rs` |
| test_youtube_shield | rust `safeplayer.rs` |
| test_lab, lab_check | `tests/lab_panel.test.js`, `lab_text.test.js` |
| print_checks, test_desktop_print | `tests/print_page.test.js` |
| test_reader_mode, reader_check | reader mode is page JS; no automated check yet |
| test_chrome_ext, ext_playwright_check | `cpp/tests` (ext_core) and `tests/newtab.test.js` do not cover the Web Store installer; NOT ported |
| test_signin, test_manager, test_threat_watch, test_clean_exit, test_graphics_guard | no direct port; the behaviour exists in C++ but has no automated test |
| android tests | the 48 android files stay untouched (rule 1) |
