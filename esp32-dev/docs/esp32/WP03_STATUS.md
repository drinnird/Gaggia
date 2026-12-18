# WP03 - Gen 3 profile intake reference and cumulative regression gate

## Scope and provenance

Baseline remains owner-supplied Gaggia-build-5-1 archive, comment commit fa92ccacad4749b980c0c201c5eb3f32d8bfc025. The inherited WP02 package and separate profile-security increment are consolidated here. No source patch has been applied to production; no GitHub push, target compile or physical deployment was performed. The source hashes and all prior host regressions have been rerun.

Public technical references reopened for this increment (2026-12-16; moving URLs, not frozen snapshots):
- https://raw.githubusercontent.com/GAGGIUINO/gaggiuino.github.io/main/docs/rest-api/rest-api.md (Profiles API, export and upload shape)
- https://raw.githubusercontent.com/GAGGIUINO/gaggiuino.github.io/main/docs/rest-api/websocket.md (ProfileDto and related messages)
- https://raw.githubusercontent.com/Zer0-bit/gaggiuino/community/profiles/Londinium.json
- https://raw.githubusercontent.com/Zer0-bit/gaggiuino/community/profiles/Adaptive.json

These establish field shape, representative usage and the existence of additional manual-transition flags. They do not fully establish execution semantics. The reference documents allow zero-value defaults in some situations; our strict parser deliberately does not silently repair malformed values. Direct network retrieval from the local build environment failed (DNS), so full community files were not downloaded, archived, or executed in tests. Tests use independently authored synthetic examples representing relevant documented structures. Users can run the CLI against downloaded files. Do not claim a complete community corpus pass or exact Gen 3 behavioral parity.

## New code

`preflight.py` retains the original 16 KiB, 12-depth, 2048-node, 128-container-item, 1024-byte-string, 64-byte-key and 64-character-number budgets. It now preserves fractional and scientific notation values as Decimal rather than prematurely converting to binary floats. Extreme exponents, values outside the interoperable numeric range, nonfinite values and duplicate keys are rejected. This prevents false zero sentinels and fractional times rounding to integral values during host parsing. Target C++ conversion must separately prove representability, rounding limits, overflow and underflow handling; the host Decimal model is not an embedded implementation.

`gen3_preview.py` is an immutable, typed **source-preserving intermediate model**, not the final executable canonical model. It does not interpret ambiguous source values, produce legacy phase objects, set GPIO, write flash or send commands. `ProfilePreview.executable` is always false. The model contains tuples of phases, typed enums, exact numeric values, presence state, source digest and compatibility issues. Uploaded IDs are checked and discarded; they cannot replace a local library item. SHA-256 identifies input bytes but does not authenticate the author. No local library, approval workflow or persistence is implemented yet.

### Field handling

| Input | Current preview behavior | Future execution gate |
| --- | --- | --- |
| Root name, temperature, phase list | Strict required shape, bounded UTF-8 metadata, 1-32 phases, positive root temperature | Qualified brew temperature envelope; actual memory budget |
| FLOW/PRESSURE | Represent source type, target and opposite-dimension restriction | Confirm units, actual control and comparator semantics |
| MANUAL | Preserve, flag unsupported; reject in numeric screening | Independent local authorization and explicit manual runtime semantics |
| Transition start, end, time, curve | Retain missing vs zero vs positive; all five documented curve names; exact uint32 ms | Resolve auto start, timing, easing and zero semantics |
| target.volume | Preserve raw numeric wire value; reject nonzero in screening | Units and transition behavior not established |
| Phase and global stop conditions | Distinct optional typed values, no automatic zero-to-minus-one conversion | Confirm thresholds, AND/OR, equality, sensor source, accumulated volume and time semantics |
| Phase name, skip | Retain; all-skipped rejected | Correct phase index mapping, safe skipping and predictive onset |
| Phase temperature | Retain including absent or zero | Inheritance semantics and heater scheduling |
| Global manual flags | Preserve documented spellings switchToManualPressureCtrl and switchToManuaFlowCtrl; true rejected in screening | Define safe manual transitions and timeout |
| Recipe dose/yield/ratio | Separate metadata | Never substitute metadata for actual stop conditions without explicit qualification |
| Imported id | uint32 if present, discard | Generate own ID and revision on safe persistence |
| Unknown fields at any level | Reject | Add only in explicit schema revision with tests |

