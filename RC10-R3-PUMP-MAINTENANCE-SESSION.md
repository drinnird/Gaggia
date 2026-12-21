# RC10 R3 - Pump maintenance session integration candidate

Cumulative source based on RC10 R3 Quick Pump Calibration. This increment integrates the existing counted-volume sequence, capture recorder, measurement API, candidate fitting and journal approval in a reusable one-session maintenance adapter. It is not an operational firmware release.

## Implemented

- `target/PumpMaintenanceSession.h`: single serialized local owner; explicit begin with reviewed policy and matching registry configuration, per-stage local readiness, capture of actual count/pressure boundary inputs, bounded distinct capture and fitting storage, and shadow demand withdrawal on unsafe conditions, failed capture, or cancellation. A service receipt is never actuator authority. No hardware access or fabricated production measurements.
- Service work is confined to confirmed output-off states. Verification plan preparation uses the existing candidate model handoff. Measurements use the existing authenticated ticket-bound API. A completed negative review remains readable, with no save eligibility or measurement authority; unsafe/aborted sessions detach the API.
- Explicit approved save is allowed only after a successful reviewed sequence and unchanged registry generation, with reviewed storage and idle output-off permits. Journal readback is required before publication. Rejected calibration and cancellation perform no durable writes. Ambiguous I/O retains the existing recovery-required policy.
- Included in SDK probe compilation source and in the existing WP49 consolidated sanitizer stage; no mandatory stage changes. The adapter is one-shot and needs a new instance per locally authorized session. It is a serialized integration seam, not a real-time multi-task controller/service implementation.

## Verification performed

- WP49 consolidated sanitizer suite passed, including 24 new host sessions (16 Quick, 8 Advanced) across 50/60/100/120-event paths, using the actual authenticated measurement API with synthetic count/pressure data. 12 successful explicit saves and reloads, 8 rejected reviews, 4 switch cancellation cases; tested denied early save, no local approval, missing readiness, stale ticket, unauthorized/duplicate measurements, overlapping capture buffers, and heater-inhibit guard.
- Existing WP49 quick/guided verification, journal corruption/torn-write, adaptive/pattern, API and JavaScript checks passed.
- WP48 capture/service sanitizer suite passed (24 coordinated/uncoordinated sequence sessions plus 1200 capture service sessions).
- SDK runtime source syntax compiled on host. No ESP32 build, target memory diagnostics, browser smoke test, or actual machine/Nextion test performed in this increment.

## Remaining

The production controller and service run on separate tasks. A qualified cross-task maintenance owner, real physical pump/solenoid grant and counted-actuation instrumentation, local Nextion readiness/approval events, actual NVS slots, runtime estimator replacement and WebUI launch remain to be connected. The adapter returns shadow demands only. The existing automated launch buttons remain disabled and the USB-test physical safety boundary remains intact. No operational pump authority or calibration qualification is implied. No flasher change. Do not connect isolated USB firmware to the machine.
