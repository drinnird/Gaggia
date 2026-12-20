# PCBv3a calibration capture integration

Status: source-only; not an operational image. This revision extends the existing `esp32-wroom-peripheral-commissioning` environment (no new environment) with a local USB calibration workflow driven by the existing ADS1015/MAX31855 acquisition tasks. Target hardware remains Classic Pro / PCBv3a / Rev-B / original ESP32 / NX3224F028. Original STM32 firmware and pin mapping unchanged.

## Local commissioning interface

The existing 115200-baud USB report stream now accepts bounded newline-terminated ASCII commands. Use only an isolated low-voltage fixture, with machine/mains and actuators disconnected. Independent references and acceptance criteria must be supplied by a qualified fixture owner; the firmware does not generate pressure or heat. No calibrated coefficient is applied or stored by this acquisition path.

- `CAL RESET P` or `CAL RESET T`: select pressure (bar) or temperature (degrees C) and clear previous evidence. Cannot reset during capture.
- `CAL POINT <reference>`: collect 16 distinct post-command receipts at the existing sensor acquisition cadence, after the independent reference is stable. Three ascending, nonoverlapping reference points are required per sensor. Wait for the JSON point result before submitting the next reference. Collection timeout: 10 seconds. The broad raw-code/reference bounds are capture limits only, not qualified operating limits.
- `CAL CANCEL`: cancel the pending point; previously completed points remain.
- `CAL FIT <minReferenceSpan> <minInteriorFraction> <minSlope> <maxSlope> <maxResidual> <maxAbsOffset>`: run the existing three-point fit, including middle-reference and worst-sample residual checks. The acceptance criteria must come from independent calibration qualification. All results are explicitly `applied:false`; acceptance is of the fit against the supplied criteria, not of machine safety or readiness. A fit cannot be requested before all three points complete.

Capture rejects held brew/steam switches, input faults, failed/exited acquisition tasks, invalid receipts, backward sequences and timeout; repeated publications do not count. A temporary mismatch between separately published acquisition and diagnostic mailboxes is not accepted as evidence. The USB loop has a 64-byte receive budget per iteration and discards oversized lines. Raw sensor reporting and existing conversion remain unchanged. No remote calibration write or actuator action added.

## Actual verification

Existing WP18 and WP41 host suites passed. The test compiles the actual commissioning source against SDK stubs and exercises the full serial-command/receipt/fitting path for both sensors with 96 synthetic receipts across six reference points, duplicate polls, malformed commands, held switch and timeout. The earlier fit, raw decoder and diagnostics regression tests also passed. No actual ESP32 compilation, sensor acquisition on physical hardware or connected-machine tests occurred.

## Open work

This does not complete the user's requested operational end-to-end firmware. Calibration coefficient application and persistence, pressure/temperature/pump qualification, actuator startup and backend, final HMI/TFT and UART, factory/online profile execution and rinse/operational settings remain outstanding. The ESP32 SDK and Nextion Editor are absent; GitHub access was previously unavailable. No paid build was consumed. Do not flash the acquisition-only target onto the connected machine. No new binary or compatible flasher was produced.
