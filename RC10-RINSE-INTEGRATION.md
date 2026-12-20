# RC10 ordinary group-head rinse integration (source only)

Base: Gaggia-RC10-Continuation-Source.zip. Hardware: Classic Pro / PCBv3a / Rev-B / WROOM-32 or WROOM-32D / NX3224F028.

Implemented in the existing SDK controller/service/UART path, not a new test runtime:
- The summary Flush head touch queues a completed-shot-bound prepare request. The real controller owner checks fresh sensor data, line state, released switches, quiescent pump, and idle/ready brew state before accepting it.
- Accepted requests open a separate native rinse page (24); the user must operate the physical brew switch. Raw release immediately withdraws demand and a debounced release is required before another rinse. Steam/mode conflict, invalid inputs, a different shot, clock fault or session expiry invalidate the request.
- Ordinary rinse uses the legacy `src/functional/descale.cpp` `flushActivated` valve/pump behavior, not `backFlush()` or descaling. The machine controller uses the existing grant transaction, sensor age/range limits, line and control-gap gates, original max-session and lease bounds. Heat stays off. No new pressure, temperature, timing or calibration limits were introduced.
- The controller uses a distinct Rinse mode so TelemetryCapture does not start a new extraction; the prior shot trace is retained, and selection/temperature setting requests are rejected while rinse is prepared/active. Return Home checks actual switch release and quiescence. The new page contract is source only: no HMI or TFT compiled.

No firmware tests, target compilation, or physical qualification performed. The output backend remains uninstalled in all existing startup targets; do not flash onto a connected espresso machine. Existing maintenance permits and all 71 mandatory release stages remain unchanged. This is not a completed operational firmware: actual startup/authorization, factory profiles, Wi-Fi/online integration, remaining machine settings, delivery calibration and HMI/font compilation remain open. No synthetic values are asserted as real calibration. No paid build was dispatched. The original Black Pill reference is unchanged.

Changed source paths (relative to esp32-dev/tools/esp32_port):
- `target/MachineShadow.h`
- `target/RinseIntent.h`
- `target/ProfileSelection.h`
- `target/MachineSettingsApi.h`
- `target/TelemetryJson.h`
- `target/HmiPageWire.h`
- `sdk_probe/src/native_nextion_link.h`
- `sdk_probe/src/target_profiles.cpp`
- `sdk_probe/src/target_shadow.cpp`
- `sdk_probe/src/native_nextion_service.h`
- `sdk_probe/native-nextion-runtime-contract.json`
- `runtime_bench/include/target/MachineShadow.h`
- `runtime_bench/include/target/TelemetryJson.h`
