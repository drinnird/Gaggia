# Development increment 02 - evidence and handoff addendum

Date: 2026-12-16. This addendum supersedes the hardware Rev A-only assumptions in the master handoff; the original remains a supported mapping. This is an incremental development package, not the completion of WP2 in the master roadmap.

## Verified inputs and hardware contract

The supplied build-5-1 archive identifies `fa92ccacad4749b980c0c201c5eb3f32d8bfc025`; the 15 earlier source hashes match the current uploaded baseline and the two new hashes identify the sketch and original profiler test file. The actual Rev B CSV was opened in this increment, not inferred from an earlier description. There are 102 pads versus Rev A's 92, nine changes to existing NC net labels, ten added pads, no changed coordinates of existing pads, and no changes to any of the 14 main GPIO signal assignments. The independent Rev B delta validator rejects incorrect nets, jumper bypasses, wrong coordinates, shorted supply labels and duplicate/missing pads. Both revision maps remain present and hashed. This is a logical contract check, not physical copper or assembly verification.

| Rev B function | ESP pad / GPIO | Motherboard pad | Isolation |
|---|---|---|---|
| Scale clock | J1.7 / 32 | J4.7 / PB0 | J5 |
| Scale data 1 | J1.6 / 35 | J3.16 / PB8 | J6 |
| Scale data 2 | J1.3 / 36 (VP) | J3.17 / PB9 | J7 |
| Expansion | J8.1 ESP_3V3; J8.2 GND; J8.3 GPIO33; J8.4 GPIO39 | none | leave unconfigured |

Leave J5-J7 open until low-voltage electrical qualification. GPIO35/36/39 have no internal pulls and are not 5 V tolerant; jumpers do not translate voltage. Verify scale supply/output/clock biases and existing open-drain topology before enabling the optional driver. Keep predictive scales operational; no automatic hardware detection required when disabled. The ESP 3.3 V net is independent of motherboard 3.3 V. All actuator bias and mains-isolation gates remain required.

## B02 phase-engine candidate

Source files: `lib/Common/profiling_phases.h/.cpp`, `src/gaggiuino.ino`. The legacy default global profile is empty when `PhaseProfiler` constructs and the original code forms an invalid reference. The original terminal recursive call can index past the vector. The pointer-based CurrentPhase also aliases vector elements and a ShotSnapshot whose lifetime may end.

The candidate owns phase and snapshot values, exposes `isValid()`, avoids empty access, replaces recursion with an advancing loop, latches completion, and preserves a terminal phase value for telemetry. Empty/shortened invalid profiles have no valid phase; a subsequent update does not resume them without reset. Ordinary reset with a populated profile behaves as before. Early global stops retain the actual active index (old code mislabeled it as last phase). Natural completion retains last phase data with elapsed phase time zero to satisfy the original test expectation; terminal targets are display-only and must not be used for actuation. The sketch candidate rejects out-of-range ramp indices and requests pump/valve off before final telemetry. Existing ordinary active-path order is unchanged. Empty invalid snapshots are not transmitted. CurrentPhase fallback is a zero-flow phase with index -1; never authorize outputs from a fallback phase.

Regression evidence: ordinary deterministic comparison of 100 profiles, 163 update instants each, 16,300 trace rows exactly equal, including phase index/time/target/restriction. Candidate edge tests cover empty construction, explicit reset, no automatic restart, final-phase repeat update, 1,024 immediate phases, copied phase/snapshot lifetime, early global stop and shortened vectors. Eight original test functions run with a narrowly scoped Unity-compatible assertion shim under ASan/UBSan. WP01 still reproduces the two bugs in the unmodified source. Full native PlatformIO/Unity tests and all five STM32 builds remain unexecuted in this environment. No active-profile immutable library/copy-on-select implementation or multi-core lock is included: legacy profile can still be rebuilt from Nextion page changes, and safe single-owner operation is required. Before D2, freeze the per-shot profile and predictive metadata, apply validated pending edits only at safe boundaries, and ensure no page/event alters running state mid-shot. The candidate sketch was checked for patch applicability only, not compiled. Blocking LCD/comms, pump OFF semantics and other defect paths remain open. This is a review patch, not a complete production fix.

New issue during call-site review: `lib/Common/mcu_comms.cpp::ProfileSerializer` reserves capacity without resizing the serialization buffer/vector before memcpy; raw architecture-dependent struct sizes and unvalidated packet lengths compound the risk. This is additional to B02 and B16. Do not enable the legacy companion protocol on ESP32. Develop an explicit validated codec and fuzz malformed/truncated/oversized payloads before any import/remote command is accepted. No change to the companion code in this increment.

## Pump simulation and timing contract

