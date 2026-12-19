# WP60 RC4 - Consolidated integration candidate

Source checkpoint: WP60 RC3, with RC2 as the last validated on-device USB bench. This archive is a development source snapshot. It is not a production machine firmware or authorization to connect the ESP32 to the machine.

## Implemented and checked

- Operational service: the compile-only target has a periodic independent service task, with a bounded trusted-local prelaunch enrollment staging buffer and authenticated station/HTTPS lifecycle. Network enrollment is optional and denied until explicitly staged; staged credentials are cleared. No default credentials or automatic operational startup.
- Nextion: all legacy trigger identifiers are recognized. Quick favorite profile selection and boiler-page profile temperature edits are connected to the shared profile bank. Temperature reads use two bounded numeric queries, page and generation validation, range validation, and idle-only admission. Edits are RAM-only and require reselection. Unsupported actions produce explicit feedback rather than false success.
- Calibration: a bounded caller-owned capture recorder binds samples to session, stage, and ticket; validates count, timestamps, pressure and authorization; and seals a span for the existing wizard capture and verification path. Existing verified-storage and recovery-required behavior remains. No physical capture producer or pump authority is enabled.
- Adaptive: qualified learning reports can now influence the following flow phase in the shadow brew execution path. The pressure restriction, stop rules and fault handling remain authoritative. The target is bounded and slew limited; invalid or expired evidence disarms adaptation for the shot and returns to the conventional recipe. Four end-to-end synthetic extraction tests exercise this path.
- Bench: preserve the three-task synthetic runtime, original reference traces, isolated AP and fixed release protocol. Correct RC3's stack composition assertion and update the exact source and inspector hashes. No separate network-only build or flasher revision is intended.

## Explicitly incomplete

The SDK probe still has empty setup/loop and is compile-only. Production boot, configuration restore, actual trusted provisioning, production web/Nextion startup, and full operational web workflows have not been verified or completed. Seven other legacy trigger actions and full menu/profile editing still lack complete bindings; boiler editing only covers profile temperature. Physical calibration requires an actual qualified hydraulic acquisition producer, pump authorization, validated persistence and measurements. Adaptive execution is shadow-only; no live physical calibration evidence or pump sink is authorized. The four previously unresolved indirect ISR call sites and all eight physical qualification stages remain open. TLS connection reuse is deferred. No actual ESP32 target build or physical test was run locally; the new SDK-only integration requires CI compilation. The flashable release, if CI passes, is still synthetic USB-only and cannot demonstrate the complete operational feature set. Do not flash the SDK probe or connect the bench firmware to the machine.

## Validation

See WP60-RC4-local-results.txt for captured local regression output. Full cumulative 71-stage CI and device verification remain pending. Flasher v1.3 protocol is retained; actual release acceptance remains subject to CI and its verification gates. No new flasher build required by the intended protocol.
