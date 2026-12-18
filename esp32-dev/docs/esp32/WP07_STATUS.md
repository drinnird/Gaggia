# WP07 — shadow session coordination and scheduled acquisition

## Accepted input evidence

GitHub run 49932747773, attempt 1, source b190827e66e652e3f9f6e1e1c6a2494af770ade6: all 17 stages PASS. Arduino 2.0.17 / platform espressif32 6.12.0 / Xtensa 8.4.0+2021r2-patch5. Probe RAM 21,704/327,680 bytes, application 272,449/1,310,720 bytes. Three anchors present. 44 + 40 virtual integration scenarios, all cumulative regressions pass. This is compilation and linking, not execution or electrical qualification.

## New code

- `target/SessionCoordinator.h`: single-owner candidate session lifecycle, synthetic policy supplied externally. Explicit raw switch release observation is separate from decoded selection; no start from held switch, no restart after completion without release. Supervisor lease bounds demand; heater window is a logical observation only. Integer pump demand required, no implicit rounding. Drain waits for no pending shadow timer and no logical gate before releasing machine ownership. Flash grant requires ready state, same control timestamp, physical release observation, no outstanding demand, and separately supplied safe-to-suspend proof. Faults latch; no automatic recovery. Flash remains owned if fault interrupts it, requiring explicit future recovery design. No real mode algorithms, idle heating, valve pressure-release sequencing, actual storage or network commands.
- `target/SensorSchedule.h`: one owner per acquisition schedule; publishes invalid sample on missed slot instead of performing catch-up; full transfer validity and timestamps retained from WP05; monotonic sequence; publish failure terminal. A stopped producer must be caught by consumer freshness checks. This does not certify actual bus latency.
- `sdk_probe/src/target_io.cpp`: scheduled pressure/temperature step candidates use existing real transport and mailbox API. 10 ms and 70 ms provisional periods; ADC configuration attempt per due slot when needed, no retry loop; failed startup remains invalid. Not launched as RTOS tasks. `target_inputs.cpp` exports mailbox API; initialization one-shot and must happen before workers. No hardware scales, TOF, real Nextion TX, or actuator GPIO access introduced.
- `sdk_probe/src/target_session.cpp`: compile-only link anchor with synthetic inputs, no actual target session execution. Workers and session anchors retained via linker flags; all five anchors checked by diagnostics. Existing setup and loop remain inert.

## Validation

Local full host diagnostic run against uploaded build-5-1: PASS (source hashes 17/17; all prior cumulative suites and 84 previous integrated scenarios; new session tests across three selection modes, eight injected fault paths, real portable shadow model integration; lease expiry and clock reversal; new sensor schedule tests). ASan and UBSan enabled for new host tests. See actual `wp07-host-test-output.txt` and host diagnostics ZIP. Target build for WP07 not run locally; GitHub must compile/link five anchors. No existing production source changed or physical deployment performed.

## Open integration blockers

- Session model is not connected to actual shadow IRQ backend or live RTOS tasks. Need shared interfaces, one owner, bounded task start/stop, task watchdog and queue failure propagation, target execution and measured scheduling. Raw release and debounced selection must originate from a consistent switch snapshot. Need independent stop path, mode-specific interlocks, explicit fault reset and storage recovery; no remote start.
- Actual heater and pump gate shutoff and hardware authorization remain unimplemented; shadow callback code not IRAM-safe. No physical loads; no machine flash. Real safety limits must be independently established, retain original independent thermal/pressure safeguards. No new limits have been selected for production.
- Validate ADS1015/MAX31855 timing and data-ready behavior, optional scales voltage and timing, Nextion full protocol, immutable per-shot profile/predictive flow/weight semantics and malicious-profile enforcement before web integration. Need secure production SDK and fully frozen dependencies.

## Next run

Extract cumulative WP07 overlay on esp32-development, commit/push, upload the diagnostic artifact unchanged. No manual tests or physical deployment. Do not replace STM32 workflow. Target compile errors are diagnostic inputs, not permission to flash.
