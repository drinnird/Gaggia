# WP04 - consolidated real-time and service foundations

## Status and scope

Cumulative host-only development overlay, based on WP03 and owner-supplied Gaggia-build-5-1 archive. No STM32 production sources, workflows, or adapter maps were edited. No target firmware was compiled or deployed. The SDK probe remains compile-only. This work is not a safety qualification or executable espresso-machine controller.

### Source review and interconnectedness

- `src/peripherals/pressure_sensor.cpp`: SINGLE_BOARD ADS1015 address 0x48, gain 0, rate code 4, continuous mode, original conversion `(ADS.getValue() - 166) / 111.11f`. New raw decoder assumes exactly the left-aligned 12-bit conversion register (not the already shifted library value). Preserve original calibration and filtering initially. Readback of ADC configuration, conversion freshness, electrical bias and actual I2C timeout remain target requirements. A successful bus read is not proof of a new conversion or sensor integrity. Timestamp conservatively; continuous-conversion age must account for conversion period and bus latency.
- `src/peripherals/thermocouple.h`: original PCB MAX31855 through SPI; `src/gaggiuino.ino` subtracts `runningCfg.offsetTemp`. New decoder returns uncorrected thermocouple temperature, not the cold-junction or corrected temperature. Validate both raw and corrected values and offset separately. A stuck bus can return plausible words, so decoder alone is not a disconnect detector. Use explicit SPI pins, known electrical state and independent thermal limits.
- `src/gaggiuino.ino`: pressure slope uses actual elapsed seconds; flow reads/reset counts and uses pressure-dependent model; predictive weight is coupled to phase and legacy configuration. Preserve these relationships rather than deriving flow from nominal requested power. `sensorReadSwitches()` includes legacy brew+steam hot-water combo; do not treat every two-switch combination as invalid before preserving intentional mode logic. Existing defaults for pressure/flow/display are 10/50/150 ms; exact thermal/scale scheduling must be reconciled with existing firmware, filter characteristics and physical sensor conversion cadence. New scheduler is a reusable primitive, not a rewritten brew algorithm.
- `src/lcd/nextion.cpp`: synchronous startup wait for 88 FF FF FF and EasyNextion calls. Startup matching now has a bounded reference, but existing custom EasyNextion events, read/response transactions, page semantics and complete screen parity remain pending. No display firmware change required at this stage. Imported names are never arbitrary command strings.
- WP03 profile previews remain non-executable. Range screening is not machine authorization. Independent limits are required even for locally entered and legacy recipes.

## New implementation candidates (all portable C++17, fixed size, no hardware API)

| File | Function | Qualification boundary |
| --- | --- | --- |
| `control/ControlPrimitives.h` | ADC and thermocouple register decoders, finite and timestamped reading checks, absolute-deadline scheduler, independent demand authorization/lease/session model | Not target drivers; synthetic safety policy and deliberately restricted session model |
| `control/ServicePrimitives.h` | Bounded asynchronous transfer state model, late generation rejection, explicit I/O-quiescent recovery, single-owner flash arbitration | No actual bus worker, cancellation, storage or RTOS locking; callers must prove quiescence |
| `control/NextionIntake.h` | Time-bounded startup pattern matcher and 32-byte restricted ASCII display alias | Not a general Nextion packet parser or command encoder; alias only, original metadata unchanged |
| `control/test_control.cpp` | All raw code permutations, scheduler overrun and clock checks, synthetic policy faults, PSM integration simulation | Serialized host only |
| `control/test_services.cpp` | Bounded transaction and storage tests, startup and malicious display text cases | Serialized host only |
| `run_wp04.py` | All inherited tests plus new ASan/UBSan tests and fast-math compile rejection | Linux host; no target SDK |

### Scheduler and safety design decisions

`Periodic` advances absolute deadlines without replaying missed releases; counts skipped slots and lateness; rejects clock regression and deadline overflow. It has a single consumer. Use actual sample timestamps for derivatives; decide whether a missed control deadline should fault before scheduling another release. No claim of measured ESP32 latency.

`Supervisor` requires a trusted explicitly supplied policy; rejects nonfinite values, stale or future samples, pressure/temperature out of supplied limits, unqualified line, out-of-range pump commands, expired sessions and missed control heartbeats. There is no automatic rearm following a fault; prepare requires released local enable and valid inputs. Grant expiry is bounded by control lease, session and sensor freshness. Off/stop revokes current output authority in the *consumer*; the test immediately calls PSM stop. A copied old Grant is not inherently revocable: the actual single-owner output layer must replace/cancel it atomically, reject old generation numbers, never queue or replay stale grants, and implement independent hardware-timed expiry. `atTime` models only time validity, not independent hardware action. Tests use arbitrary harness policy, not production safety limits. Model deliberately requires local enable and healthy pressure/temp/line for all outputs; idle heater, steam, maintenance, boiler filling, safe valve release, physical switches/debounce and actual control modes require separate validated state-specific rules. Do not transplant this model as a production policy. Retain mechanical/thermal protections and prove reset-state bias.

