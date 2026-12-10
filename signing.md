# Signing llfile

These are maintainer notes on how llfile is signed, built and installed, and the problems that come with self-signed certificates. End-user install steps are in [how-to-install.md](how-to-install.md), which ships in the release zip.

## Summary

- `llfile.exe` and the `.msix` are Authenticode-signed with `CN=LanDen Labs`, using SHA256.
- The certificate is **self-signed**. It proves a file wasn't changed after signing, and it lets the MSIX install once the certificate is trusted.
- It does **not** get past Smart App Control or SmartScreen. Only a certificate from the Microsoft Trusted Root Program does that (see [Getting past Smart App Control](#getting-past-smart-app-control)).
- lldu and the other `_ll` tools use the same setup. `scripts/build-dist.ps1` differs from lldu's copy only in the app name.

## Files

| File | Purpose |
|------|---------|
| `.github/workflows/build.yml` | CI. Runs on a `v*` tag. Builds Release x64, signs, packages and publishes a GitHub release |
| `scripts/build-dist.ps1` | Signs the exe, builds and signs the MSIX, exports `llfile.cer`, zips everything into `dist\` |
| `package/AppxManifest.xml` | MSIX manifest. `Publisher` and `Version` are overwritten at build time |
| `install-msix.ps1` | Trusts the certificate (`LocalMachine\TrustedPeople`, one UAC prompt) and installs the MSIX for the current user |
| `uninstall-msix.ps1` | Removes the package and the self-signed `CN=LanDen Labs` certificates (`-KeepCert`, `-KeepApp`, `-WhatIf`, `-Force`) |
| `how-to-install.md` | End-user instructions (included in the zip) |

## Build

### Local

```powershell
# Release build
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" `
    llfile-ms\llfile.sln /p:Configuration=Release /p:Platform=x64

# Sign + package -> dist\llfile-<version>-x64\ and dist\llfile-<version>-x64.zip
powershell -ExecutionPolicy Bypass -File scripts\build-dist.ps1
```

`build-dist.ps1` options:

| Option | Effect |
|--------|--------|
| *(none)* | Reuses the newest `CN=LanDen Labs` code-signing certificate in `CurrentUser\My` (valid for more than 30 more days), or creates one that lasts 5 years |
| `-PfxPath cert.pfx -PfxPassword pw` | Signs with a `.pfx`. The certificate subject becomes the MSIX `Publisher` |
| `-CertThumbprint <sha1>` | Signs with a certificate already in `CurrentUser\My` |
| `-TimestampUrl <url>` | Adds an RFC 3161 timestamp. If timestamping fails, it warns and signs without one |
| `-ExePath`, `-Version`, `-OutDir`, `-Publisher` | Override the defaults |

It needs the Windows SDK, because it uses `makeappx.exe` and `signtool.exe` from the newest `Windows Kits\10\bin\10.*\x64`.

The version comes from `-Version` (the git tag in CI) or the `VERSION` file. MSIX needs four numeric parts, so `6.07.10` becomes `6.7.10.0`.

### CI (GitHub Actions)

On a `v*` tag push, the workflow:

1. Builds `llfile-ms\llfile.sln` Release x64 with toolset v143.
2. Prepares a certificate:
   - If the repo secrets `MSIX_CERT_BASE64` (a base64 `.pfx`) and `MSIX_CERT_PASSWORD` are set, it uses that certificate and timestamps with `http://timestamp.digicert.com`.
   - Otherwise it generates a **new** self-signed certificate for this run, exports it to a temporary `.pfx` and deletes the private key. These signatures have no timestamp.
3. Runs `build-dist.ps1`, then deletes the `.pfx` (`if: always()`).
4. Publishes the zip, `llfile.exe`, the `.msix` and `llfile.cer` to the release.

#### Recommended: keep one certificate in the repo secrets

Without the secrets, every release is signed by a different certificate. Users then collect one trusted certificate per release, and every upgrade needs a new UAC prompt. One stable certificate fixes both:

```powershell
$cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=LanDen Labs' `
    -KeyUsage DigitalSignature -FriendlyName 'LanDen Labs code signing' `
    -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(5) `
    -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}')
$pw = Read-Host -AsSecureString 'PFX password'
Export-PfxCertificate -Cert $cert -FilePath signing.pfx -Password $pw
[Convert]::ToBase64String([IO.File]::ReadAllBytes('signing.pfx')) | gh secret set MSIX_CERT_BASE64
gh secret set MSIX_CERT_PASSWORD      # enter the same password
Remove-Item signing.pfx                # keep a backup somewhere safe, never in the repo
```

You can set the same secrets on each `_ll` repo so that every tool shares one certificate.

## Install

See [how-to-install.md](how-to-install.md). In short:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-msix.ps1
```

1. Unblock the zip before extracting it, which removes the Mark-of-the-Web. The script also runs `Unblock-File` on the `.msix`.
2. It adds the signer certificate to `LocalMachine\TrustedPeople`. This takes one UAC prompt and is skipped if the certificate is already trusted. App Installer only checks the machine store.
3. It runs `Add-AppxPackage` for the current user. The package registers the `llfile.exe` app execution alias in `%LOCALAPPDATA%\Microsoft\WindowsApps`.

Without the MSIX, you can copy `llfile.exe` to any folder on the PATH. The signature stays in the file.

### Personalities (`lx`, `ld`, ...)

llfile picks its personality from `argv[0]`.

- **Copies and hard links** named `lx.exe`, `ld.exe` and so on keep the signature, because it's embedded and the bytes are identical.
- **The MSIX registers only the `llfile.exe` alias.** Personality aliases would need extra `<uap5:ExecutionAlias Alias="lx.exe" />` entries in `package/AppxManifest.xml`. It's untested whether `argv[0]` is the alias name when started that way.

## Verify a signature

```powershell
lx llfile.exe                                    # Signed / Signer / Issuer / Self-signed / Timestamp lines
Get-AuthenticodeSignature llfile.exe | Format-List Status, StatusMessage, SignerCertificate
& "<sdk>\x64\signtool.exe" verify /pa /v llfile.exe
```

A self-signed build shows this in `lx`:

```
Signed: Yes (embedded), Invalid, untrusted root certificate
Signer: LanDen Labs
Self-signed: Yes
Timestamp: None
```

If the certificate is trusted on that PC, the first line reads `Valid`. `Timestamp` shows a date only when the build was signed with `-TimestampUrl`, which CI does when the secrets are set.

`lx` also shows `Downloaded: Yes, Zone.Identifier ZoneId=3 (Internet)` for files that still carry the Mark-of-the-Web.

## Known issues

| Issue | Cause | Workaround |
|-------|-------|------------|
| **Smart App Control blocks llfile** | SAC only accepts certificates from CAs in the Microsoft Trusted Root Program. A self-signed certificate never qualifies, even after it is imported into Trusted Root or Trusted People | Use a trusted certificate (next section), or turn SAC off |
| **SmartScreen "Windows protected your PC"** | Unknown publisher with no reputation | **More info → Run anyway**, or unblock the zip before extracting. Even CA-signed files show this until they build reputation |
| Publisher shown as unverified | The certificate doesn't chain to a trusted root | Expected for self-signed. Trusting `llfile.cer` on the PC removes it locally |
| One certificate per CI release in `TrustedPeople` | No signing secrets, so CI makes a new certificate per run | Set `MSIX_CERT_BASE64` / `MSIX_CERT_PASSWORD` (above). `uninstall-msix.ps1` cleans up the old ones |
| `Add-AppxPackage` rejects the package | The manifest `Publisher` doesn't match the certificate subject, or the certificate isn't in `LocalMachine\TrustedPeople` | `build-dist.ps1` sets `Publisher` from the certificate. Rerun `install-msix.ps1` |
| Install fails on a work PC | Sideloading or WDAC blocked by policy | Ask IT, or run `llfile.exe` directly from the zip |
| No timestamp on self-signed CI builds | The throwaway-certificate path passes no `-TimestampUrl` | Doesn't matter while the certificate is untrusted. With a stable or CA certificate, timestamp so signatures stay valid after the certificate expires |
| `llfile` not found after install | App execution alias is off, or an older `llfile.exe` comes earlier on the PATH | **Settings → Apps → Advanced app settings → App execution aliases**, and check the PATH order (`install-msix.ps1` warns) |

## Getting past Smart App Control

Only a certificate that chains to the Microsoft Trusted Root Program works.

| Option | Cost | Notes |
|--------|------|-------|
| **Azure Artifact Signing** (formerly Trusted Signing) | About $9.99/month | Microsoft's recommended option for SAC. Needs identity validation (organizations in the US, Canada, EU and UK; individuals in the US and Canada). Has a GitHub Action, so it would replace the "Prepare signing certificate" step |
| SignPath Foundation | Free | For qualifying open-source projects (llfile is MIT). Requires an application and approval |
| Commercial OV certificate (DigiCert, Sectigo, ...) | About $150-300/year | Since 2023 the key must be on a hardware token or cloud HSM, which makes CI signing harder. EV no longer skips SmartScreen (changed in 2024) |

When switching to a trusted certificate:

- The certificate subject becomes the MSIX `Publisher`. That changes the package identity, so users need to uninstall the old self-signed package first (`uninstall-msix.ps1`).
- `install-msix.ps1` already skips the certificate import when the signature is `Valid`, so no UAC prompt appears.
- Always timestamp.
- Sign every shipped binary.

References:

- [Sign your app for Smart App Control](https://learn.microsoft.com/windows/apps/develop/smart-app-control/code-signing-for-smart-app-control)
- [Code signing options for Windows app developers](https://learn.microsoft.com/windows/apps/package-and-deploy/code-signing-options)
- [Artifact Signing](https://learn.microsoft.com/azure/artifact-signing/)
