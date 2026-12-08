# GitHub secrets (Settings → Secrets and variables → Actions)

| Name | Needed? | What it is |
|---|---|---|
| `SPS_UPDATE_PRIVATE_KEY` | **Yes** for automatic updates | 64-hex-character Ed25519 private key. The same one as the Python browser keeps updates working for both. Its public half is derived in CI and compiled into the browser. If missing: builds work, but running browsers can never verify (or see) an update. |
| `AUTO_RELEASE_TOKEN` | Recommended | Fine-grained personal access token for this repository only: **Contents: Read and write**, **Issues: Read and write**. Needed if `main` is protected, so the bot can commit the new `cef_version.txt`, and so tag/release events can trigger other workflows. Without it the built-in `GITHUB_TOKEN` is used (works on unprotected `main`). |

Nothing else. Do not create a secret for the AI key: users set `SPS_AI_KEY` on their own computer. Also enable: Settings → Actions → General → "Workflow permissions: Read and write" and "Allow GitHub Actions to create pull requests" is NOT needed.
