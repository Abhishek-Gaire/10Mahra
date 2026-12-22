# SIGNING.md: release signing and checksums (instructions for AI agents)

Read `AGENTS.md` first. This file covers release artifacts only.

## Goal

| Artifact | Required |
|---|---|
| Android `.apk` | Release build, signed with the owner's keystore |
| Windows `.exe`, `.msi` | Authenticode-signed with the same key |
| macOS `.dmg` and the binary inside | `codesign` with the same key, **not** notarized |
| Linux `.deb`, `.rpm`, `.AppImage` | Not signed. Publish SHA-256 checksums |

No paid developer programs or certificates. Do not add Apple notarization,
Developer ID, Azure signing or a bought certificate.

## Hard rules

- The keystore is `android/upload-keystore.jks`. Its settings are in
  `android/keystore.properties`. Both are gitignored and must stay that way.
- **Never** commit, print, log or upload the keystore, passwords, or any exported
  `.p12` / `.pem` private key. No `set -x` in signing steps.
- **Never** generate a new keystore or replace the existing one. If it is missing,
  stop and ask the owner.
- Write temporary key files outside the repo (`$RUNNER_TEMP` or `mktemp -d`) and
  delete them afterwards, including on failure.
- On `v*` tags, a missing secret or failed signature must **fail the release**.
  Never fall back to publishing unsigned or debug artifacts.
- Do not push tags or publish a release without the owner's approval.

## CI secrets (already referenced in `.github/workflows/ci.yml`)

`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`,
`ANDROID_KEY_PASSWORD`. Use these for Android, Windows and macOS. Locally, read
the values from `android/keystore.properties`.

## 1. Android

Current problem: the release publishes `app-debug.apk`, signed with the generic
Android Debug key. The keystore only signs the `.aab`, which is then removed.

- After writing `keystore.properties`, run
  `./gradlew test bundleRelease assembleRelease`.
- Publish `app/build/outputs/apk/release/app-release.apk` renamed to
  `10mahra-<version>-android.apk`.
- Stop uploading `app-debug.apk`. Keep the `.aab` out of the public release.
- Verify: `$ANDROID_HOME/build-tools/36.1.0/apksigner verify --print-certs <apk>`.
  The certificate must match the keystore and must not say `Android Debug`.

## 2. Export the key for Windows and macOS

Run in each of those jobs, after decoding the keystore to `$KS`:

```bash
keytool -importkeystore -noprompt \
  -srckeystore "$KS" -srcstorepass:env STORE_PASSWORD \
  -srcalias "$KEY_ALIAS" -srckeypass:env KEY_PASSWORD \
  -destkeystore "$P12" -deststoretype PKCS12 \
  -deststorepass:env STORE_PASSWORD -destkeypass:env STORE_PASSWORD
```

## 3. Windows

Order matters:

1. Build and test.
2. Sign the built `.exe` files that get installed (at least `nepali_rl_client.exe`).
3. Run `cpack` for NSIS and WIX.
4. Sign the resulting installer `.exe` and `.msi`.

Find `signtool.exe` under `C:\Program Files (x86)\Windows Kits\10\bin\*\x64\`.

```powershell
& $signtool sign /f $env:P12 /p $env:STORE_PASSWORD /fd SHA256 `
  /tr http://timestamp.digicert.com /td SHA256 $files
```

Verify with `Get-AuthenticodeSignature`: the signer thumbprint must match the
exported certificate. A status other than `Valid` is expected because the
certificate is self-signed. `NotSigned` or `HashMismatch` is a failure.

## 4. macOS (both `x64` and `arm64`)

1. Create a temporary keychain, import `$P12` with access for `/usr/bin/codesign`,
   run `security set-key-partition-list`, and add it to the search list.
2. Get the identity hash with `security find-identity "$KEYCHAIN"` (no `-v`,
   which hides untrusted self-signed identities).
3. Sign `stage/bin/nepali_rl_client` and any other shipped Mach-O files.
4. Build the `.dmg`, then sign the `.dmg`.
5. Verify with `codesign --verify --strict --verbose=2 <file>`.
6. Delete the temporary keychain.

If `security import` rejects the file, re-export it with `openssl pkcs12 -legacy`.
If `codesign` rejects the identity (an Android key may lack the code-signing
usage), **stop and tell the owner**. The options are ad-hoc signing
(`codesign -s -`) or a separate self-signed code-signing certificate. Do not
choose for them.

The current install rules produce a plain executable, not a `.app` bundle.
Do not restructure packaging as part of this task.

## 5. Linux checksums

In the `release` job, after all artifacts are downloaded and before publishing:

```bash
cd dist
sha256sum *.deb *.rpm *.AppImage > SHA256SUMS
sha256sum -c SHA256SUMS
```

Include `SHA256SUMS` in the release files.

## 6. Release notes: state the limits honestly

Self-signing does **not** create public trust. Include this text:

> Windows and macOS builds are self-signed. Windows SmartScreen may warn you:
> choose "More info", then "Run anyway". macOS will block the first launch: open
> System Settings, Privacy & Security, then "Open Anyway". Linux downloads can be
> checked with `sha256sum -c SHA256SUMS --ignore-missing`.
> If you installed an earlier Android debug build, the new app installs
> separately; uninstall the old one.

## Done when

- [ ] APK is a release build with the owner's certificate
- [ ] Windows executables and installers carry that signature
- [ ] macOS binaries and DMGs are signed, or the owner has chosen a fallback
- [ ] `SHA256SUMS` covers all three Linux packages
- [ ] No key material in git, logs or artifacts
- [ ] A manual `workflow_dispatch` run passes; report anything you could not test
