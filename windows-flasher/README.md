# Gaggia Windows Flasher v1

## Use

Download the latest Windows x64 ZIP from GitHub Releases and extract the whole application folder. Run `GaggiaFlasher.exe`. Automatic GitHub builds are portable and include the .NET runtime and official esptool v4.9.0.

1. Connect the original ESP32 with 4 MB flash via USB, disconnected from the espresso machine and adapter wiring.
2. Select the COM port and click **Check operational builds**. Select the newest version and click **Download & validate**. No GitHub login or personal token is required. Alternatively select **Open local firmware ZIP file...**.
3. Keep **Preserve user data** enabled for a compatible routine upgrade; uncheck it for a blank board or after a complete erase.
4. Click **Flash ESP32** and review the normal flash confirmation. After flashing, use **Configure Wi-Fi via USB** for first setup or changing networks. Only the Wi-Fi SSID and password are requested. If necessary tap EN/RESET while the utility probes the board. The new firmware keeps existing identity and records when changing networks.
5. Open the serial monitor for the HTTP URL, then open the dashboard. No owner password or certificate approval is required for HTTP.

**Erase entire flash...** intentionally removes all flash contents, including firmware, bootloader, filesystem, Wi-Fi, settings, profiles and calibration. Confirm only when you mean to reset the entire board. Reflash with Preserve user data unchecked; the new firmware initializes erased LittleFS automatically. Configure Wi-Fi afterward.

Use the password-free HTTP dashboard only on a trusted local network, not with internet port forwarding. Physical commissioning and machine interlocks are unchanged.

## Build and releases

Extract this source at the repository root on `esp32-flasher` and push the branch. The Windows workflow runs its validator and builds a portable Windows x64 ZIP automatically, then publishes it to GitHub Releases with a unique `gaggia-flasher-v1-<run>-<attempt>` tag. The operational firmware branch uses its own workflow and release tags. Both keep Actions artifacts. The flasher lists only operational release assets, including earlier compatible operational packages. No new personal tokens or secrets are required; GitHub Actions uses its built-in token to publish releases.

Local build: install .NET 10 SDK and PowerShell on Windows and run `pwsh -File windows-flasher/build-windows.ps1 -Portable`. Select an unused output folder with `-Output` if needed. The existing image checksum, flash-layout and device checks are retained. Windows compilation and actual device operations have not been run in the source-preparation environment.
