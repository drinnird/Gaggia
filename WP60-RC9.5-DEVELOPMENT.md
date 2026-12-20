# WP60 RC9.5 source-only development checkpoint — migration and volatile native drafts

## Baseline and scope
RC9.4 cumulative archive and all six accompanying SHA-256 entries verified. The original phase builder and factory defaults match the separately supplied STM32 reference archive byte-for-byte. This checkpoint adds host-only development code and evidence; the firmware/dashboard, controller, web CSP, isolated target candidate identity (RC9.4), flasher v1.7, partition and journal formats are unchanged. No new executable recipe, target compilation, hardware qualification or paid GitHub run.

## Legacy migration
`profile_security/audit_factory_migration.py` compiles the actual original `updateProfilerPhases` through `addPhase` definitions extracted from `src/gaggiuino.ino`, the original `default_profiles.h` and phase types. It populates all 54 non-name fields of each legacy factory record by name, runs the builder with basket prefill both off and on, maps the resulting phase fields and source-derived predictive metadata into an in-memory native Program probe, and checks the existing validator with unchanged limits. It never loads, saves, exports or selects a native executable recipe. The review JSON reports raw original fields in a non-native diagnostic schema. Exact original phase sequences are preserved; basket prefill adds one phase. All ten programs are rejected with original water limits; an in-memory diagnostic control replacing only the offending field with the existing bound of 200 confirms that the rest of the represented fields fit the isolated native validation envelope. That control is never executed or exported and does not justify changing a recipe. This is structural representability, not trace equivalence, scale qualification or permission to brew. The audit is added to the existing mandatory legacy regression stage.

Current SproFiler source comparison (public JSON viewed Dec 19, 2026):

| Preset | Legacy / community phase count (no basket prefill) | Legacy / community initial water threshold | Notable differences |
|---|---:|---:|---|
| IUIUIU Classic | 5 / 4 | 600 / 60 | Community omits original final flow phase; soak exit differs |
| Londinium | 6 / 5 | 650 / 65 | Legacy includes an immediate zero-duration extra pressure phase; soak representation differs |
| Adaptive | 4 / 4 | 600 / 60 | Community differs in temperature, global weight, ramp shape and duration |
| Filter 2.1 | 4 / 3 | 600 / 60 | Community combines ramp/steady final flow into a phase with no explicit time stop |
| Blooming espresso | 6 / 4 | 650 / 65 | Community final flow phase has different restriction and phase termination |

Sources (individual public recipe downloads, not bundled as native profiles):
- https://sprofiler.io/community-profiles/iuiuiu-classic/download
- https://sprofiler.io/community-profiles/londinium/download
- https://sprofiler.io/community-profiles/adaptive/download
- https://sprofiler.io/community-profiles/filter-21/download
- https://sprofiler.io/community-profiles/blooming-espresso/download

All five current community thresholds are one tenth of the original, but the original integration calculates water in seconds without a corresponding established scale factor; the upstream changes are not proof of a general legacy unit conversion. Treat current community versions as separately sourced recipes and legacy expansion as a behavior reference. Do not silently mutate old recipes or weaken limits. All five community downloads retain positive weight stops, and the absence of a qualified scale remains an integration issue. No community-to-native runtime mapping or automatic legacy migration is enabled. Actual target behavior and equivalence need further evidence.

## Temporary profile service candidate
`profile_security/temporary_native_draft.h` implements one fixed-size volatile native draft with revision checking, existing native JSON decode/validation (including v2/v3), immutable by-value snapshots, explicit discard, and explicit copy to the existing in-memory native ProfileLibrary with its generation checks. No physical selection, no flash/journal writes, no network route and no implicit save. A full library does not destroy the draft. Host object size is 1280 bytes; target stack/RAM footprint and lifecycle remain to be tested. A new instance simulates reboot and loses the draft. An explicit library copy is not a durable save; the existing persistence service must separately verify a commit. The associated sanitizer regression is added to the existing community test stage. No Gen 3 profile can enter this draft until a reviewed converter yields a native recipe; source metadata storage, authenticated transport, one-shot arming/consumption, ownership and selection policy remain separate open work.

## Verification and next work
See WP60-RC9.5-local-results.txt. Both expanded existing regression groups passed, including legacy command/phase comparison and original thermal regression, source workspace and volume model tests, and new volatile draft tests. Source lock refreshed only for changed runners and new host files. All 71 existing mandatory stage definitions unchanged. Full CI and ESP32 target build have not been performed; last documented target build RC8.4.2. No operational authority changed. The target candidate is deliberately still RC9.4 because no target code changed. The live catalog was confirmed on SproFiler but the linked GitHub directory/API could not be retrieved during review; no tested live catalog connection, CORS changes or new network routes are present. Do not claim complete community converter or machine RAM integration.

Next: verify Gen 3 runtime semantics and translation on representative real recipes; preserve upstream metadata, resolve legacy/Gen 3 differences using independent traces rather than assumed scaling, finish the authenticated volatile draft service and explicit durable save, verify on-demand catalog fetch and no credential leakage, one-shot snapshot and restoration with local controller ownership. Keep global and per-stage temperature support, existing pump and thermal protections, and original source. Retain all prior native settings, Nextion, persistence, release and hardware qualification blockers. Use repo drinnird/Gaggia branch esp32-firmware; no release-build marker until consolidated source and flasher compatibility are reviewed. No physical connection authorized.
