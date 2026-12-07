# Putting SPS Browser on GitHub (step by step)

You do NOT need a token to upload with GitHub Desktop or the web page. A token is only needed for `git push` from the command line, and for the optional automatic updates described at the end.

## 1. Account and repository
1. Create an account at github.com (free). Verify your e-mail.
2. Click **New repository**. Name it, for example, `sps-browser`. Choose **Public** (GitHub Actions minutes are free for public repositories; the GPL-3.0 licence asks you to offer the source anyway). Do not tick "add a README".
3. Unpack `SPS_Browser_CEF_v2_FINAL.zip`. The folder inside is the project root (it contains `CMakeLists.txt`, `cpp`, `ui`, `android`, `.github`).

## 2. Upload (choose one)
**A. GitHub Desktop (easiest, no token):** install GitHub Desktop, sign in, File > Add local repository > choose the unpacked folder > "create a repository" > Publish repository (untick "Keep this code private").

**B. Command line:**
```
cd sps-browser-cef
git init
git add .
git commit -m "SPS Browser CEF"
git branch -M main
git remote add origin https://github.com/YOUR-NAME/sps-browser.git
git push -u origin main
```
When Git asks for a password, paste a **Personal access token**: GitHub > Settings > Developer settings > Personal access tokens > Fine-grained tokens > Generate new token > Repository access: only this repository > Permissions: **Contents: Read and write** (and **Workflows: Read and write**, because the project has `.github/workflows`). Copy the token once; it is shown only once.

**C. Web page:** "uploading an existing file" works only for up to 100 files at a time; the project has hundreds, so use A or B.

## 3. Let GitHub build it
1. Repository > **Actions** > enable workflows if asked.
2. Open **Build** (file `.github/workflows/build.yml`) > **Run workflow**. It builds Windows, Linux, macOS and the Android APK, and attaches them to a GitHub Release when you push a tag such as `v1.0.0`:
```
git tag v1.0.0
git push origin v1.0.0
```
3. Download the files from **Actions > the run > Artifacts**, or from **Releases**.

## 4. Settings that must be changed to your own repository
- Nothing to edit: the build bakes your repository address and the platform name into every browser (`-DSPS_UPDATE_BASE`, `-DSPS_PLATFORM_ID`), so each build reads `SPS_UPDATE_<platform>.txt` from YOUR releases.
- Without the secrets below the build still works; the log shows "SPS_UPDATE_PRIVATE_KEY not set: this build keeps the TEST update key". Such a build cannot receive signed updates.

## 5. Secrets (Repository > Settings > Secrets and variables > Actions > New repository secret)
Only needed for signed updates and a signed Android release. The exact format of each value is in `docs/SECRETS.md`.
| Secret | What it is |
|---|---|
| `SPS_UPDATE_PRIVATE_KEY` | The private Ed25519 key that signs update notices. Keep it private; never put it in the repository. |
| `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD` | Your Android signing key. Create it once with `keytool -genkey -v -keystore sps.jks -alias sps -keyalg RSA -keysize 2048 -validity 10000`, then `base64 -w0 sps.jks` for the first value. Back the file up: losing it means the phone app can never be updated. |
| `AUTO_RELEASE_TOKEN` (optional) | A fine-grained token (Contents: Read and write, Pull requests: Read and write) for the workflows that open automatic pull requests or releases. |

## 6. Before you publish
- Read `extras/TERMS_AND_CONDITIONS.md` and `extras/PRIVACY_POLICY.md`; have them checked for your country if you distribute the browser to other people.
- Windows may show "unknown publisher" for an unsigned installer; a code-signing certificate removes that (not included).
