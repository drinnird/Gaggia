# RC10 integration source update (unverified, not a release)

User direction: implement rather than add prototypes or run new tests. Hardware target remains Gaggia Classic Pro / PCBv3a / Rev-B / ESP-WROOM-32 or WROOM-32D / NX3224F028. All previously approved features remain in scope. This change does not establish complete operational integration.

## Implemented source changes

* Existing Gen3 parser and native recipe engine now share an explicit conversion path. The authenticated `/api/v1/community/convert` route uses the existing screening limits and native engine validator, returns a native recipe, and is connected to the existing Profile Studio editor. The original source remains available; conversion neither saves nor arms a global stop. The user must review and explicitly use the existing RAM-upload/select or library save workflow. Active measured-weight phase exits, manual phases, volume ramps, out-of-envelope values and unrepresentable recipes are rejected. Converted targets use the native curve, restriction and timing semantics, not verified Gen3 equivalence. Legacy predictive metadata remains unset. Phase labels and source recipe metadata are not yet durably imported.
* The existing isolated peripheral acquisition runtime now supports `CAL SAVE` after an accepted local fit and `CAL CLEAR P` / `CAL CLEAR T`. Separate NVS A/B records include sequence, sensor identity, CRC and readback. Saved coefficients are used to report corrected pressure and temperature alongside unmodified raw readings. A new fit/capture or unhealthy input invalidates a pending fit. No sensor correction is applied to the controller; the record is not authorization to operate the machine. These commands exist on the actual ESP32 acquisition source, not the HTML simulator.
* Existing source assets regenerated to expose the native editor conversion action; original hardware pin map, Black Pill source, safety policy, release manifest and standard flasher unchanged.

## Still incomplete (release blockers)

- Full operational startup, physical pump/heater/valve backend, output inhibit and reset/timing qualification. Existing runtime remains shadow/isolated; no physical actuator authority added.
- Calibrated controller inputs, pressure/temperature/pump acceptance and actual reference measurements; NVS is diagnostic-only, not a production calibration authority.
- Complete actual NX3224F028 HMI/TFT and UART bindings, including Wi-Fi provisioning, graph and settings synchronization. No Nextion Editor available here.
- All five installed executable factory recipes, source metadata persistence and online execution. Native conversion does not waive measured-weight phase dependencies or the existing flow screening envelope. Adaptive is not converted into a verified adaptive algorithm; the source is a conventional native translation where admissible.
- Operational manual control/automatic stop/rinse execution and full persistent settings on the hardware runtime.
- ESP32 compilation, all mandatory verification, flasher compatibility and physical qualification. No tests or compile performed this turn per request. Historical evidence in the package is not evidence of this revision. Do not flash this source as operational firmware.

No new paid GitHub build; no binary. Do not use the standard flasher for an acquisition/isolated image on the connected machine.
