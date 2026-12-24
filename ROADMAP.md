# Gaggia v1.1 release roadmap

Target: one ESP32 firmware for Classic Pro, PCBv3a, Rev-B WROOM 4 MiB, 110 V / 60 Hz, ULKA E5, ADS1015 and 0.5-4.5 V 12-bar transducer, NX3224F028_011, no physical scale or flowmeter. Keep factory brew 93 C, steam 140 C, offset 8 C, nominal pump coefficient 0.2225 and existing PSM. No mandatory calibration wizard, no splash page, no periodic idle relief. Adaptive relief after thermal readiness with warning countdown. Machine control independent of network.

| Milestone | Status | Acceptance criterion |
|---|---|---|
| 1. Lean source | Host-verified | Active target, PSM, display sources and relevant tests retained; source lock clean. |
| 2. Factory nominal model | Host-verified in factory path | Empty journals use nominal models; pressure tare/undo persists; no legacy measured delivery evidence required. |
| 3. Production configuration | Open | Actual operating envelope and output evidence supplied; portable preflight passes with nominal model and all factory profiles; no synthetic approval. |
| 4. Optional features | Host integration verified; production policies open | Exact factory pump baseline passes Quick/Advanced save and reboot at 60/120 edges per second; generated policy must produce Quick/Advanced/Verify plans; adaptive readiness/countdown tested. Supply actual compatible operating policies and verify live behavior. |
| 5. SDK compile/link | Open | Run GitHub operational build, fix reported compiler/linker issues, pass partition, image, composition, ISR and dashboard checks. Diagnostic build is useful but does not provide machine authority. |
| 6. Display compile | Open | Matching native TFT compiled and audited by Nextion workflow; verify UART/page/popup contract. |
| 7. Integration and hardware | Open | Staged supervised engineering verification of output-off state, sensors, zero crossing, independent protections, normal startup, extraction, calibration and fault recovery. |
| 8. Release | Open | Source and four flash images plus matching TFT, checksums, build evidence, install instructions and documented verified behavior. |

## Production configuration dependencies

The root FACTORY-PLATFORM-REVIEW-TEMPLATE.json contains 14 independently supplied machine operating parameters (previously 26) and review evidence fields. They are not per-user calibration records. The machine settings cover sensor freshness and controller timing, operating temperature and pressure boundaries, pump model domain and flow timing, profile envelopes, boiler fill and steam limits. Review references cover output reset/electrical behavior, timer/cache output-off behavior, independent protections and compatibility. Optional six-run legacy delivery and multipoint pressure fit fields can be absent on the nominal factory path. The adaptive and automated pump policies remain separate and are currently unset. Existing test fixtures are not physical machine settings. Keep local actuation safety checks; do not mark them as verified based on host tests.

## Build feedback loop

1. Upload this lean revision (including .github) to esp32-firmware branch, committing removals.
2. Run Gaggia ESP32 Production Verification (`build_mode: fast`) first to compile and link the operational call graph without a physical configuration or protected environment. Download its compile-only diagnostics. Then run Gaggia Operational Firmware Build. For a compile/link-only diagnostic without reviewed config, uncheck require_reviewed at manual dispatch. A reviewed candidate requires the actual protected configuration; default manual dispatch stops if it is missing. The GitHub environment may have its own approval requirements.
3. On failure, download Gaggia-build-diagnostics-<run>-<attempt> and share it along with the failed step log. On success, download Gaggia-operational-<run>-<attempt>, share operational-build.json, compile.txt, partition-report.json and isr-inspection.txt. Do not share the protected review secret.
4. Iterate compiler/configuration fixes against the same lean baseline. No release claim until actual SDK build passes and physical behavior is verified.
5. Run native Nextion workflow for display build and verify compatibility. Perform supervised tests with independent protection and staged load verification before normal machine use.

No actual SDK build, Editor compilation or physical tests have run locally. CI diagnostic logging is newly implemented and host-tested, not yet exercised on GitHub.

### Next build checkpoint

The portable build preflight now checks optional feature availability and validates nominal pump plans, and CI records the exact factory-coefficient lifecycle regression. The remaining critical path is still the reviewed machine configuration and real toolchain build. Obtain the first GitHub compile/link diagnostics now rather than waiting for physical qualification: the diagnostic image is not an operating image. Once real limits and review inputs are available, the same workflow builds the reviewed candidate and identifies the configured optional features in its manifest. No host fixture is exported as a machine configuration.

### Factory configuration consolidation

The nominal generator now accepts 12 omitted or null fields on the factory path. It inherits profile flow/weight/water/temperature limits from the existing editor, uses 9 bar as the default recipe ceiling (highest existing native catalog target/restriction), caps the existing 180 s profile duration at the supplied machine session limit, and derives the pump model pressure domain from the supplied controller pressure bounds. Legacy active/passive steam pressure preferences and steam timeout are inherited unchanged; the physical steam pressure cutoff remains independently supplied. Explicit overrides are supported. The host preflight rejects an invalid nominal domain or an operating envelope that cannot admit the factory catalog. No physical output approval was changed. The first real compile checkpoint is the existing `fast` workflow.
