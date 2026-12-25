# AGENTS.md: the public TapeStop9000 build and download repo

Read all of this before you touch this repo. It is short on purpose. Follow it exactly.

## What this repo is, and what it is not
- `IonlyDJonVinyl/TapeStop9000` (this repo, **public**) holds only: this guide, the build workflow(s), README, LICENSE, notices, pictures, and the **releases** (the downloads) of PEPPY TapeStop 9000.
- The source code lives in the **private** repo `IonlyDJonVinyl/TapeStop9000-source`. All code work happens there, never here. Locally: `D:\_CLAUDE CODE\TapeStop9000` (its git remote is called `github` and points to TapeStop9000-source).
- This repo is public only because GitHub runs Mac builds for free in public repos. The owner does not pay for Mac builds. Never suggest paying, never move builds to a private repo.

## Things that must never break
1. **The repo name and visibility.** The plug-in's built-in updater, the PEPPY website (peppymakesmusic.com) and older download links read `github.com/IonlyDJonVinyl/TapeStop9000/releases`. Never rename this repo, never make it private, never delete or edit existing releases, tags or their assets.
2. **Asset names.** Releases use tag `v<version>` and exactly these files: `TapeStop9000-v<version>-Windows-x64.zip`, `TapeStop9000-v<version>-macOS-Universal.zip`, `SHA256SUMS.txt`. The updater and the site depend on these names. Do not rename them.
3. **No source here, ever.** Do not copy, commit or upload any file of the private repo into this repo: not as a file, artifact, log line or release asset. Only finished zips (and their checksums) leave a build.
4. **The secret.** `SOURCE_KEY` is a read-only deploy key for `TapeStop9000-source`. Never print it, never `echo` secrets, and never add triggers that run with secrets on other people's code (no `pull_request`, no `pull_request_target`, no `push`). Workflows here stay `workflow_dispatch` only.
5. Never force-push here and never rewrite this repo's history.

## How to build and release
1. In the private source: finish the work, raise `project(TapeStop9000 VERSION x.y.z)` in `CMakeLists.txt`, run the tests, commit and push to TapeStop9000-source.
2. Test build, nothing published: `gh workflow run build.yml -R IonlyDJonVinyl/TapeStop9000 -f ref=main -f publish=false`, then `gh run watch <run id> -R IonlyDJonVinyl/TapeStop9000`. Windows and macOS must both be green.
3. Only after the owner says yes to publishing: the same command with `-f publish=true -f notes="<short notes>"`. The release job refuses to overwrite an existing version.
4. Check with `gh release view vx.y.z -R IonlyDJonVinyl/TapeStop9000`.

## If a build fails
- Read the log: `gh run view <run id> -R IonlyDJonVinyl/TapeStop9000 --log-failed`.
- Fix the cause in the private repo, push it there, and build again. Do not weaken tests and do not edit the workflow to skip steps.
- "Permission denied (publickey)" or "repository not found" at "Get private source" means the deploy key is missing or was removed. Tell the owner; do not create tokens or keys without their yes.

## Changing this repo itself
Only the workflows, this guide and the README should ever change. Keep each commit small, explain it, and end the commit message with the attribution line your instructions give.

## The other PEPPY plug-ins
All follow this pattern: a public repo under the name the updater uses (only builds and releases) plus private source.
OTTer -> OTTer-source; Onyx -> Onyx-source; TapeStop9000 -> TapeStop9000-source;
PEPPY-Essentials, PEPPYPHAT, PEPPY-Parametric-EQ-2, PEPPY-Red-Overdrive -> peppy-plugins-source (one private repo, one folder each).
Each public repo has its own AGENTS.md; read that one, do not assume.
