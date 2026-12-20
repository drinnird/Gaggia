# PCBv3a actuator-port source implementation (uncompiled; not deployable)

Hardware: Gaggia Classic Pro, PCBv3a, Rev-B adapter, ESP32 WROOM-32/32D, Nextion NX3224F028. User requests direct operational implementation by reference to original STM32 code, without running new tests. This revision adds a physical actuator source boundary to the existing hardware-facing SDK project; no new simulator, test suite, build environment, or binary.

## Legacy-to-ESP32 behavior mapping

- `src/gaggiuino.ino` `sensorReadSwitches`, `brewDetect`, `profiling`, `manualFlowControl`: active-low physical switch, fresh session after release, profile/manual controller demand, open brew valve during pull, pump off/valve closed after release or completion. The ESP32 `LocalInputs`, `MachineShadow`, `ProfileBrew`, `PumpRegulation`, and `ShadowTransaction` already express the control logic. Keep their limits and local switch authorization; never start from UI/API.
- `src/peripherals/peripherals.h`: PCB (non-LEGO) heater and valve are active high. Existing Rev-B pin definitions are used, not copied numbers or LEGO polarity. The source port preloads outputs low before configuring pads.
- `src/peripherals/pump.cpp`: PSM decisions and zero-cross-derived timing. Existing ESP32 frequency classifier, PSM model, pending timer acknowledgement and counted pulses are retained; the new sink uses the accepted decision after successful timer arm, not raw UI duty commands. Pump clear occurs before expiry bookkeeping.
- `src/functional/just_do_coffee.cpp`: thermal plan requests heater power; physical sink consumes only the already expiring machine grant. Existing thermal and safety policies remain authoritative.

## Changed files and current behavior

`esp32-dev/tools/esp32_port/sdk_probe/src/pcbv3a_actuator_port.h`: source implementation of active-high GPIO output port, absolute controller lease application, accepted PSM pulse assertion, pulse clear, fault latch and output withdrawal. No direct network, profile or touchscreen access.

`esp32-dev/tools/esp32_port/sdk_probe/src/target_shadow.cpp`: sink integrated in the existing zero-cross callback, one-shot callback, machine commit, raw-command rejection and stop paths. Separate timer callback supervises grant expiry if installed. No second pump algorithm. Non-machine transaction anchors cannot drive an installed sink. Existing default target does not install or initialize these physical outputs.

An explicit installation function exists but is intentionally not called from current startup paths. The approval fields describe prerequisites, NOT proof or an independent physical interlock. No value is populated or inferred from hardware identity, a UI command, NVS or the synthetic configuration. Do not set these fields merely to enable outputs. Actual external inhibit, independent thermal/pressure protection, reset/off behavior, timer resource allocation, interrupt/cache-off latency, and calibrated inputs must be physically established. A 1 ms software ISR lease supervision interval is not a hardware-independent cutoff and cannot guarantee expiry under CPU/cache/interrupt failure. Physical pump conduction, valve behavior and real pressure/temperature response remain unverified. The standard flasher must not deploy this source as a machine build.

## Remaining integration and limits

The approved target is one operational runtime. This source now contains an actuator backend, but its authorized startup is incomplete and the hardware-facing runtime still uses synthetic fixture defaults. No live calibrated inputs, actual HMI/TFT, touchscreen provisioning, five installed executable profiles, real rinse mode or remaining persistent machine settings have been completed here. No actual machine or ESP32 execution, target compile, tests or qualification performed this revision. Prior reports are historical only. The 71-stage manifest remains unchanged, and modified source hashes are updated without claiming verification. Nextion Editor and ESP32 toolchain are unavailable in this environment, GitHub write/build access is disabled. No paid builds consumed.
