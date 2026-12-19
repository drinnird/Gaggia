# WP60 RC8.4.2 - combined extraction dashboard

**Cumulative source candidate; GitHub target compilation and device verification pending. Not operational machine firmware.**

## What changed

- Removed HPWR from the visible settings menu in the actual embedded asset and offline preview. Seven selected legacy reference preferences remain; default brew temperature is still the only native writable machine setting. No controller parameter, physical authority or original audited STM32 source changed. Scale factors, pump/electrical engineering fields, RGB, lighting, and main/brew dividers remain hidden. Automatic frequency and internal scale management remain requirements, not newly implemented functions.
- Combined extraction chart defaults to pressure, thermocouple temperature, estimated flow and estimated yield; optionally overlay logical pump demand and estimated water. All six fields are from the existing trace API. Each has its own labelled vertical range and common elapsed-time axis. No simulated target or heater curves are added to the device UI. Missing readings and recorded gaps break lines, observed phase changes are indicated, and the inspection slider displays the exact sample (not interpolated). Follow latest or switch to the existing four separate charts. No additional polling or control requests.
- Embedded dashboard regenerated with exact CSP hashes. Existing native fixture GCC name fix retained. Browser, JavaScript and isolated-package tests expanded; existing 71 required diagnostic stages and publication gates retained. The candidate version and AP identity change, but the USB-only protocol, partition layout and no-output boundary remain unchanged.
- Offline preview is synthetic, in browser memory only. All legacy reference settings except default brew temperature remain non-writable in the embedded device dashboard. Actual scale, heater trace/targets, permanent storage and commissioning are still pending.

## RC8.4 foundation

The complete existing embedded dashboard now has a separate ESP32 test composition. It uses the actual C++ HTTP parser, owner login, session/CSRF checks, catalog, profile editor, profile selection, favorites, settings mailbox, community profile inspector, telemetry and trace APIs, rather than the offline preview's JavaScript mock. The live values and recorded shot are deliberately synthetic. The physical calibration service explicitly reports unavailable. There is no machine driver, real sensor, GPIO output, station network, production commissioning or permanent storage adapter in this composition. Edits are RAM-only and are lost on reset. Per-boot AP and owner passwords and the self-signed P-256 TLS certificate are temporary test credentials, not a production credential storage solution. Wi-Fi uses RAM configuration. Actual target behavior, heap and task stack are not yet verified.

The host fixture additionally exercises the existing POSIX journal with a local harness-only synthetic maintenance permit; there is no corresponding HTTP save permission or target persistence claim. This tests recovery, not actual ESP32 flash, protected credential storage or physical maintenance permission.

## Build using GitHub Actions only

1. Apply the entire cumulative source ZIP to the existing `esp32-firmware` branch, including `.github` and the updated source lock. Preserve repository history and do not replace the default branch. Use the existing GitHub workflow, not the legacy root firmware build.
2. Make one intentional head commit `[release-build] WP60 RC8.4.2 Combined Extraction Dashboard` and push, OR use workflow dispatch if available on the `esp32-firmware` branch. Do not trigger both. No local PlatformIO, Python, or new installation is required for the project owner.
3. The existing workflow runs browser tests against native services, source and synthetic rejection checks, the existing 71 mandatory diagnostics (conservative exact reuse only), old bench target inspection and separate RC8.4.2 target compilation/inspection. The new candidate is built in an exact allowlisted temporary tree with the same pinned SDK, checked against its own layout, source and binary evidence. The publishing job revalidates both packages and their diagnostic evidence. A failed check blocks publication. The existing offline browser preview is also an Actions artifact.
4. After a successful run, inspect the diagnostics and download `Gaggia-WP60-RC8.4.2-Web-USB-Candidate.zip` from the GitHub prerelease Assets, with its SHA-256 sidecar. This is the **new** image; `Gaggia-WP54-Runtime-USB-Bench.zip` remains the old RC8.3 read-only bench and retains the old protocol. The SDK probe is compile-only and is never published as firmware. Do not download the outer Actions wrapper as a flashable ZIP.

## Isolated USB device test (only after successful target verification)

**Only an original 4 MiB ESP32, powered solely by USB and completely disconnected from the espresso machine, adapter, mains, sensors and actuators.** The package overwrites bootloader, partition table, OTA selection and application. It has a different 1.75 MiB app-slot layout and `wp60-web-usb-candidate-v1` protocol; compatibility with the user's independent flashing utility is unknown. Verify it supports this exact manifest/layout and validates the checksum before any manual flash; if it does not, stop. Do not bypass a flasher rejection, use automatic erase, or flash the machine. No flashing commands are provided.

With a compatible utility and a verified candidate, use your existing local USB serial console at 115200 baud to observe the `GAGGIA WP60 RC8.4.2 WEB USB CANDIDATE - MACHINE DISCONNECTED` identity, `SSID`, temporary `AP_PASSWORD`, `OWNER_PASSWORD`, `URL` and `CERT_SHA256`. The AP is `Gaggia-RC842-Web-USB`, with a single client, HTTPS only at `https://192.168.4.1`. Independently compare the browser-presented certificate's SHA-256 fingerprint with the local serial value before trusting that particular certificate or entering the password. Do not permanently disable certificate validation. If your browser or existing utility cannot verify the certificate identity, stop rather than enter credentials. Credentials and fingerprint change on every boot. Do not publish serial output containing passwords; redact those lines in reports. If a `WEB_USB_FAILED` line appears, report it and do not continue.

## Device acceptance checklist

| Test | Expected outcome (not yet tested on device) |
| --- | --- |
| Boot/console | Identity, new temporary credentials, fingerprint and health reports; no failure line |
| AP and HTTPS | Password protected AP; HTTPS only; correct certificate fingerprint; no machine connection |
| Login | Wrong owner password rejected; correct one opens dashboard; logout revokes session |
| Live extraction | Synthetic pressure/temperature, estimated flow/yield, optional logical pump demand and estimated water. Combined graph, independent scales, curve toggles, shot inspection and separate view; prominent USB-only banner |
| Profile library | Create, edit, reorder, import/export native JSON, select saved revision, favorite, delete; cancel logout with an unsaved draft; export before reboot |
| Community inspector | Preview/report only; no hidden activation |
| Machine settings | Apply to synthetic idle controller; never touches physical heater/pump |
| Calibration | No locally authorized calibration session; no actual calibration |
| Reconnect | Old sessions invalid; login again |
| Reset | New AP/owner credentials and certificate; prior RAM-only edits lost as designed |
| Health | Observe free internal heap, stack high-water mark, TLS and completed request counts; no resets or failures |

Report exact run/attempt, ZIP checksum, browser, failed action, and redacted health output. This is a test plan, not hardware qualification.

## Remaining release work

RC8.4.2 deliberately prioritizes web testing and does not implement the protected-store adapter, actual ESP32 profile/settings persistence, trusted local commissioning, production certificate lifecycle, permanent Nextion save/default/reset, scale integration, real telemetry or physical safety qualification. RC9 must incorporate device findings and close those integration gaps under reviewed authority boundaries. RC10 remains the supervised qualification candidate. The earlier three-run objective is not guaranteed; do not call this a complete machine release.