Metadata is data, not an HTML fragment, serial command, file name or path. Control/format characters are rejected, but plain text can contain markup-like characters, so the eventual UI must render text safely; this is not XSS protection on its own. The CLI is not a web interface and has no upload endpoint. Error paths in the validator use fixed schema names and indexes rather than echoing unknown untrusted keys.

`screen_preview(data, policy)` reparses bytes using a separate trusted ScreeningLimits instance, rejects invalid policy types/values, checks numeric ranges including skipped phases, and rejects manual transitions/volume transitions whose semantics are unresolved. It is **range screening only**, not semantic approval, proof of safe operation or a runtime safety supervisor. Test constants are arbitrary harness limits, not Gaggia settings. No production numeric safety limits are assigned here. The model intentionally flags no explicit global numeric stop, unresolved ramps and unqualified weight/predictive semantics instead of inventing a safe mapping. Aggregate duration, progress guarantees, conflicting conditions, actual float32 representation, hardware capability, runtime deadlines, stale measurements and physical safety remain separate required checks. A later executable compiler must fail closed unless all of them pass. No code in this increment promotes even a fully screened profile to executable.

## Results and release requirements

See `wp03-test-output.txt` for cumulative evidence. 15 profile test functions include prior 22 JSON rejection cases, 4 additional exact-numeric rejection cases, field-level type/range tests, unknown field tests at six nesting locations, immutable snapshots, unsupported feature checks and 3000 seeded mutation inputs. 2989 mutations rejected, 11 remained preview-only. These counts describe a deterministic small smoke corpus, not exhaustive fuzz coverage or a security certification. Existing phase and pump tests remain host-only. The complete actual profile corpus, ESP32 memory and execution-time budget, authentication/CSRF, transport limits, storage transactions and runtime safety are not yet verified.

## Next work, parallel without new deployments

1. Run the existing isolated SDK compile probe on a PlatformIO host; freeze versions/hashes and verify timer/interrupt APIs. Do not upload the probe. Keep the existing BlackPill release workflow untouched. Framework availability remains the target-build blocker.
2. Build the actual PSM backend, bounded sensor drivers, scheduler and independent actuator authorization. Use the existing host tests as oracle; add target timing and fault measurements in D1 low-voltage diagnostics. No change to Rev B pinout, scale jumpers remain open until electrical qualification.
3. Obtain exact Gen 3 corpus snapshot and license review. Document actual units/sentinel/transition/stop logic including zero flow, final phases, manual and thermal features; compare against reference traces where possible. Design predictive onset explicitly rather than reusing arbitrary legacy phase flags.
4. Implement a fixed-capacity C++ parser/semantic compiler matching the host oracle, with immutable per-shot snapshots and firmware-owned limits. Reject numeric underflow, overflow, unsafe conversions and unsupported semantics; distinguish preview from approved storage and executable types. Add target memory, mutation/fuzz, corpus conformance and end-to-end tests; do not run JSON in real-time control.
5. Integrate local transactional profile storage, versioned API, safe metadata rendering, browser editor and synchronized Nextion. Only authenticated and authorized requests may change settings; imports cannot modify calibration/safety limits or authorize actuators. Independently enforce runtime limits even if all import checks pass.

Deployment plan remains D1 bench diagnostics, D2 local controller, D3 network/profile features, optional D4 final correction. Do not reduce validation to meet a deployment target. WP03 is host-only and requires zero physical flashes.
