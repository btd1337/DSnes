# Releasing

Pushing a tag `vX.Y.Z` builds, signs and drafts a release by itself (`.github/workflows/release.yml`). The draft holds the universal APK, the arm64 APK for app stores and `SHA256SUMS`. Nothing is published until the owner publishes the draft.

How the work is split:

1. **version** (gate): checks the tag against `pubspec.yaml`. **librashader** (one job per ABI) and **apk** (universal and store) then build in parallel. None of them has signing keys.
2. **sign**: the only job that sees the keys. It downloads the APKs, signs them with the original key and the release key joined by the rotation proof, checks the signature and deletes the keys. It runs no code from the repository.
3. **publish**: the only job that can write. It attests where the files were built and creates the draft release.

The version and sign jobs use the `release` environment, so each waits for the owner's approval.

## Before starting

- The files of the signing keys: the original keystore, the release keystore and the rotation proof (`dsnes-lineage.bin`), as used by `tool/sign_release.sh`, and their passwords. Keep a copy outside the computer: without them no update can be published.
- `gh` logged in as an administrator of the repository.

## Set up (once)

1. Create the `release` environment, with the owner as required reviewer, open only to tags `v*`. `OWNER_ID` comes from `gh api users/OWNER --jq .id`:

   ```sh
   gh api -X PUT repos/OWNER/DSnes/environments/release --input - <<'JSON'
   {"reviewers": [{"type": "User", "id": OWNER_ID}],
    "deployment_branch_policy": {"protected_branches": false, "custom_branch_policies": true}}
   JSON
   gh api -X POST repos/OWNER/DSnes/environments/release/deployment-branch-policies -f name='v*' -f type=tag
   ```

2. Store the keys in that environment (always with `--env release`; a secret stored for the whole repository is not seen by these jobs). Each command asks for the password on the terminal:

   ```sh
   base64 < ~/.android-keys/dsnes-old-debug.keystore | gh secret set DSNES_OLD_KEYSTORE_BASE64 --env release -R OWNER/DSnes
   gh secret set DSNES_OLD_KEYSTORE_PASSWORD --env release -R OWNER/DSnes
   base64 < ~/.android-keys/dsnes-release.jks | gh secret set DSNES_RELEASE_KEYSTORE_BASE64 --env release -R OWNER/DSnes
   gh secret set DSNES_RELEASE_KEYSTORE_PASSWORD --env release -R OWNER/DSnes
   base64 < ~/.android-keys/dsnes-lineage.bin | gh secret set DSNES_LINEAGE_BASE64 --env release -R OWNER/DSnes
   ```

3. Add a ruleset so that only administrators can create, move or delete tags `v*`. Without it, anyone with write access can start a release.

## Each release

1. Raise `version:` in `pubspec.yaml` and merge it. The tag must match it (`0.11.4+28` is tag `v0.11.4`); the workflow stops otherwise.
2. Push the tag:

   ```sh
   git tag v0.11.4 && git push origin v0.11.4
   ```

3. Open the **Actions** tab, then the run named *Release*, and approve the pending deployments (version, then sign).
4. When the run is green, open **Releases**, check the draft (files, certificate fingerprints, notes) and publish it.

To redo a release that already exists, delete the release and the tag, then push the tag again; the workflow never replaces files of an existing release.

## Checking a download

```sh
gh attestation verify DSnes-vX.Y.Z.apk -R OWNER/DSnes \
  --signer-workflow OWNER/DSnes/.github/workflows/release.yml \
  --source-ref refs/tags/vX.Y.Z --deny-self-hosted-runners
sha256sum -c SHA256SUMS
```

The attestation shows where the file was built, not that the code is safe.
