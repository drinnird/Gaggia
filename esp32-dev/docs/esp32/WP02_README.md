# Gaggia ESP32 - development increment 02 (cumulative review overlay)

**Not flashable machine firmware.** This package supersedes the WP01 starter and PSM core review packages as the cumulative development overlay. It adds a confirmed Rev B pin contract, a candidate fix for the legacy phase engine, an event-driven host model of pump timing and safety authorization, and a separate SDK compile-only probe. It does not replace the existing firmware, toolchain or release workflow.

Baseline: owner-supplied `Gaggia-build-5-1.zip`, archive comment commit `fa92ccacad4749b980c0c201c5eb3f32d8bfc025`. Seventeen relevant source files match the hashes in `tools/esp32_port/source-sha256.txt`. Preserve the original working BlackPill firmware and independent build infrastructure. Do not apply candidates to the production branch or flash hardware on the basis of these host tests.

## Run the complete host suite

Extract this ZIP and the build-5-1 ZIP separately. From the extracted overlay root on a Linux development computer with Python 3, g++ (ASan and UBSan support), and git:

```sh
python3 tools/esp32_port/run_wp02.py --source /path/to/Gaggia-build-5-1
```

This verifies both pin maps, reruns WP01 characterization, applies the proposed phase fix to a disposable source copy, compares 16,300 ordinary phase updates against the baseline, tests previously failing edge cases, runs the eight original phase-profiler test functions with a small local assertion shim, and exercises both PSM host models. It never modifies the original source or uploads firmware. The expected sanitizer failures from the unchanged baseline are deliberate; the candidate tests then verify their correction. See `docs/esp32/wp02-host-test-output.txt`.

## Next compile-only gate

The separate `tools/esp32_port/sdk_probe/` project pins the first framework candidate. It does not depend on the root project or PSM upstream, and its code does not initialize peripherals or energize actuators. On a computer with PlatformIO installed, run:

```sh
pio run -d tools/esp32_port/sdk_probe -e esp32-wroom-sdk-probe
```

Read the probe README first. **Do not upload this binary.** This target has not been compiled here because PlatformIO and the ESP32 SDK are absent. The build is an API compatibility check, not an IRAM/safety or electrical qualification. If the first build requires package downloads, freeze the resolved package hashes and artifacts afterward before introducing an offline ESP32 build job. Existing STM32 builds must remain unchanged. For the eventual network-enabled firmware, review security/support of the selected SDK again.

## Contents

- `hardware/ESP32-Adapter/Rev-A/`: original contract, unchanged.
- `hardware/ESP32-Adapter/Rev-B/`: exact updated CSV and generated C++ constants. Scales are routed through open-by-default J5-J7; firmware default disabled. J8 is not assigned an operational peripheral.
- `review-patches/B02-phase-ownership.patch`: proposed fix for empty and completed profiles, dangling phase and snapshot pointers, recursive phase traversal and telemetry ordering at completion. Shared code and two `.ino` call-site changes; only the shared C++ code is host-tested, not the `.ino` integration.
- `review-patches/B03-zero-pressure.patch`: prior numerical candidate, unchanged.
- `tools/esp32_port/psm/`: prior accumulator reference, new serialized pump timing model, test code and provenance. **Host simulation only**, not a timer/interrupt backend. No GPIO access, no claimed actual pulse or ISR race evidence.
- `tools/esp32_port/sdk_probe/`: provisional separate target, compile only.
- `docs/esp32/WP02_STATUS.md`: current evidence, open defects, integration steps and roadmap addendum.

## Integrate deliberately

Use a development branch based on the exact current repository. Compare paths and merge the overlay's new files; preserve any existing project docs or tests that differ. The review patches are stored but not applied by the overlay. Check the source hashes before adapting them. Avoid merging to `main` merely to test the new code: the existing main-branch workflow automatically builds and releases all STM32 configurations. The next integration milestone is the consolidated D1 low-voltage diagnostic firmware, not a machine installation. No physical tests or deployments are requested now.
