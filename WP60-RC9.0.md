# WP60 RC9.0 — shot data and storage acceptance (source candidate)

This is the first RC9 development checkpoint, NOT the completed machine integration candidate. It builds on the supplied RC8.4.4 source. No RC8.4.4 build logs or device acceptance results were supplied for this increment. The previously observed RC8.4.3 boot and earlier successful RC8.4.2 target build do not qualify this source.

## New functionality

* Save the fully fetched available trace window as JSON or CSV; retain exact ordinal strings in JSON, state, source label, missed sample count, late-start flag, null readings and gap markers. A window can be partial (e.g. ring overwrite or a running shot); no claim of a complete shot or measured scale data. No write to the ESP32 for exports.
* Capture the available window as a reference or load a saved JSON file (maximum 256 KiB, 768 samples). Validate schema, cursor bounds, finite numeric readings, chronology, phase and gap fields before display. Files are not authenticated measurements. A dashed reference shares each series scale with the current trace; it is not a programmed target. The reference is browser-session memory only; save JSON to keep it across browser restarts. CSV can be analyzed separately, not imported as a reference.
* While Machine settings is visible, poll read-only runtime durability status approximately every five seconds and refresh after a controller receipt. A RAM acceptance does not establish flash durability. Existing profile/settings journals and Wi-Fi test record unchanged.
* No new tool installation for the owner. The same 71-stage release gate, existing direct-origin browser verification, and separate source/binary inspection remain in GitHub Actions. The flasher v1.7 source supports the exact new 64-file source closure and retains previous release evidence checks.

## What remains before machine integration

| Area | Current source evidence / open gap |
| --- | --- |
| Brew temperature | MachineSettingsApi + BrewSettingsMailbox and BrewSettingsJournal; synthetic persistence adapter still needs reboot/reflash device acceptance. |
| Other visible settings | Steam target is in ThermalSettings but not mutable through the existing settings API; offset, warmup, brew delta, prefill, home behavior and LCD sleep lack verified end-to-end writable mappings. Remain disabled in embedded dashboard. |
| Engineering settings | HPWR, dividers, lighting, scale factors and frequency selector remain excluded from the user menu. |
| Nextion | LegacyHmiInput, HmiMainProfile, HmiSelectionBridge support bounded profile interactions and read-only save status. Host persistence/service test passes. No physical Nextion adapter exercised by this isolated web image. |
| Scale | ShotEstimator and LiveTelemetry expose estimates, not actual scale measurements. Automatic tare establishes zero, not gain; hardware identification and validated measurement calibration are still needed. |
| Line frequency | ShadowPump uses FrequencyQualifier. Physical detector behavior and timing/independent protection still require reviewed qualification. |
| Graph targets and heater | TracePoint/MonitorApi have no verified target or measured heater-power field. No fabricated overlays added. |
| Persistent shot history | Export files are now possible; no automatic onboard multi-shot history database. |
| Network | RC8.4.4 dual protocol, captive portal and opt-in test Wi-Fi storage carried forward; no physical RF, retention or production credential protection claim. |
| Physical control | No new machine drivers or output authority. Keep all independent electrical, pressure and thermal protection and qualification gates. |

## GitHub and isolated device test

Firmware branch `esp32-firmware`, commit `[release-build] WP60 RC9.0 Shot Data and Storage Acceptance`. Flasher branch `esp32-flasher`, commit `Windows Flasher v1.7 - RC9.0 Compatibility`. Build both through their existing workflows. After full verification, select the flat release asset `Gaggia-WP60-RC9.0-Web-USB-Candidate.zip` using v1.7. Preserve mode only if its existing bootloader and partition preflight passes. Same approved web partition layout and storage format; persistence must still be tested. Source ZIP is not flashable. No build dispatched from this session.

USB-isolated original ESP32 only, physically disconnected from all machine, adapter, mains, sensor and actuator wiring. Same fallback SSID `Gaggia-RC844-Web-USB`, HTTP/HTTPS at 192.168.4.1. Passwordless synthetic interface; credentials sent over HTTP and remembered Wi-Fi data are unencrypted, so use a separate test network. No operational machine use.

Acceptance: check HTTP/HTTPS, scan/join/fallback and reboot recovery; create/edit a synthetic profile and brew temperature, wait for read-only verified storage status, reboot and check values; repeat after a compatible preserve-mode update; wait for all samples, export JSON/CSV, capture/load a reference, compare and clear, inspect gaps. Record heap and stack logs and actual GitHub results. Never infer physical safety from synthetic tests.