`Transfer` bounds logical wait, matches transaction IDs and rejects partial or late results. A bus worker must be physically bounded; a software timeout does not abort an in-flight I2C transaction. Recovery may only occur after actual old I/O quiescence; no concurrent reconfiguration or bus stealing. Freshness includes conversion age, not merely host transfer start. Never block Core 1 on this worker.

`StorageArbiter` serializes exclusive machine or flash ownership. New machine sessions are blocked during flash; writes deferred during any active control state including background heating. Pending saves survive failed writes or requests during a write. No forced release on timeout while I/O may be active. This arbiter is not thread-safe; use a single owner and message passing. Integrate framework NVS/Wi-Fi writes, filesystem commits, firmware updates and all other flash operations, and preserve safety while cache is unavailable. Avoid assuming CPU affinity isolates shared flash. The priority signal `localStartPending` must be evaluated at authorization, and actual outputs deauthorized before storage grant. No filesystem or profile persistence yet.

`DisplayStartup` accepts only the historical startup pattern as an observation, not evidence of trustworthy machine state or permission to energize outputs. Caller bounds bytes processed per poll and handles ordinary display traffic/response state separately. `displayAlias` restricts text to ASCII letters, digits, spaces, hyphen, underscore and period; replaces other bytes with underscore, truncates at 32 bytes, NUL terminates. Display only; not a path/identifier; trusted fixed component identifiers required. Browser must independently render untrusted metadata as text. Do not interpolate arbitrary imported JSON in Nextion commands. Full UART integration and profile codec still pending.

## ESP32 target gate

SDK probe extended to include all new portable headers, require IEEE-754 float32, and type-check IDF 4.4 timer callback declarations. Fast-math guard fails compile if `__FAST_MATH__` or finite-only math is enabled; verify flags in all safety translation units, including existing code and dependencies. This does not fix original production `-Ofast` globally. No PlatformIO or Xtensa compiler is available in this environment; the probe is uncompiled on ESP32. Do not flash it.

Candidate legacy Arduino 2.0.17 / IDF 4.4.7 baseline uses Timer Group APIs, not IDF 5 GPTimer. Espressif warns task-dispatched `esp_timer` callbacks may be delayed by flash or higher-priority work; do not use them as sole pump gate cutoff. IRAM interrupt handlers must call only IRAM/ROM code with data in internal RAM. Actual timer driver must be compiled, inspect map/ISR paths, test cancellation and independent gate expiry with real low-voltage traces; no target timing or physical safety claim. Choose maintained SDK after security review before networking; separate compile gates for migration to 3.x.

References reviewed:
- https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-reference/system/esp_timer.html
- https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-reference/peripherals/timer.html
- https://www.analog.com/media/en/technical-documentation/data-sheets/MAX31855.pdf (register map)
- https://www.ti.com/product/ADS1015 (verify register/configuration details against datasheet before target integration)

## Reproducibility and results

Run `python3 tools/esp32_port/run_wp04.py --source /path/to/Gaggia-build-5-1`. See `wp04-test-output.txt` for complete output. Baseline defects intentionally reproduced by inherited tests are expected; new candidates run under address/undefined-behavior sanitizers. WP03 suite passed unchanged including 404,000 modulation comparisons, 161,600 timed pump decisions, 16,300 phase comparisons, 2,400 pump numerical comparisons, 3,000 input mutations. New decoder tests enumerate 4,096 ADS1015 and 16,384 MAX31855 raw data codes; these are decode checks, not valid physical reading ranges. Fault, transfer, display and arbitration tests passed; unsafe `-ffast-math` compile intentionally rejected. No physical deployments.

## Next consolidated gate

1. Compile SDK probe and lock resolved packages; inspect target map and compatibility. Build actual low-voltage diagnostic firmware only after pin/electrical checks. Keep main STM32 release workflow unchanged.
2. Implement Core 1 single-owner control task and actual Timer Group PSM backend, synchronized counts, bounded gate cancellation/expiry, safe startup, watchdog and fault latching; integrate bounded I2C/SPI worker and measured deadlines. Use this host model as oracle, not as certification.
3. Integrate explicit UART pins, bounded Nextion transactions, physical switches/modes, heater scheduling and local state-machine behavior; map each legacy operation and compare traces. Keep scale jumpers open and support predictive weight by default until HX711 voltage and timing qualified. No actual network operations on control path.
4. In parallel: target C++ strict profile parser, semantic compiler, predictive-weight adaptation, actual community corpus tests, immutable per-shot snapshots, safe persistence, and web/API authorization. No profile executes before semantic and independent machine safety qualification.
5. Combine qualified peripheral and timing diagnostics into D1 bench version, then D2 local machine and D3 network/profile qualification; optional D4 correction. Do not skip corrective testing or necessary reflashes. No change to original machine yet.
