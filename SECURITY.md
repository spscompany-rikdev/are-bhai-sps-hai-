# Security Policy & Pipeline

SPS Browser combines upstream Chromium/CEF security patching with automated static, dynamic, and dependency checks.

## Automated Security Layers

| Layer | Workflow / Config | What It Covers |
|---|---|---|
| Engine / Zero-days | `.github/workflows/cef-update.yml` | Daily check for upstream CEF/Chromium security builds; auto-releases on green tests |
| Dependency updates | `.github/dependabot.yml` | Weekly PRs for Rust (`Cargo.lock`), GitHub Actions, and Python (`python/`) |
| Static analysis | `.github/workflows/codeql.yml` | GitHub CodeQL (`security-extended`) for C++ core, JavaScript/HTML, and Python |
| Memory sanitizers | `.github/workflows/security.yml` (`cpp-sanitizers`) | ASan + UBSan on `sps_core` C++ unit tests |
| Rust safety | `.github/workflows/security.yml` (`rust-security`) | `cargo clippy` lints + `cargo audit` RustSec database scan |
| Python security | `.github/workflows/security.yml` (`python-and-hardening`) | Bandit medium/high scan + `tests/test_security_pipeline.py` |
| IPC / XSS / Rules | `.github/workflows/security.yml` (`semgrep`) | Semgrep Community rulesets across JS, Python, C/C++, and secrets |
| Secret detection | `.github/workflows/security.yml` (`secrets-scan`) | Gitleaks full-history secret scan |

## Reporting a Vulnerability

Please report security issues privately using GitHub **Security Advisories** (or a private contact with the maintainer) rather than opening a public issue. Include:
- Affected version / OS / architecture
- Reproduction steps or proof-of-concept
- Crash trace (`crash_trace.txt`) or logs if applicable
