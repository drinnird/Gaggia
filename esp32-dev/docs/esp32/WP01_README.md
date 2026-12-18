# Gaggia ESP32 — WP0/WP1 starter package (review only)

First implementation increment under `GAGGIA_ESP32_PROJECT_HANDOFF.md`. This is an additive development overlay and a separately reviewable candidate patch, not a flashable release. It does not change any production firmware, workflows, settings, or hardware. No appliance or ESP32 is required to execute the tests.

## Contents

- `hardware/ESP32-Adapter/Rev-A/pin-map.csv`: exact owner-supplied logical pin contract.
- `hardware/ESP32-Adapter/Rev-A/pins_rev_a.h`: generated C++17 pin constants and electrical assumptions; not a driver.
- `tools/esp32_port/pincheck.py`: independent expected connector and net contract, including all NC pins, optional bias resistor nets, test points, power and header geometry. Header is generated only on explicit request.
- `tools/esp32_port/test_pincheck.py`: positive and mutation tests.
- `tools/esp32_port/run_host.py`: standalone characterization using actual legacy C++ source under ASan/UBSan; copies source to temporary directory, never modifies original. Requires Python 3, Linux g++ with sanitizer support, git. No external package downloads.
- `tools/esp32_port/source-sha256.txt`: exact examined source hashes; rejects a different baseline rather than silently adapting.
- `tools/esp32_port/host/`: regression harness and intentionally minimal host-only hardware stubs. No PSM library is simulated by the stubs; only pump math is tested.
- `review-patches/B03-zero-pressure.patch`: one-line candidate for defect B03. Tested in a disposable copy, not applied to working firmware. B04 (invalid flow, calibration or model output) remains open; do not treat this patch as safety qualification.
- `docs/esp32/WP01_STATUS.md`: status, source identities, test evidence and next gates.

## Run locally

From the extracted package root (or current repository root after reviewing and copying the additions):

```sh
python3 tools/esp32_port/pincheck.py
python3 tools/esp32_port/test_pincheck.py
python3 tools/esp32_port/run_host.py --source /path/to/extracted/gaggiuino-release-stm32-blackpill
```

The third command requires the March 2024 source matching the recorded hashes. It treats the two known B02 sanitizer failures as expected defect reproductions, **not** as evidence of corrected production code. It separately builds the B03 candidate in a temporary directory and compares the pump model at 2,400 points. It never flashes a board. On an updated source, a hash mismatch stops the test; review differences and update the tests/manifests deliberately. The existing native PlatformIO tests and all five embedded builds still need to be executed against the real repo baseline.

## Integrate without damaging the existing offline build

1. Obtain the current `drinnird/Gaggia` checkout and frozen release assets. Record HEAD and verify its existing workflows before making a branch (e.g. `esp32/wp01-foundation`).
2. Review the archive paths; copy only new files, and inspect any path collisions manually. Do not overwrite the current PlatformIO settings or workflow files. No CI trigger or deployment is included here.
3. Run pin checks and host characterization. If source hashes differ, reconcile the tests against the recorded baseline before proceeding.
4. Review the B03 diff as a separate work item; `git apply --check review-patches/B03-zero-pressure.patch` is an optional preflight on a matching checkout, not an instruction to apply it to the installed BlackPill. The host runner already applies it to a temporary copy. Do not merge into the production branch until the rest of the relevant validation is complete.
5. Use the evidence to implement B02 next, including every caller of the phase engine, and then B01/B04/other linked defects. Do not change profile semantics silently. Preserve the known-good STM32 firmware as rollback.

## Scope limitations

No live repository access, ESP32 toolchain, exact PSM snapshots, PCB trace verification, embedded build, hardware measurements or electrical approval in this increment. C++ host types can differ from Xtensa and ARM; host sanitizers expose defects but do not establish MCU behavior. The model sweep is a numerical parity test, not a calibration test or safe operating range. This package must not be used to energize a pump or heater. Original source remains subject to its license. No GaggiMate code was imported. The source-derived one-line candidate is subject to the original source license and attribution requirements.
