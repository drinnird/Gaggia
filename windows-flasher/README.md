# Gaggia ESP32 Firmware Flasher 2.3

## Operational firmware downloads

Click **Check operational builds**, choose the newest firmware and click **Download & validate**, then **Flash ESP32**. No GitHub login, personal token, GitHub CLI or new secret is needed. The firmware branch's updated operational workflow automatically publishes the normal firmware ZIP to public GitHub Releases after building. It uses the existing GitHub Actions artifact as well. Only generic, unreviewed interface builds are published publicly; machine-specific reviewed builds remain local/Actions ZIPs and can be opened manually.

Existing local ZIPs (including the outer Actions wrapper) and historical USB releases are still supported. Image checksums, partition compatibility and the usual final flash confirmation remain unchanged. Flash with the ESP32 disconnected from the machine.

## Build on GitHub Actions (recommended)

1. Create a separate `esp32-flasher` branch in drinnird/Gaggia.
2. Extract the source overlay at repository root, preserving `.github/workflows/gaggia-windows-flasher.yml` and `windows-flasher/`. Commit and push. The path-filtered Gaggia Windows Flasher workflow starts automatically on `esp32-flasher`. It does not modify your firmware build or publishing workflow.
3. Open the completed run and download the `GaggiaFlasher-Windows-x64` artifact. GitHub's artifact wrapper contains the inner `GaggiaFlasher-Windows-x64.zip` and its SHA-256 checksum. Extract the inner ZIP. Keep the entire app folder together and run `GaggiaFlasher.exe`.

The build runs the included console validator tests first, then publishes a compact Windows x64 application and bundles the official Espressif executable. The default compact distribution requires **Microsoft .NET 10 Desktop Runtime (x64)** installed once on the PC; download it from https://dotnet.microsoft.com/download/dotnet/10.0 (choose Desktop Runtime, not just the base .NET Runtime). No separate Python is required. For a PC without that runtime, manually run the GitHub workflow on `esp32-flasher` with the `portable` option enabled. The portable build bundles .NET and is larger. Both modes use English UI resources, exclude non-English .NET satellite assemblies and omit debug symbols. They retain the complete official esptool distribution. `size-report.json` in the Actions artifact reports exact app, tool and ZIP sizes; `build-info.json` inside the distribution identifies its mode. Windows-provided dialogs and OS errors can still use the system language. Windows USB serial drivers may be required. No administrator permission is needed for the application itself. Local passive packages are checked for structure and integrity, not a preapproved binary hash. Runtime and web releases retain independent public GitHub release verification. The workflow does not publish a flasher release or upload any firmware to hardware.

To build locally, install a .NET 10 SDK and PowerShell on Windows, then run `pwsh -File windows-flasher/build-windows.ps1` from the repository root. Choose a different `-Output` directory for subsequent builds; add `-Portable` for a self-contained distribution. Alternatively open `windows-flasher/src/Gaggia.Flasher.csproj` in a Visual Studio version supporting .NET 10, build, and locate the official esptool v4.9.0 executable through the app's button. Upstream: https://github.com/espressif/esptool/releases/tag/v4.9.0. The bundled version is deliberately matched to the validated v4 CLI; a v5 binary is not accepted.

## Build fix: GitHub API rate limiting

The build step passes the automatically issued, read-only `github.token` as `GITHUB_TOKEN` to authenticate the pinned esptool release metadata request. No personal token or new secret is required for GitHub Actions. The token is not sent to the asset download, bundled in the app, or printed. The existing upstream digest (when available), HTTPS download and executable version checks remain unchanged. For optional local builds, the script can use an existing `GITHUB_TOKEN` environment variable, or make an anonymous request if it is absent.

## Flashing

1. Connect the original ESP32 (4 MB) development module via USB only, disconnected from all machine/adapter wiring, sensors, actuators and mains.
2. Open the application, choose COM port, and select **Check operational builds**, **Historical USB releases** or **Open ZIP / verification report**. For a web test, choose the Web USB Candidate asset, not the runtime bench, source or diagnostics ZIP. Runtime and web ZIPs retain the official release digest, sidecar and gate verification; this is per-release validation, not a fixed version allowlist. Local passive packages are not authenticated by their self-declared hashes: only use a trusted package.
3. Keep Preserve user data checked for an existing compatible layout. It reads back the bootloader and partition table, requires exact matching bytes and writes only OTA selection and app0. This does not guarantee firmware data-schema compatibility. Back up data before flashing. On a new isolated test board, or when intentionally installing a changed layout, uncheck Preserve user data after reviewing the effects. Full firmware write is not a full-chip erase; existing data may become inaccessible.
4. Choose Flash ESP32, check the detected chip, flash size, port and MAC, and confirm. Do not swap boards. All four normal write offsets are 0x1000, 0x8000, 0xe000 and 0x10000. No force, unattended flashing or automatic full-chip erase. esptool must report successful region verification and matching MAC. Check boot logs after flashing.

## Compatibility and verification

The flash package must be a flat archive with a supported schema, manifest, composition evidence, README and four binary images. Each binary is checked against its manifest SHA-256 and size. The partition table must match its manifest, have a valid MD5, contain non-overlapping, aligned, unencrypted regions within 4 MiB, and include an OTA selection partition at 0xe000 and app0 at 0x10000 large enough for the actual firmware. The initial OTA selector is checked for app0 selection. The physical board must still be original ESP32 with 4 MB. Release metadata and inspected application bytes must agree for web packages; the number and contents of source dependency hashes are not a compatibility requirement. The existing manual production verification and automatic operational build workflows remain untouched. The existing public repository and tag/package protocols remain in use. This is not a general-purpose flasher for arbitrary layouts or chips.

## Verification status for v1.9 source

Added regression cases for full and fast verification reports, duplicate and oversized summaries, source and preview recognition, mixed report/binary rejection from the flash path, bounded inspection and unchanged historical ZIP bytes. The v1.9 C# test program and Windows build have not been run locally because .NET is unavailable. The existing Windows workflow runs the validator before packaging.

## Historical v1.8 verification status

The supplied complete handoff contained v1.7, which was used as the flasher baseline. The latest RC10 CI Fix2 source was inspected to confirm its asset naming and partition format. New C# regression cases cover changed dependency manifests, new versions, current and future synthetic web packages, wrong proof, wrong offset, overlap and application overflow. Existing tests were updated only where they had enforced the deleted version locks. The Windows build workflow runs the entire included validator test program before publishing. The local environment has no .NET SDK and cannot download it; the C# tests and Windows executable compilation have NOT run. No hardware flashing or GitHub build was performed. Build and test this source through the existing flasher branch workflow before use.
