# RC10 PCBv3a peripheral startup integration

**Status: source only; not operational or flash-qualified.** This update is cumulative from RC10-PCBv3a-Calibration-Source.zip. Target: Classic Pro / PCBv3a / Rev-B / ESP32-WROOM-32 or 32D / NX3224F028. No new pin mapping, calibration values, electrical assumptions or protection thresholds were introduced.

## Implemented in the hardware-facing runtime

- The existing hardware acquisition task owners now have an explicit startup entry in the SDK project. The optional `esp32-wroom-peripheral-commissioning` environment initializes the USB serial port, checks the actual flash size against the existing 4 MiB partition assumption, initializes the input mailboxes and brew/steam switch decoder, and releases the pressure and thermocouple workers together only after both tasks have been created.
- Actual ADS1015/MAX31855 transaction receipts, sequence, timestamps, legacy-converted readings, switch state and task health are reported as bounded JSON over USB at 1 Hz. Failed, exited, stale or mismatched acquisition evidence is unavailable. A monotonic-clock fault stops reporting. The original authenticated web sensor endpoint uses the same serializer without changing its authorization rules.
- The ordinary `esp32-wroom-sdk-probe` still has an inert setup. Two retained link anchors make the new startup/report code part of the normal compile-only SDK verification and required link inventory. The optional acquisition environment is not a standard release asset, does not have a verified image or flasher compatibility, and must not be deployed to a connected espresso machine. No new SDK compilation was run.
- No controller, pump, heater, solenoid, zero-cross timer, Nextion transmitter, networking, or filesystem is started by the acquisition-only entry. It has no actuator backend. Physical calibration application remains disabled. The existing separate synthetic USB runtime remains unchanged.

## Verification actually performed

- WP18 task launch and boot policy: 2,592 boot permission/storage/enrollment/launch scenarios, 110 task startup and watchdog scenarios. New tests compile the actual startup/report source against host SDK stubs: flash-size rejection, launch-failure rejection, one-shot startup, report cadence, valid raw receipts, stale/mismatched/failed/exited suppression, and monotonic rollback passed under ASan/UBSan. No real sensor, ESP32 or UART was exercised.
- WP41 calibration and diagnostics: 4,096 ADS1015 codes, 16,384 MAX31855 codes, 2,000 synthetic reference fits, 256 diagnostic integrity combinations, existing replay and failure cases passed. The shared JSON serializer preserves existing web authorization and freshness rules.
- Development source lock 495 files and audited original Black Pill source verified. Mandatory 71-stage manifest byte-identical to input; synthetic release-gate 21 rejection cases and isolated package checks passed. This is not a claim that the 71-stage firmware build passed.

## Remaining blockers (not completed)

Operational startup and physical actuator sink, independent hardware interlock verification, actual calibrated sensor/pump model application, complete Nextion HMI/font assets and UART interaction, executable factory profiles/online conversion, actual machine rinse control and remaining settings. The hardware identification is complete; no additional board photos are requested. No authorized GitHub Actions access, ESP32 SDK, Nextion Editor or physical machine is available here. No new firmware binary has been generated; the separate acquisition target is not a substitute for the user's requested full machine firmware.
