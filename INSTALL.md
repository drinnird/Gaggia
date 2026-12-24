# Build Gaggia ESP32 v1.1

The previous GitHub fast verification run 51482262808 passed all 21 stages, including compilation of the real controller target. Do not repeat that suite for routine edits. This revision has not yet been compiled by the ESP32 SDK.

## Normal build

1. Use one complete source archive on the `esp32-firmware` branch. Replace the tracked source rather than overlaying older releases.
2. Provide the actual platform settings once at build time: copy `FACTORY-PLATFORM-REVIEW-TEMPLATE.json` to `FACTORY-PLATFORM.json` at repository root and complete it with reviewed machine limits and evidence. It is not a per-installation calibration or a user setup wizard. Alternatively use the repository Actions secret `GAGGIA_REVIEWED_STARTUP_JSON`. Do not commit private references or credentials; an existing environment-scoped secret must be migrated to a repository secret if used. Explicit local `--review` file takes precedence, then repository secret, then the root JSON. The template is intentionally not a completed device configuration.
3. Push to `esp32-firmware`. **Gaggia Operational Firmware Build** automatically compiles only the operational target, with pinned PlatformIO 6.1.18. It no longer uses the protected `machine-commissioning` GitHub environment. Existing firmware-side output approval and fault checks remain unchanged. Missing actual configuration stops the build before the SDK install instead of generating another interface-only image.
4. A successful reviewed build automatically publishes `Gaggia-operational-firmware.zip` and its SHA-256 sidecar to GitHub Releases as a development prerelease. Diagnostic builds remain Actions-only. You can also download `Gaggia-operational-<run>-<attempt>` and inspect `operational-build.json`. The inner `Gaggia-operational-firmware.zip` contains the four flash images, manifest and checksums. A build is not evidence of physical output correctness. Native Nextion TFT compilation is deferred; it is not part of the ESP32 workflow.
5. On failure download `Gaggia-build-diagnostics-<run>-<attempt>` and the failed step log. No partial images are exported.

No new owner password, HTTPS requirement or commissioning wizard is introduced. On a qualified ordinary local controller, empty network storage initializes a native HTTP offline record without a certificate, private key, password verifier or USB identity provisioning. The Nextion can then select a Wi-Fi network through the existing UI. The legacy TLS record formats remain readable. Corrupt network storage is not overwritten. HTTP remains for trusted-LAN access; existing session controls remain. Older firmware may not understand the new HTTP-only record format. Network storage and machine operation remain independent. Factory pressure tare and pump calibration are not mandatory to boot. Factory-only builds never use obsolete six-run delivery files; they leave those files untouched. The Quick/Advanced pump journal is separate and not erased.

## Proposed factory platform configuration

The root `FACTORY-PLATFORM-REVIEW-TEMPLATE.json` now contains a complete numeric proposal for the machine, optional pump wizard and adaptive relief. `flowPeriod: null` inherits the original Blackpill 50 ms flow refresh; explicit overrides remain supported. Thirteen other independent machine values are explicit. These are engineering starting values, not validated electrical, hydraulic or thermal limits. The file is deliberately not named `FACTORY-PLATFORM.json`, and its actual review references are blank. Do not treat it as physical approval or an operational image.

| Field | Proposed value | Basis / distinction |
|---|---:|---|
| policy.minTemperature | 1 C | Reject zero/invalid cold reading; ESP32 uses sensor temperature rather than offset-corrected display value. |
| policy.maxTemperature | 170 C | Blackpill fault threshold is 170 C on its corrected temperature; 170 C raw here is a conservative proposal, not a thermal fuse rating. |
| policy.minPressure | -0.2 bar | Small zero-reading tolerance, subject to sensor verification. |
| policy.maxPressure | 11 bar (proposal only) | Independent of the factory model ceiling of 10 bar and 9-bar profile limit; requires actual hydraulic review. |
| policy.maxTempAge | 150 ms | Two 70 ms temperature periods plus 10 ms scheduling margin. |
| policy.maxPressureAge | 30 ms | Three 10 ms pressure periods. |
| policy.maxControlGap | 20 ms | Four 5 ms controller periods. |
| policy.maxLease | 20 ms | Equal to proposed gap, below existing 30 ms actuator ceiling. |
| policy.maxSession | 180 s | Existing maximum factory extraction program duration. |
| flowPeriod | 50 ms | Original Blackpill REFRESH_FLOW_EVERY, inherited in factoryPlatformDefaults(). |
| maxFlowInterval | 120 ms | Two flow periods plus one proposed control-gap allowance. |
| recoveryUs | 500 ms | Proposed healthy-sensor recovery dwell. |
| fill.maxPressure | 2 bar | Proposed low-pressure open-path fill boundary; must be reviewed on actual hydraulics. |
| thermal.maxSteamPressure | 4 bar | Proposed above existing 2/3 bar active/passive steam thresholds, below global pressure cap. Not copied from legacy 11-bar steam threshold. |

