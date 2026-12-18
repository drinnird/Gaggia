# WP0/WP1 implementation evidence — 2026-12-16

Status: partial intake complete; first host characterization and pin contract complete; one review-only B03 candidate validated. WP0 and WP1 are **not** closed. This increment is intentionally not a deployment.

## Source intake

| Input | SHA-256 (recomputed) |
|---|---|
| Legacy source ZIP, 4c96ff0d2bd931918d8e4055a30b41175e05d845 | `0ed4b2c2eb2b40a0042cde4627704c8ab8dfde784a191f5c05dad391b6a7fc5b` |
| GaggiMate reference ZIP, bcfa5c6a2f17c29917d52044c698671d6a66b1ff | `9e25ba73f67d570e488fe15205ddd15e953fba357121a11bf122558e941622d4` |
| Rev A pin CSV | `5f76a8e35c9e35c44802e1e7585dff5ffc9dec063a381f7e1efd83d5baae7dce` |

All three match the handoff. Current `drinnird/Gaggia` HEAD and frozen assets remain unverified: `git ls-remote` failed to resolve github.com. PlatformIO is not installed in this environment. Do not replace the repository with the upstream source ZIP.

## Executed tests

Linux host, g++ 14.2.0, Python 3.13.5, C++17, ASan + UBSan, no fast-math. Pin validation: 92 pads (78 connector pads, eight resistor pads and six test points), 14 GPIO nets, exact header coordinates; 11 positive/mutation tests passed. Host characterization: 13 checks on unmodified source and the same 13 on candidate; B03 nonfinite output reproduced, B02 empty-profile null-reference and finished-profile out-of-bounds access reproduced under sanitizers. See `host-test-output.txt`.

B03 candidate removes the singular division algebraically. At zero pressure and the baseline calibration of 0.27, the analytic result is 0.225 mL/click at 60 Hz and 0.270 mL/click at 50 Hz. Candidate passes zero-pressure tests and 2,400-point numerical comparison over 0.01–12.00 bar at 50/60 Hz; maximum observed absolute difference 4.5e-8 mL/click. This is not a claim of physical pump accuracy or a safe pressure operating envelope. The rest of the control path and B04 invalid-input guards remain unqualified. B03 candidate is not applied to any supplied source or repository.

## Next gates

- Obtain the current repository ZIP/checkout and offline assets. Confirm all five STM32 builds plus existing native tests; retain rollback binary and machine settings.
- Obtain exact original timer PSM and GaggiMate PSM snapshots with license/commit identifiers. No real PSM was present in host characterization; stub only.
- Fix B02 across profile lifecycle and all callers, with empty, single, final, zero-duration, global-stop, mutation and reset tests. Preserve sentinel and prediction semantics until deliberately revised.
- Address B01/B04 and related sensor validity / predictive math before actuator authorization; add tests before code changes.
- Select/pin exact ESP32 framework following handoff issue-triage and compile probes. Keep all host-only shims excluded from embedded builds.
- Then implement HAL, PSM timer, deadlines, bounded peripherals, state ownership and consolidated D1 low-voltage diagnostic image. No appliance deployment yet.
