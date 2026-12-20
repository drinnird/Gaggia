# RC10 PCBv3a hardware integration update

Confirmed by owner: Gaggia Classic Pro, Gaggiuino PCBv3a, Rev-B ESP32 adapter, ESP32-WROOM-32D / ESP-WROOM-32 dev boards, Nextion NX3224F028 Discovery 320 x 240. Reuse existing Rev-B pin definitions. No further PCB photo requested. Existing project logical mapping is not a physical electrical sign-off. Flash capacity, sensor supply/reference, actual signal polarity and independent safety remain to be physically qualified.

## Actual source changes
The hardware-facing acquisition worker now captures raw receipts from the same ADS1015 and MAX31855 transactions as the existing controller samples, publishes them in bounded single-element diagnostic queues, and exposes the latest matching-sequence samples through authenticated GET /api/v1/calibration/sensors. Invalid, stale, mismatched and future readings are unavailable. The web calibration page has a Read sensors button; synthetic dashboards hide the sensor-reading section. No new bus transactions, no alteration of conversion equations or protection thresholds. Diagnostic freshness bounds match the existing fixture; not a qualified operating envelope. Diagnostic timing overhead on ESP32 remains unmeasured. The sensor read button shows a snapshot, not live values. A read does not authorize calibration or hardware actuation.

The existing three-reference pressure and temperature evaluator, pump delivery review, pattern evaluation, and local wizard remain intact. Actual physical capture, approved application and persistent sensor calibration records are not yet implemented; a measured reference and locally qualified maintenance/actuator inhibit are required. Existing raw temperature offset and pressure transfer from the legacy source are not proof of calibration. Do not auto-apply synthetic coefficients or alter independent protection limits.

## Verification in this revision
- WP41: original decoder equivalence and capture/fit tests plus 256 sensor diagnostic integrity combinations, access/method/output capacity and freshness checks passed under ASan/UBSan.
- Wizard JS: diagnostic presentation and malformed-response rejection, existing measurement and snapshot tests passed.
- WP34: dashboard JS and C++ regression and clock projection passed; generated asset/CSP hashes verified.
- WP18: task launch/operational boot tests passed.
- Rev-B pin-map: 12 tests passed.
- Development source lock: 493 files verified; audited Black Pill source and 71-stage manifest unchanged. No target build run.

## Outstanding
The SDK probe setup remains empty, no physical actuator backend is present, and no ESP32 SDK or authorized GitHub access was available. No physical test or new firmware binary. This source change is a real partial integration of sensor data into the hardware-facing service, not feature-complete calibration or machine operation. Nextion HMI/TFT assets, operational hardware boot/output, factory recipes and remaining feature integration are still open. Do not flash the SDK probe or connected machine. Retain the isolated USB and hardware qualification gates.