The pump wizard proposal retains PSM and the 0.2225 factory coefficient. Quick uses 60 mL training and 30 mL independent verification; Advanced uses existing 20/40/60 mL training and 30 mL holdouts. Candidate demand levels are 25/50/75%, with heater inhibited and existing local maintenance checks. The factory proposal omits the zero-cross edge-rate field: the existing qualified timing-owner snapshot selects 60 or 120 edges/s on the 60 Hz platform. The selected rate remains fixed during each optional calibration session. Explicit older manifests retain their fixed-rate behavior. Both rates pass the existing portable plan preflight and host calibration lifecycle. A stored correction is not applied to a different rate; use the existing rollback to factory before learning at a different rate. No manual rate selection is required. Measurement entry is now 300 s and the overall session 1800 s; stage duration remains 40 s and cold calibration limit remains 40 C. The duplicate activation ceilings may be omitted together: the generator derives the lower of the prior 1500 ceiling and the full-mains activation bound for the stage. Explicit older manifests still work. Existing count and timing termination remain. Other restrictions and tolerances are explicit in the JSON. The software check is not a pump characterization.

Adaptive relief proposal uses the Blackpill 0.7-bar adaptive trigger and a 100 C offset-corrected temperature threshold for normal adaptive relief. The ESP32 high-pressure guard retains its existing raw 100 C discharge restriction and immediate heater inhibition. For the 93 C brew setting and 8 C offset, the planner readiness target is 101 C raw; a 1 C band and 5-second hold imply readiness at >=100 C raw. Normal adaptive relief is eligible at 101 C raw (93 C corrected), without intentional cooling, once the pressure and other existing conditions are met. This changes the normal adaptive discharge temperature envelope and is not physical validation of it. The three-second countdown, existing valve pulse and settling limits, steam restrictions and independent controller protections remain unchanged. The proposed hydraulic and thermal policy still requires hardware review. Legacy idle relief remains absent.

The existing `Pcbv3aOutputApproval` fields represent engineering prerequisites, not an end-user wizard. They require evidence of existing native protections, reset and electrical off-state/polarity, output deadline/timer behavior including cache-off paths, independent thermal and pressure safeguards, and verification of the controller's nominal sensor interpretation. A single genuine local engineering report can cover multiple references; no measured pump correction or per-installation multipoint calibration is required. Existing evidence fields and `reviewConfirmed` remain unchanged. There is no new build gate. The existing cold-fill confirmation and runtime safety protections remain. Complete the references only after the corresponding checks have actually been performed; do not copy test-only references. Keep private evidence out of Git if needed by using the existing repository secret.

For an operational build, the reviewed root `FACTORY-PLATFORM.json` or existing repository secret is still required. Existing preflight runs once. Local preflight, if wanted (not an additional build requirement):

```sh
python -B .github/scripts/build_operational_firmware.py --review FACTORY-PLATFORM.json --check-config
```

Normal builder stages and hashes current source automatically. No historical lockfile, mandatory regression run, owner password, HTTPS or first-start calibration is added. No physical review or new ESP32/TFT build has been performed in this revision.

## Optional diagnostics, not prerequisites for a normal build

- Manual dispatch: set `run_regressions` if the existing host policy and pump tests are needed. A diagnostic compile is allowed by unchecking `require_reviewed` or using `[diagnostic-build]` in a push commit, when no actual platform configuration is present. Diagnostic images have no actuator authority.
- `[fast-build]` in a push commit runs the optional fast-only compile verification workflow (no full_regression input) and skips the normal operational workflow on that push. This is useful for investigating a compiler issue; the successful prior run need not be repeated now.
- Existing host checks may also be run locally using `.github/scripts/test_operational_config_preflight.py`, `esp32-dev/tools/esp32_port/run_wp42_delivery.py` and the other retained scripts. The SDK and TFT toolchains are unavailable in the current local environment.
