# GitHub-built firmware — WP53 isolated USB bench

This is an additive overlay for the dedicated `esp32-firmware` branch **after WP53**. Copy the ZIP contents into the repository root, including the hidden `.github` directory. Commit and push. Do not replace the existing `esp32-development.yml` diagnostics workflow or the original firmware sources. The new workflow automatically builds on every push to `esp32-firmware`, without a paths filter. Each successful build automatically publishes a uniquely tagged prerelease. It can also be run manually from Actions when GitHub has the workflow on the default branch; select `esp32-firmware` as the branch. If the workflow is not available for manual dispatch, the initial push still triggers it.

## Download

1. Open Actions > **Gaggia WP53 Passive USB Bench Firmware** > successful run > Artifacts.
2. Download `Gaggia-WP53-Passive-USB-Bench-<run ID>-<attempt>` and extract it. Inside are `Gaggia-WP53-Passive-USB-Bench.zip` and its `.sha256` sidecar. The outer Actions artifact is itself a ZIP. Your flashing utility should use the inner ZIP, not the outer wrapper. Actions artifacts have 30-day retention; access through the GitHub API requires appropriate credentials. Do not embed a personal access token in browser code.
3. For direct, versioned download links, open the repository Releases page. After every successful build on `esp32-firmware`, the publishing job automatically creates a unique **prerelease**, not a production release, with the same ZIP and checksum as assets. No manual publish checkbox is needed. The tag includes the run ID and attempt number and points to the exact compiled commit. Prereleases do not replace the repository's stable Latest release. It requires repository settings/token permissions to allow release creation. The run summary contains the exact URL. A repository can alternatively upload the verified artifact's two files manually to a prerelease.

Direct asset URL template (replace placeholders, do not treat as a live link):

```
https://github.com/OWNER/REPO/releases/download/gaggia-wp53-passive-RUN_ID-ATTEMPT/Gaggia-WP53-Passive-USB-Bench.zip
```

Public repository assets can be downloaded publicly; private assets require appropriate authenticated access. A prerelease is not a stable/latest production release; select the exact tag. Do not automatically upgrade to a newer asset without explicit selection.

## Flash utility contract (schema_version 1)

The inner ZIP contains `manifest.json`, `composition-evidence.json`, `README.txt`, and four binary files. The packager validates the layout against the actual PlatformIO `FLASH_EXTRA_IMAGES`, app offset and generated partition table. The pinned esp32dev board is original ESP32, 4 MiB flash, DIO, 40 MHz. For this composition only:

| File | Hex offset | Decimal offset |
|---|---:|---:|
| bootloader.bin | 0x1000 | 4096 |
| partitions.bin | 0x8000 | 32768 |
| boot_app0.bin | 0xE000 | 57344 |
| firmware.bin | 0x10000 | 65536 |

`manifest.json` contains `kind`, `chip`, `flash_size_bytes`, `flash_mode`, `flash_frequency_hz`, `monitor_baud`, `machine_firmware`, `hardware_qualified`, `requires_isolated_usb_module`, `automatic_erase`, `source_commit`, run identity, partition map and `parts[]` entries (`path`, integer `offset`, `bytes`, `sha256`). All images are built/downloaded by the workflow from the pinned packages. No firmware binary is embedded in this overlay. Use the manifest values, verify the ZIP sidecar and each individual part, reject unknown kinds/schema, missing/duplicate filenames, mismatched chip or flash capacity, overlapping/out-of-range images, and unsafe archive paths. Hashes provide integrity, not independent cryptographic publisher authentication; obtain the asset from the intended repository/tag via HTTPS. The new workflow contains no upload/erase/device commands. A prerelease is created automatically only after the dedicated build and packaging job succeeds and the downloaded ZIP checksum passes. The build has read-only repository permissions; only the publish job has contents write permission. Failed builds never publish. There is no workflow concurrency group that could discard queued branch pushes. GitHub repository/organization policies, billing and runner availability still apply.

## Scope and qualification

The two bench sources and the composition inspector are locked to their exact SHA-256 values from WP53 GitHub run 50238071348-1 (63/63 passed). The existing diagnostic workflow remains separate; a successful standalone build does not indicate a successful new cumulative machine-control run. The packager checks source hashes, expected layout, image headers, partition MD5 and bounds, and the existing ELF composition evidence. Local synthetic fixtures pass, but the updated automatic-release workflow has not yet run on GitHub. Target build and end-to-end packaging need confirmation. The original WP53 diagnostic bench build passed but did not export its binaries; this workflow recompiles the same source, not necessarily a byte-identical application image. No device test was performed.

**Only use the eventual binary on a standalone, original ESP32 module powered solely by USB, physically disconnected from the machine, adapter, mains, sensors and actuators.** This is not operational firmware. Bootloader/framework initialization is not proof of safe connected pin states. Flashing replaces the existing bootloader, partition table, OTA selection and app and can make existing flash data inaccessible. Back up any required data, explicitly confirm the selected device and package, and never automatically erase or flash. Do not flash the full SDK probe. Sensor, switch, physical timing, Nextion, actuator, calibration and adaptive control qualification are separate future gates.

## Automatic release Fix 2 — isolated source staging
Run 135788137425 stopped at the pre-build source inventory check; the logs do not list the actual unexpected or missing files. This overlay restores the three exact original WP53 files (two bench sources plus inspector) and stages only the two SHA-256-locked bench files into a fresh runner-local directory. It logs checkout inventory and excluded files, rejects missing/changed/symlinked locked files and an existing staging directory, and retains the original strict source and ELF checks. No checkout extras are compiled. Automatic push trigger and prerelease publishing remain unchanged. Extract at repository root, commit and push to esp32-firmware. Local synthetic validation is not a target build. Standalone USB bench only.
