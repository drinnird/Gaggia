# RC10-pre7: combined shadow auto-stop and local display intent integration

Cumulative source checkpoint based on verified RC10-pre6. No paid GitHub dispatch, ESP32 SDK build, physical Nextion asset generation or device testing. Embedded isolated candidate identity remains RC9.9, flasher v1.7 unchanged. Any future synthetic USB image must be tested on a physically disconnected ESP32, with no machine wiring, sensors, actuators or mains. No production authority.

## Implemented

- Shadow brew controller now evaluates the one-shot automatic stop policy on the existing monotonic shot clock and estimated pumped-water samples, before regulator demand. Controller-owner `armAutomaticStop` accepts only idle/raw released machine state, rejects unsupported weight and values outside supplied machine phase/session limits. The arm is consumed on the next successfully initialized brew; subsequent shots use no additional automatic stop until explicitly armed. Off uses None/0. Physical release, profile phase/global completion, independent safety supervisor, sensor checks and pump lease remain in place. Estimated water is not beverage mass. Volume mode permits the initial flow interval to be established; unavailable/invalid evidence thereafter faults the shadow session rather than silently continuing. The existing legacy profile estimated-weight behavior is unchanged; the new user-selected measured-weight mode remains unsupported. No production thresholds qualified.
- Local `HmiAutoStopBridge` uses existing bounded SPSC slots for Done/Off requests and correlated receipts. It rejects overlapping intents and expires requests older than 500 ms. No timer-based save, remote start, UART wiring or flash persistence. The display must use the current context and receipt to determine success; persistence of target values and real display reset/reconnection semantics remain pending. The bridge is host-tested, not instantiated in the target runtime.
- Factory-source review now reports suggested global stop values without arming them, exact phase-weight dependency indexes, unresolved semantics and provisional numeric screening errors. The five original source transcriptions remain unchanged; none are converted or installed. Londinium still exceeds provisional 8 mL/s flow screening; no clamping or guessed conversion. Phase-weight-dependent recipes and unresolved ramps/terminal phase behavior require review before executable conversion. Global weight suggestions are not automatic stops.
- Added shared auto-stop policy header to runtime bench and synchronized three changed controller mirrors. Exact mirror audit now requires 26 matching headers. Existing runtime benchmark, controller, display, settings and packaging tests passed. Physical qualification ledger remains open.

## Next combined milestone

1. Bind real Nextion UART/display assets, Wi-Fi selection and Done/Off receipts (exact panel model/baud/wiring still unconfirmed). Keep captive portal/AP fallback.
2. Resolve Gen3 phase semantics, native factory installation and online temporary selection. No unqualified phase weight substitutions.
3. Integrate distinct locally switched rinse with frozen shot trace; add persistent stop targets, authoritative settings synchronization and clock. Review volume estimation and manual control on hardware only after electrical safeguards are qualified.
4. Full local preflight, paid target compilation only when warranted, isolated USB qualification, physical machine testing and flasher review. All 71 stages retained. Last documented actual successful target build RC8.4.2, run 50440995107-1. No flashable firmware supplied here.

Actual executed output: `WP60-RC10-PRE7-local-results.txt`. Full preflight not run.
