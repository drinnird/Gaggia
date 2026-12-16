# Gaggia ESP32 - WP04 cumulative development overlay

**Host development only. NOT flashable firmware.** Supersedes WP03; includes earlier review patches, hardware maps, security reference, and all host tests. No change to the production STM32 firmware or offline release workflow.

## Run tests

Extract the owner-provided Gaggia-build-5-1 source separately. On Linux with Python 3, git and g++ with ASan/UBSan:

```sh
python3 tools/esp32_port/run_wp04.py --source /path/to/Gaggia-build-5-1
```

The inherited suite intentionally reproduces legacy defects in disposable copies; the candidate and new tests must pass. No SDK compilation, networking or flashing occurs.

## New in WP04

- Raw ADS1015/MAX31855 decode, sample validity, absolute deadline scheduling, serialized control authority and PSM integration simulation.
- Bounded transfer, flash arbitration, Nextion startup timeout and restricted display alias candidates.
- Updated compile-only SDK probe and fast-math rejection tests.
- `docs/esp32/WP04_STATUS.md` describes assumptions, test coverage, target blockers, and next gates. `docs/esp32/wp04-test-output.txt` is the actual cumulative run.

The probe is not firmware to deploy. Compile only on a PlatformIO development host:

```sh
pio run -d tools/esp32_port/sdk_probe -e esp32-wroom-sdk-probe
```

No production limits assigned, no actual RTOS/ISR/GPIO/flash driver, and no imported profiles are executable. See earlier WP03 README and status for profile preview CLI. Physical scale jumpers remain open until electrical qualification. Preserve all existing builds and do not push to automatic release branch before review.
