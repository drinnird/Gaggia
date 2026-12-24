# Gaggia Windows Flasher v1.1.1

The compact main window reserves the remaining vertical space for the serial console. USB controls occupy three content-sized rows, and networking occupies a single row. The console expands with the window. Flashing, package validation and release discovery are unchanged.

## Use

Download the latest Windows x64 ZIP from GitHub Releases and extract the whole application folder. Run `GaggiaFlasher.exe`. Automatic GitHub builds are compact and include official esptool v4.9.0, and use a small launcher that checks for the .NET 10 Desktop Runtime (Windows x64). If it is missing, click **Download and install** in the first-launch dialog. The launcher downloads the official Microsoft installer from the matching Gaggia GitHub release, installs it (Windows may request administrator approval), checks that the runtime is now available, and opens the flasher automatically. No GitHub sign-in, token or manual DLL copying is required. If a restart is necessary, reopen the flasher after restarting. On later launches, the installed runtime is reused without downloading anything. The optional portable build includes that runtime. No separate Python or esptool installation is required.

1. Connect the original ESP32 with 4 MB flash via USB, disconnected from the espresso machine and adapter wiring.
2. Select the COM port and click **Check operational builds**. Select the newest version and click **Download**. No GitHub login or personal token is required. Alternatively select **Open local firmware ZIP file...**.
3. Keep **Preserve user data** enabled for a compatible routine upgrade; uncheck it for a blank board or after a complete erase.
4. Click **Flash ESP32** and review the normal flash confirmation. After flashing, use **Configure Wi-Fi via USB** for first setup or changing networks. Only the Wi-Fi SSID and password are requested. If necessary tap EN/RESET while the utility probes the board. The new firmware keeps existing identity and records when changing networks.
5. In **Networking**, click **gaggia.local** to open http://gaggia.local/. If discovery fails, use the actual IP printed in the serial console. **USB Operations** contains COM selection, baud, flash, preserve, erase and monitor controls. Save/Clear log sit immediately above the serial console. No owner password or certificate approval is required for HTTP.

**Erase entire flash...** intentionally removes all flash contents, including firmware, bootloader, filesystem, Wi-Fi, settings, profiles and calibration. Confirm only when you mean to reset the entire board. Reflash with Preserve user data unchecked; the new firmware initializes erased LittleFS automatically. Configure Wi-Fi afterward.

Use the password-free HTTP dashboard only on a trusted local network, not with internet port forwarding. Physical commissioning and machine interlocks are unchanged.

## Build and releases

Extract this source at the repository root on `esp32-flasher` and push the branch. The Windows workflow runs its validator and builds a compact Windows x64 ZIP automatically, then publishes it to GitHub Releases with a unique `gaggia-flasher-v1-<run>-<attempt>` tag. The operational firmware branch uses its own workflow and release tags. Both keep Actions artifacts. The flasher lists only operational release assets, including earlier compatible operational packages. No new personal tokens or secrets are required; GitHub Actions uses its built-in token to publish releases.

Local build: install .NET 10 SDK and PowerShell on Windows and run `pwsh -File windows-flasher/build-windows.ps1`. Add `-Portable` to bundle the .NET runtime, or select `portable` when manually dispatching the GitHub workflow. Unused Espressif command executables are excluded from both variants, while shared dependencies and notices are retained. The size report in Actions measures the app, tool bundle and download ZIP. Select an unused output folder with `-Output` if needed. The existing image checksum, flash-layout and device checks are retained. Windows compilation and actual device operations have not been run in the source-preparation environment.

## Runtime installer distribution

Compact releases publish the official Microsoft x64 Desktop Runtime installer as a separate asset, not inside the flasher ZIP. The build reads the official .NET 10 release metadata and verifies the installer SHA-512; the small Windows .NET Framework launcher embeds that release asset URL and hash. Local non-CI builds use the corresponding official Microsoft URL because they have no GitHub release tag. The compact distribution targets Windows 10/11 x64 with the built-in .NET Framework. The launcher tests run during the Windows build; a real missing-runtime installation should also be tested on a clean Windows VM. Portable builds remain self-contained and do not need a launcher or installer asset.

## ESP32 v1.1 and future compatible builds

The firmware branch publishes `Gaggia-operational-firmware.zip` with the stable `gaggia-local-operational-build-v1` manifest and 4 MB ESP32 geometry. Existing v1 flasher releases already support this format and the outer Actions wrapper. The v1.1 flasher recognizes versioned operational release tags without a version allowlist, labels reviewed/diagnostic packages accurately and identifies current source and diagnostic archives as read-only. Future builds using the same schema, chip and layout need no flasher change; a new schema or flash layout must be explicitly supported. Hardware qualification is not implied. The release tag uses `gaggia-operational-v1-<run>-<attempt>` for compatibility with installed v1 flashers.
