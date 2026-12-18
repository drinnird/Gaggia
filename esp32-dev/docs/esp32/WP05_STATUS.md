# WP05 target peripheral integration candidate — 2026-12-16

## Input evidence
GitHub Actions run 49926373875 attempt 1 at commit 170ae2fcaf8d4eb3d6c96c036dbc09a4e36af65f passed all 15 prior diagnostic stages. All 17 audited baseline files matched; 44 virtual scenarios passed. PlatformIO 6.1.18, espressif32 6.12.0, Arduino core 2.0.17 (package 3.20017.0), Xtensa 8.4.0+2021r2-patch5, esptool 4.9.0. The previous probe used 21,032 bytes static RAM and 233,261 bytes program flash in the default 1,310,720-byte app partition. This is not a measurement of final machine firmware or the physical module flash capacity. No target execution or hardware qualification occurred. No corrective rerun of that version is necessary.

## New implementation (review only)
- `target/Acquisition.h`: portable single-owner sensor transaction logic, ADS1015 config/readback, first-conversion wait, conservative transaction-start timestamps, late completion rejection, invalidation after reset/communication failure, MAX31855 decoding through existing decoder, bounded Nextion RX polling.
- `sdk_probe/src/target_io.cpp`: concrete ESP-IDF 4.4 I2C worker candidate with explicit pins and transaction timeouts, fixed-length read-only software SPI and UART2 non-waiting byte read. Uses Rev B contract (same primary pins as Rev A). No actuator GPIO access. Driver setup and reads are in a link-check function that is NEVER called from probe setup/loop. Build retains the symbol; diagnostics verify symbol presence using target nm.
- `run_wp05.py`: preserves and invokes all WP04 regressions before new sanitizer tests. Fake transport tests include wrong config, startup delay, clock regression, timeout, invalid raw codes, missing display and budget-limited UART polling.
- Existing production firmware, STM32 build workflow, profile model and board assignments are unchanged. No hardware scales enabled. Actual PSM ISR/timer backend not included; separate review and qualification needed.

## Choices / restrictions
ADC configuration mirrors source (`src/peripherals/pressure_sensor.cpp`): address 0x48, channel 0, gain 0, continuous, rate 4. Config word C083, readback masks only the OS status bit. Worker uses ESP-IDF I2C rather than Arduino Wire to make timeout arguments and bus ownership explicit. 100 kHz I2C, 3 ms requested transfer timeout (at least one RTOS tick), 8 ms transaction-pair limit, 2 ms first-conversion settling, 5 ms thermocouple acceptance time are provisional review parameters, not qualified real-time deadlines. Each synchronous bus operation belongs in a dedicated worker; the control task must never wait. SDK mutex waits, scheduling jitter, converter timing, bus recovery, sensor stale handling across tasks and real electrical levels remain to be verified. ADC readback on each sample adds bus overhead and requires timing measurement. Temperature samples must additionally be scheduled respecting sensor conversion cadence. No UART TX/full protocol, full driver lifecycle, runtime task ownership, timer ISR backend, PSM gate authorization, profile execution, or production networking yet. The toolchain baseline is not a claim of security support for networking. Package installs still need internet and transitive deps are not fully locked.

## References
- https://www.ti.com/product/ADS1015 (register config)
- https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/peripherals/i2c.html (driver API)
- https://github.com/espressif/arduino-esp32/tree/2.0.17 (candidate SDK)

## Qualification gate
Run the existing development-branch GitHub Actions job with the overlay. Upload the single diagnostic ZIP. Required new evidence: target compiler and linker pass; gaggia_target_link_check present in ELF; all inherited and new host tests pass. No binaries included in report, no hardware deployment. This is not D1 firmware. Local results are host-only; target build of this increment must occur in CI. Do not flash.
