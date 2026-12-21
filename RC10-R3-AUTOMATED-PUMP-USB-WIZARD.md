# RC10 R3 - Automated pump wizard, isolated USB device-test candidate

Baseline: RC10 R3 Pump Maintenance Session source candidate. This cumulative source adds an interactive, simulated USB wizard. It does NOT complete operational machine integration. Do not connect the isolated USB firmware to a powered espresso machine. No physical GPIO/actuator grant is added.

## Testable workflow

Build the existing isolated passwordless USB candidate through the existing firmware CI. Open the device IP, then Control > Calibration. When the synthetic machine is idle and calibration storage is readable, Quick and Advanced are enabled. Use the on-screen instructions to prime, dispense, enter the measured amount (mL or g), and independently verify. The UI provides a clearly labeled simulated measurement and a fill button; neither is a real sensor reading. Quick uses one nominal 60 mL training stage and one 30 mL verification; Advanced uses 9 training stages and 3 verification stages. The new model determines verification counts. Previous and candidate model errors are calculated by the existing service on the same independent evidence. Accepted results require an explicit Save; rejected results cannot be saved. Cancel retains the previous model. The UI displays stage progress and verification results. Test storage uses two dedicated NVS keys in the gaggia-test namespace; the journal publishes the saved model after validated readback. It becomes the baseline for later simulated wizard sessions. This is not a change to the operational flow estimator. ESP32 NVS/reboot behavior must be tested on the target.

## Implementation

- `isolated_web/src/SyntheticPumpWizard.h`: single web-worker-owned simulation adapter, native PumpMaintenanceSession, counted deterministic synthetic delivery, authenticated ticketed actions, bounded work allocation, inactivity/idle cancellation, explicit save approval.
- `isolated_web/src/main.cpp`: authenticated test route, boot and worker polling. `TestPreferenceNvs.h`: separate test pump journal keys.
- `web/dashboard.html`, `dashboard.css`, `wizard_ui.js`, `dashboard.js`, `embed_dashboard.py`: responsive wizard UI with generated passwordless-only activation. Operational and other dashboard assets remain disabled. Existing manual calibration retained; standalone Verify Existing/Restore controls remain unavailable.
- `diagnostics/build_isolated_web.py`: reviewed dependency allowlist for the USB target.
- `target/test_synthetic_pump_wizard.cpp`: host regression exercises real fitter, capture and journal, memory-backed test slots and authenticated service; includes rejection, stale/duplicate tickets, early save, failed storage, cancel, nonidle and timeout.
- `web/test_automated_calibration_dom.py`: actual generated dashboard in Chromium against the native C++ simulated service. Full Quick and Advanced workflows, weight/volume input, verification, save, cancel and mobile layout. Browser transport is a test bridge, not an ESP32 HTTP server.
- New tests attached to existing WP49 and browser CI stages, not new mandatory stages.

## Verification in this environment

Passed: C++ ASan/UBSan/float-cast-overflow synthetic service tests (4 successful Quick/Advanced x grams/mL sessions and save/reload; failure and cancellation scenarios), full Chromium workflow for both modes, wizard/dashboard JavaScript regressions, isolated source/package guard fixtures, generated asset/CSP verification. No ESP32 toolchain or connected hardware; no firmware binary or physical operation is claimed. The complete CI suite has not run. Target RAM/flash/stack margins and HTTP transport behavior remain to be checked.

## Operational work not completed

Real pump/solenoid grants with brew switch released, controller-owned maintenance state and locally confirmed physical readiness, real line event/pressure/temperature guards and bounded stop behavior, operational journal/NVS binding and safe live estimator replacement, actual Nextion firmware/display synchronization. These require an integrated physical controller path, not the USB synthetic guards. The operational wizard launch remains disabled. Do not use the synthetic measurement fixture as a physical calibration. The existing startup fill does not qualify the new maintenance operation. No changes to the independent Windows flasher.
