# Putting this version into your repository without losing anything

Nobody (including the assistant that wrote this code) should get your GitHub password or a token in a chat. You do the upload yourself, in this order.

## 1. Back up what is there now (2 minutes)
- GitHub > your repository > Code > Download ZIP, keep the file.
- Mark the current state: `git tag backup-before-update && git push origin backup-before-update` (GitHub Desktop: History > right-click the newest commit > Create Tag). Anything can be restored from a tag later.

## 2. Work on a new branch, never directly on main
GitHub Desktop: Current Branch > New Branch > `update-v11`. Command line: `git checkout -b update-v11`.

## 3. Copy the new files in
1. Unpack the ZIP into a NEW empty folder.
2. Copy its content over your local repository folder and let it replace files. **Do not delete the hidden `.git` folder.**
3. Open the "Changes" tab (GitHub Desktop) or `git status`. Read the list: files you did not expect to be deleted must be put back (right-click > Discard). Nothing named `*.jks`, `*.key`, `*.pem`, `.env` or `*private_key*` may appear (the new `.gitignore` blocks them).
4. Commit ("Update to v11") and publish the branch.

## 4. Let GitHub test it before it touches main
- Open a Pull Request from `update-v11` into main. The CI checks run on it (they only test, they build no program).
- Build the programs without releasing anything: Actions > **Build** > Run workflow > Branch: `update-v11`, leave "Publish a GitHub release" **unticked**. The finished files are under the run's Artifacts. Nothing is published, no user is offered an update.
- When Build is green and you tested the Windows file, press "Merge pull request".

## 5. Release (the only step that reaches users)
`git tag v1.0.0 && git push origin v1.0.0` (or Run workflow with "Publish a GitHub release" ticked). Every installed browser reads the signed notice of the **latest release** and updates itself, so release a version only after you have tested it. For experiments use a separate test repository (like `sps-beta-tests`): its releases are read by nobody.

## 6. If something goes wrong
- A bad branch: delete it, main is untouched.
- A bad merge: GitHub > the pull request > Revert; or `git revert <commit>`.
- A bad release: GitHub > Releases > Edit > tick "Set as a pre-release" (browsers then stop seeing it as latest) or delete it, then publish a fixed version.
- Everything: restore the ZIP or the `backup-before-update` tag.

## Never
- Do not `git push --force`.
- Do not put keys or passwords in files; secrets only in Settings > Secrets and variables > Actions.
- Do not give a token more rights than needed: a fine-grained token for this one repository only (Contents and Workflows: read and write), with an expiry date, deleted when you are done. Deleting the token later cannot harm the repository.
