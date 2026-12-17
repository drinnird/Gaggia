# WP12 - Behavioral compatibility and operational resilience

Cumulative shadow development overlay on WP11. Last supplied verified target diagnostic is WP10 run 49940349061; WP11 target compilation has not been supplied. All WP11 candidate files are included. No new physical actuator sink. This release corrects selected restrictive behavior rather than introducing new arbitrary production limits.

## Implementation

- Routine startup fill no longer demands a rise or three consecutive stable readings. Accept distinct stable pressure delta after the legacy one-second settling interval; normal bounded timeout is an explicit completion reason, not a claim of water level. Warm skip and startup release gate retained. Genuine unsafe sensor/line conditions during fill stop and fault. Separate empty-boiler priming still required. The candidate timing starts on eligible entry rather than counting a long held switch or absent display toward refill.
- Native pump command accepts the legacy unrestricted `-1` and restores zero-flow pressure restriction precedence. Exact no-maintenance pressure-soak sentinel is mapped to zero; other negative targets remain rejected. This is an intentional correction to the possible falling-pressure hold command from a negative target.
- Two-switch decoder interprets both ON as hot water after boot release. Brew controller exits rather than faults on ordinary switch transition. Mode handoff and hot-water actuation still not integrated. Optional third input behavior unchanged.
- Sensor worker reads once after missed schedule slot, no catch-up burst. Brew accounting tolerates missed slots if actual interval is within configured freshness, control and flow bounds. No invented data or timeout extensions.
- Pump lease-boundary suppression avoids fault if only the upcoming pulse cannot complete in the remaining lease; suppressed pulses are not counted; divided held decision suppressed; true expiry still latches. Explicit skipped-pulse counter. Replaced fixed 2ms planning limit with supplied control-gap bound and unchanged grant expiry.
- Pressure transport failures are typed invalid samples. Active brew only may use previous good pressure within its unchanged timestamp freshness limit; exposed `pressureHeld` indicator, no publication of fake fresh measurements. A later valid reading requires configuration readback. Unknown, integrity, out-of-range and stale faults still deauthorize. No automatic shot restart. Not a qualified hardware timeout policy.
- Required separate legacy behavioral regression stage, including compiled original pump/phase reference and per-edge PSM comparison. See compatibility policy for change register, rationale and open gates.

## Verification scope

Host regression and shadow trace evidence only. Actual ESP32 compile pending. Thermal/pressure performance improvement, real timing, full independent estimator equivalence, ISR IRAM qualification, complete machine-state owner, idle heat, hot-water mode, recovery from genuine faults and networking/UI integration remain outstanding. No physical actuator enable, production STM32 modifications or hardware qualification.
