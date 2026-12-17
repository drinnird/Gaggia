# Mandatory legacy behavioral compatibility policy (WP12)

The intended legacy brewing, manual operation and machine behavior are the baseline. Changes may improve precision, accuracy, stability, observability, efficiency and resilience. A newer controller must not terminate normal extractions merely because a provisional test limit or nonessential service was exceeded. Genuine loss of safe actuator control still deauthorizes outputs. No imported recipe can override trusted machine protection. All existing physical restrictions remain in force until qualified.

## Required release checks

`run_diagnostics.py` now requires the independent `legacy_behavior_regressions` stage in both host-only and target modes in addition to cumulative tests, baseline hashes, and (when requested) ESP32 compilation/ELF diagnostics. This stage builds the actual legacy pump and phase code against the native candidate in a disposable copy with the documented B03 zero-pressure mathematical correction. Shared estimator inputs isolate demand and phase decisions; independent per-edge PSM modulation checks use the same legacy demand stream. It is not a full independent legacy estimator simulation. The stage fails if any assertion fails. An intentional behavioral change needs a rationale, evidence, regression and a recovery strategy. A green result cannot waive open qualification blockers.

## Change register

| ID | Original behavior / issue | WP12 candidate | Automated evidence / recovery |
|---|---|---|---|
| BC01 | Startup fill stable delta or elapsed timeout, no pressure rise required (`src/gaggiuino.ino`, fillBoiler/isBoilerFull) | Restore no-rise completion; explicit warm/stable/timed reason; bounded fill; wait for released inputs and healthy prerequisites | Flat/no-rise test, held boot, warm bypass, unstable trace timeout, 5 fault paths; OFF on completion, no water-level claim |
| BC02 | `-1` unrestricted; pressure-restricted flow may use pressure control even at zero target (`src/peripherals/pump.cpp`) | Restore sentinel and precedence in native trusted command; reject arbitrary invalid negative values | Compiled legacy 10,812 boundary comparisons, regular command and whole-shot comparisons |
| BC03 | Legacy no-maintenance soak emits `-1` pressure and restriction (`addSoakPhase`) | Canonicalize this exact native instant sentinel to explicit OFF, not other negative targets. Intentional correction: original negative pressure may yield holding demand when pressure is falling | Multi-phase shadow integration verifies zero activations throughout soak |
| BC04 | Brew+steam combo selects hot water (`src/gaggiuino.ino`) | Two-input decoder supports combo after stable boot release, stops old selection during debounce; brew-only owner no longer calls a normal mode exit a fault | Boot-held combo, steam to hot water and return, immediate release, normal brew exit. Actual mode-owner handoff still pending |
| BC05 | No arbitrary abort for a late accounting release | Skip obsolete slots, use actual elapsed interval; keep independent control deadline and freshness | Four delayed accounting cases and worker fresh-read test; genuinely stale/late data still deauthorizes |
| BC06 | A pulse that cannot fit in its remaining grant must never start | Suppress uncounted pulse without latching fault; suppress held divided decision too; count skipped pulses; true grant expiry still faults | Four rate-specific boundary skip/recovery cases, full PSM regressions |
| BC07 | Fixed 2 ms target planning cutoff not justified | Target transaction uses supplied control deadline plus original grant expiry, no grant extension | Whole-shot transactions and existing commit failure cases. Actual deadlines unqualified |
| BC08 | Transient I2C transport miss need not be treated as lost pressure immediately | Explicit invalid transport publication; only while active, reuse last actual pressure at its unchanged timestamp while still within trusted freshness limit. No fallback on unknown/integrity faults or at startup. ADC readback required before new valid sample | Four recoveries, 12 invalid/stale pressure shutdowns; transport classification tests. Hardware timeout and freshness must be qualified |

## Open gates (not yet qualified)

- Full independent legacy shot estimator trace, exact legacy filter implementation, physical scale precedence and weight accuracy; pressure model invalid domain handling and profile-dependent estimator degradation.
- Complete idle heating/steam/hot-water/valve/maintenance coordinator, watchdog, LCD communication, storage exclusion and recoverable-fault acknowledgement; no automatic interrupted-shot restart after genuine fault. The input decoder's hot-water selection alone does not implement the hydraulic mode.
- Physical zero-cross timing, ISR/IRAM audit, worst-case execution and latency under Wi-Fi and flash stress, electrical levels and independent physical protections; derive production limits from measured data instead of test policies. No relaxation of actual actuator expiration or safety interlocks.
- Quantitative pressure/flow/temperature/weight tracking and overshoot, settling time, jitter, repeatability and resilience measurements. Synthetic trace tests compare behavior, not physical performance improvements.
- End-to-end complete legacy profile translator and full UI behavior, Gen3 import execution and security, Nextion/network independence, long-profile capacity and time limits. Native test policies with 180s examples are not production defaults.

Source reference: verified build-5-1 baseline, 21 SHA-256 audited original files. Do not change production STM32 source or workflow to make candidate tests pass. No physical deployment permitted by this package.

### WP13 integration gate

Machine integration is a separate required stage. The legacy gate also compiles original thermal source for steam, hot water and steady idle/brew demand comparisons. The machine coordinator permits idle heat without an operating switch, does not depend on network or display availability, and defers storage. Routine filling pauses on switch activation without resetting the remaining refill budget; genuine sensor/line fault still deauthorizes. A brew deliberately interrupted by a switch to hot water will not silently resume when steam is released; this is an explicit candidate behavioral difference requiring qualification. No arbitrary test timing/freshness limits are approved as production defaults. Full pulse-wave and predictive weight equivalence, real hardware accuracy, watchdog and fault recovery remain open.