`PsmCore.h` and its earlier test retained: 404,000 steady-demand edge comparisons against an independent transcription of the legacy recurrence. `PumpTimingModel.h` is a **serialized, host-only event model** for the next hardware backend. It uses the prior accumulator, line classification (four rates, 32 intervals, provisional +/-5% qualification), provisional 80-120% runtime edge interval window, no fallback, pulse deadlines (legacy 6ms at 50/100 events/s; 5ms at 60/120), explicit authorization and bounded 30ms test lease, immediate logical cancellation, a latched fault, timer generation labels, separate interval/total commanded-decision counters. It rejects simulated timer arm failures and suppresses output when the full pulse cannot fit in the remaining lease. The 30ms lease and period tolerances are test candidates, not approved physical values; compare real detector traces before freezing them. A missing edge invalidates alignment and requires fresh qualification and explicit rearm. OFF continues divider progression with zero demand; no held on-decision is reused. Unqualified/fault states cannot generate a gate command.

161,600 timed decisions compared across 101 demands and four rates. Additional fault tests exercise early noise, stale timer labels, logical OFF, lost edges, authorization expiry, timer arm failure, invalid rates, and count exchange. The model's `advance()` represents ideal expiry and the event order is serialized. It does **not** prove real interrupt delivery, actual hardware gate width, atomic concurrent exchange or timer cancellation races. Counters measure authorized modulation decisions, not verified mechanical strokes. No real GPIO operations occur. The future driver must use an independently validated timer backend, verified interrupt-safe call graph and data, synchronized state/counter updates, bounded gate timeout, watchdog/authorization and independent electrical protections. Reconcile all command/timeout interleavings on target before D1. No code has been vendored from a floating GaggiMate branch; exact upstream PSM snapshots and license notices remain intake requirements. `pumpStopAfter` and `pumpPhaseShift` have definitions but no calls found in the inspected main firmware; their exact library semantics and other build target usage need review before exposing them. No claim that these APIs are implemented in the model.

## Platform decision gate

The separate `sdk_probe` is written for classic dual-core ESP32. Candidate pins PlatformIO espressif32 6.12.0, Arduino 2.0.17 / IDF 4.4.7, Xtensa toolchain 8.4.0+2021r2-patch5; checks exact core version, selected API declarations and GPIO capabilities. The SDK probe was not compiled in this environment (PlatformIO unavailable). The latest Arduino 3.x API must not be mixed with this branch; reassess a supported SDK before production networking. No UART/SPI/I2C/pump output configuration occurs in the probe. Next use an isolated build job or local developer machine to compile this without uploading. Record actual package hashes, memory budget and map. Choose the backend based on the exact SDK's interrupt/timer capabilities and source review; API signature matching is not evidence of IRAM safety.

## Actual test evidence

- Rev A checks: 92 pads, 11 mutation/contract tests passed.
- Rev B checks: 102 pads, 12 mutation/contract tests passed.
- B03: finite analytic zero-pressure limit at both frequencies; 2,400 ordinary points, maximum absolute difference 4.5e-8 mL/commanded activation; B04 invalid/range handling still open.
- B02: baseline sanitizer reproductions, 16,300 matching ordinary updates, candidate edge tests and eight original phase tests passed.
- PSM: 404,000 recurrence comparisons and 161,600 timed model decisions passed. These are host comparisons, not bench measurements.

Complete log: `wp02-host-test-output.txt`. Run commands in the package README. No embedded build, GPIO trace, deployment or changes to the live repository. All candidate corrections tested in temporary copies.

## Next increment (no physical deployment yet)

1. Execute the SDK compile probe; record package versions and build output, then freeze assets. If choosing a newer SDK, implement separate API probes and compare before adopting it. Preserve the existing offline STM32 workflow.
2. Continue WP1: B01 finite/stale sensor validity and removal of unsafe FP optimization, B04 pump model input validation and bounded integer conversion, B12 predictive weight and per-shot metadata ownership, codec bug above. Add golden test traces before changing filters or calibration. Keep all fixes as review patches until combined qualification.
3. Continue WP2: design actual timer + GPIO backend against the selected SDK, atomic counts and lease expiry, test timer/resource allocation and IRAM closure; add bounded ADS1015, MAX31855, UART and switch acquisition contracts. Optional scales remain disconnected and disabled for first bring-up; implement isolated driver after voltage qualification. Validate no default peripheral remap onto actuator pins.
4. Assemble a single D1 diagnostic image with all verified peripheral and timing probes, using a detached low-voltage fixture. No new deployment merely to check this host package or compile-only probe. D1/D2/D3/D4 qualification gates from the master handoff remain in force. If a gate fails, fix and retest rather than force a deployment count.
