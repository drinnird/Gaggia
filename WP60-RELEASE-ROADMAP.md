Current source: `RC10-PROVISIONING-STARTUP-AUDIT.md` and `Gaggia-RC10-Provisioning-Startup-Audit-Source.zip`. Older entries are historical, not current approvals.

# Current continuation pointer
See RC10-OPERATIONAL-ROADMAP.md and RC10-CONTINUATION-NOTES.md for the current source state and next steps. Historical roadmap below is retained as evidence, not current verification.

# Consolidated release and testing roadmap

Baseline: WP60 RC6, GitHub run 50421701422-1, 71/71 fresh stages PASS. RC4 is the documented isolated on-device baseline. RC7 source hardening is complete locally, with target compilation pending. Release names below are proposed checkpoints, not promised or completed releases. Each paid build should follow full local host preflight; never use CI as the only debugging loop.

| Checkpoint | Consolidated scope | Paid build / physical test |
| --- | --- | --- |
| RC7 (historical checkpoint) | HMI transaction hardening, build-cost controls, host preflight | None recommended yet; no flash |
| RC8 interface and isolated runtime candidate | Complete locally qualified commissioning design, explicit credential provisioning lifecycle, persistence owner integration with maintenance-only permits, dirty/durable profile status, safe HMI save/default/reset semantics (or explicit unavailability), remaining supported display/scale mapping, operational HTTPS/profile/settings integration; design a separately inspected, synthetic-input/no-output test composition that exercises these features | One complete 71-stage gate plus new feature-specific gates; test on isolated ESP32 only after the new image is explicitly verified and approved for that composition. Existing synthetic bench and compile-only probe do not test these features. Test boot, fault/reboot, task health, memory, authenticated network, catalog conflicts, persistence recovery and Nextion with appropriate isolated hardware. No machine attachment. |
| RC9 integration qualification candidate | Fold in RC8 target/device findings; complete remaining legacy interface parity or explicit exclusions, credential/storage recovery, ISR indirect reachability and scheduling audit, calibrated input and fallback evidence requirements, independent protection review and production startup/authority design | One consolidated target gate after local verification. Bench re-test of changed functionality. P01-P05 only under a qualified person's reviewed setup, with independent output inhibition and exact build evidence. P06 is gated on P03-P05. No actuation authorization from host results. |
| RC10 qualification candidate | Address all prior evidence, freeze configuration, exact source/ELF identity and qualified production integration; verification of recovery, legacy modes and endurance | A new target build only when the implementation changes. P06 then P07/P08 under qualified supervision, subject to independent electrical, thermal and pressure protection and the existing dependency ledger. No operational release if any required evidence is missing. |
| Stable release | Only after the exact intended firmware and hardware combination completes all required qualification with documented evidence | Release gate, reviewed artifacts and controlled deployment; do not rebuild solely to rename an already qualified binary unless the new binary is requalified as needed. |

RC8 and RC9 work is planned, not already implemented. If a consolidated candidate fails, correct and rerun locally first; extra target runs may still be necessary. The plan targets two major interface/integration builds before final qualification, not a fixed build-count guarantee. The existing 71-stage gate validates the current synthetic USB bench only; a new test composition needs its own explicit packaging, inspection and authority contract before any flash, not a weakened gate or a repurposed SDK probe.

## Cost controls

- Use ordinary development commits without `[release-build]` in the head commit message. The firmware workflow may appear as skipped; the verification job does not allocate a hosted runner.
- Run local focused checks during development, then `python -B .github/scripts/local_preflight.py --out ../gaggia-preflight-rc8 --full --dom` before the release commit. Requires Linux/WSL toolchain plus Playwright/Chromium for DOM. The full local host suite is not the ESP32 target suite. Omit `--dom` only if that separately required test is unavailable; record the gap.
- When source is consolidated, commit with `[release-build]` and push once. If changes were already committed/pushed, use an intentional empty marker commit (`git commit --allow-empty -m "[release-build] Verify consolidated candidate"`) or manual dispatch, not both. Only the head commit message is considered for a push.
- Manual dispatch availability depends on the workflow existing on the default branch; do not change main just to enable it. Marker pushes are the primary fallback.
- Exact cache reuse remains conservative. The first RC7/RC8 run is likely fresh; changes to the host inputs or runner image invalidate reuse. Full manual regression remains selectable. Never bypass a failed gate.
- Keep RC4 flashed until an isolated image contains meaningful new testable behavior. Do not flash a compile-only SDK probe. The current network bench is not operational machine firmware.

## RC8 progress update

RC8 source checkpoint now contains the journal uncertainty latch, read-only storage diagnostics and host-tested bounded credential handoff. It does not yet contain the distinct isolated integration image or a physical commissioning mechanism. Do not count RC8 as an executed paid build or a device-ready release. The first planned paid build moves to **RC8 integration completion (or RC8.1)**: finish the reviewed synthetic/no-output composition and feature-specific gates, complete local preflight, then make one explicit build. RC9 and RC10 remain the subsequent integration and final qualification checkpoints; no physical stage is waived. All normal development pushes remain skipped by the expensive job. The current bench marker alone does not justify flashing.

## RC8.1 consolidation update

RC8.1 adds a host service composition regression combining boot, authenticated web profile CRUD, Nextion numeric editing, generation conflict rejection, read-only storage status, maintenance-only writes, reboot restoration and session revocation. The test runs on POSIX with fixture session admission and display bytes, not the ESP32. A new query admission check rejects all action/page mismatches and the unpublished catalog generation. The local preflight now collects independent failures instead of stopping at the first (except source lock failure), includes release-gate rejection fixtures, and the target diagnostics stop before SDK installation if a host stage failed. The workflow runs packaging and release rejection fixtures before the lengthy diagnostic suite. The complete successful 71-stage gate and exact cache policy remain unchanged.

**Next paid build: integration-image completion, not RC8.1 alone.** Before authorizing the first runner cycle, require a distinct, reviewed standalone integration composition with no machine driver/physical authority, actual target storage and interface adapters, a local commissioning boundary, explicit unsupported-action semantics, separate artifact identity and symbol/source inspection, and a full clean local host preflight. Test the image on a USB-isolated ESP32 and approved isolated Nextion setup only after target compilation and inspection. The test-only credentials/session admission must not appear as default production credentials. Permanent Nextion writes, reset/default restoration, scale integration and real credential persistence remain unimplemented. A host journal save is not evidence of physical maintenance permission.

If a target-compilation-only check is explicitly wanted before the integration image, the existing release workflow can verify the new source, but its published firmware still exercises the old synthetic bench and should not be flashed merely for a version-marker change. No paid run was made for RC7, RC8 or RC8.1. Retain the objective of up to three planned major runner cycles (integration, reliability, final qualification), with additional cycles only for genuine target or qualification defects. This is a planning target, not a guarantee.

## RC8.2 checkpoint

RC8.2 adds read-only save-status feedback and service-side action/page/generation checks, not permanent saving. Nextion defaults/reset/scale and selection persistence remain open. Continue RC8.2 scope until those features have reviewed mappings and permission boundaries; RC8.3 addresses secure commissioning/credential storage. RC8.4 is the intended first paid build after a distinct no-output isolated integration image and full local preflight are ready. RC9 and RC10 remain planned reliability/final qualification builds (three planned paid builds, not a guaranteed cap). Do not flash the synthetic marker-only bench simply because the source version changed.

## RC8.3 checkpoint

Host-tested stored credential format and verifier restoration lifecycle are now available; this is not secure persistence or an operational commissioning interface. The protected-store adapter, trusted local commissioning, atomic credential replacement/recovery, certificate lifecycle and distinct isolated integration image remain open. The new record must never be written in plaintext to flash. Keep RC8.3 as a local checkpoint. RC8.4 remains the first planned paid build only when a meaningful separately inspected no-output image and complete host preflight are ready. RC9 and RC10 remain conditional reliability/qualification builds. No extra runner cycle was initiated for RC8.3.

## RC8.3 web-testing increment (source only)

The exact existing dashboard can now be tested in a standalone offline browser file with synthetic API responses and fault scenarios. The existing GitHub release-build job runs real Chromium DOM and preview tests and uploads a separate browser artifact. No owner-side tool installation; no new firmware version or paid build is recommended solely for this change. The existing runtime USB bench remains read-only; the distinct no-output ESP32 web integration image and secure commissioning/storage adapters remain the next device milestone. See `WP60-RC8.3-Web-Testing.md`.

## RC8.4 web-device candidate (source prepared; target and device gates pending)

The owner explicitly chose GitHub Actions for all target builds/verification and an independent flashing utility, with no local tool installation. That supersedes the earlier requirement for the owner to install/run a local toolchain. The developer performed focused host verification; complete host and target gates remain mandatory in GitHub before publishing. RC8.4 adds a distinct AP-only authenticated native HTTPS web candidate with synthetic inputs, volatile profile/settings changes, temporary test credentials, and no machine authority. It is a narrower web-first candidate than the originally proposed full RC8 integration composition: protected credential and data storage, local commissioning, persistent HMI and scale integration are not finished. The host browser/native service regression also tests POSIX journal recovery; it is not target storage evidence. The old 71-stage release contract and RC8.3 USB bench are preserved; the new artifact has its own source, symbol, layout, checksum and diagnostic binding checks in the same run. One intentional Actions build is now useful for testing this distinct candidate, subject to all gates passing and the independent utility supporting its new protocol/layout. No build or device qualification has been performed for RC8.4. See `WP60-RC8.4.md` for instructions. RC9 and RC10 remain conditional; further builds may be needed based on findings.

## RC8.4.1 browser acceptance increment (source; CI pending)

This incremental revision retains RC8.4's separate USB-only native HTTPS composition and frozen `wp60-web-usb-candidate-v1` protocol; the new identity is RC8.4.1 and AP is `Gaggia-RC841-Web-USB`. It adds unsaved browser draft protection and expanded native service browser acceptance, and explicitly restores the original release rejection fixture to the CI preflight. No machine driver, protected store, permanent profile/settings storage, or new hardware authority. The first intentional hosted build should use this cumulative revision instead of RC8.4 if RC8.4 has not already been submitted. If an RC8.4 run exists, review its evidence before spending a second runner cycle. GitHub connection is disabled in the chat environment; no hosted build can be dispatched here. The owner continues using the existing GitHub workflow and independent flasher, with no local tool installation. RC9 remains dependent on actual target/device findings and review of protected persistence, commissioning, HMI and scale integration.

## RC8.4.2 - consolidated extraction interface

The combined six-series trace display, sample inspection, separate-view fallback and simplified settings menu are in the source. HPWR is hidden with scale factors and other technical settings. No physical controller mapping or new authority was added. RC8.4.2 is a cumulative source candidate, including the GCC 11 name fix; no new GitHub or device verification evidence yet. Build this revision instead of an older RC8.4.x source if no successful newer run is available. Keep RC9 focused on confirmed target findings, persistent settings/profiles, secure commissioning and remaining display/scale integration. Keep RC10 qualification gates unchanged.

## RC8.4.3 checkpoint - USB startup and data persistence

The first RC8.4.2 device boot reached the marker but failed generically before showing credentials. RC8.4.3 adds staged diagnostics, passwordless isolated test dashboard, open AP fallback and USB test-network provisioning, test profile/favorite and brew-temperature A/B persistence on the unchanged web partition layout. Flasher v1.5 adds preserve-data validation and a USB Wi-Fi dialog. The unencrypted opt-in test Wi-Fi record is not a production protected-store implementation. Both source candidates require CI compilation and isolated device acceptance; no claim of successful device boot or persistence. See WP60-RC8.4.3.md. Do not attach the machine.

## RC8.4.4 source checkpoint

Dual HTTP/HTTPS synthetic dashboard and browser Wi-Fi setup, captive AP fallback,
compatible test-storage layout and matching flasher v1.6 source. HTTP is explicitly
allowed for all supported synthetic APIs, including credentials, and is unencrypted.
Production TLS/authentication remains unchanged. Focused host and mock browser checks
passed; direct browser origin, SDK/.NET builds and physical tests are pending. See
WP60-RC8.4.4.md for details. No new runner cycle initiated here.

## RC9.0 development checkpoint — shot data and storage acceptance

Cumulative source from RC8.4.4 adds CSV/JSON trace-window export and bounded local reference comparison, and periodically refreshes read-only durability status. No new machine authority or persistent schema change. The independent flasher v1.7 pins the exact RC9.0 web source closure and retains preserve-data checks. RC8.4.4 build/device evidence was not supplied here. RC9.0 is not completed RC9 integration: writable settings mappings, physical Nextion/scale, production protected credentials, target/actual trace extensions and independent protection remain open. See WP60-RC9.0.md for scope, verification and acceptance. Full GitHub gate and isolated device verification required; no build dispatched here. RC10 remains conditional on all integration and qualification evidence.

## RC9.1 user decisions (development draft)

Remove the warmup notification and its user setting; do not implement a replacement indicator. Keep brew delta user-selectable. Legacy STM32 source and HMI binaries remain immutable audit inputs, not the future interface. Keep scale management and permanent shot history deferred. Seven previously approved preferences remain planned: temperature units, startup profile, automatic shot timer, display brightness, web theme, graph preferences and machine name.

Review first cold-start heating separately: the legacy idle algorithm reduces power over the last 10 C and the ESP32 ThermalPlan mirrors it. Assess a bounded startup recovery strategy and transition to steady regulation using simulation and qualified independent protection review. Do not intentionally raise the operating target or bypass limits; no physical heating changes in this draft. PID is a proposed future algorithm, not an existing feature.

## RC9.1 development checkpoint — partial implementation

This source-only checkpoint applies the supplied warmup dashboard patch, adds browser-local graph layout, combined-curve visibility/colors and phase-marker preferences with validation/reset, regenerates all three CSP-protected assets, and adds a host-only thermal experiment using the actual existing ThermalPlan as comparator. Candidate identity changes to RC9.1; all release gates, source allowlists and partition format remain intact. No new operational control authority. Keep original STM32 and HMI source unchanged as reference; legacy notification/compiled Nextion removal remains open. No target or device build performed.

Before spending another GitHub cycle: finish verified native settings mappings and storage migration, evaluate device-level preference persistence and Nextion synchronization, complete actual target/heat telemetry contracts, review thermal design with identified plant and independent protections, complete RC9.2 integration, review exact isolated source closure and update Windows flasher source pins/version and regression fixtures. Existing v1.7 deliberately does not accept RC9.1. Do not initiate a release-build commit from this checkpoint. Full 71 mandatory stages plus separate web verification still required; passing synthetic release fixture is not execution of the full suite.

Thermal investigation: the host experiment is not a controller candidate for actuation. Ideal fractional demand, hypothetical single-temperature lag/loss plant, five cases, cold start only. Overshoot and poorer settling observed; no safe tuning range or intentional overshoot authorized. Next evaluate measured plant parameters, actuator timing, sensor faults, steam and brew disturbances, post-steam recovery and independent thermal limits under review. No machine integration until qualification.

## RC9.2 development checkpoint (historical)

RC9.2 adds read-only logical heater-request telemetry, compatible shot import/export, browser display preferences and profile durability feedback. Existing pump algorithms and thermal planner are retained. New host evidence includes two million exact pump calculation comparisons and 12 multi-phase shadow extractions. The pump work now remaining is integration and qualification, not reimplementation. This is a partial development candidate, not completed RC9.2 integration or a target release. The last documented successful ESP32 build remains RC8.4.2, run 50440995107-1 (71/71 stages).

Before the next paid build: complete or explicitly disposition remaining approved native settings mappings, Nextion synchronization and warmup removal, device-side preferences, programmed target overlays, credential/recovery work, and review the isolated candidate and matching flasher identity. Further thermal research stays host-only; no new operational controller is admitted. Run full local preflight and the feature-specific checks, then one intentional release marker only when ready. No physical machine connection is authorized. Scale and permanent onboard shot history remain deferred. RC10 and v1.0 qualification requirements remain unchanged.


## RC9.3 development checkpoint (historical)

Integrated Profile Studio into the existing native profile editor, with named stage insertion, reversible stage switches, draggable graph handles, undo and exact native serialization. Host tests include real Chromium pointer editing and filtered save. Keep one native runtime format and existing numeric editor; no second engine. The five factory originals remain unchanged: a reproducible native decoder audit rejects their original 600–650 preinfusion water thresholds under the existing 200 mL synthetic limit. Resolve legacy semantics, not by relaxing safety or silently changing values. Complete verified factory and user migration with behavioral tests; preserve recovery copies. Persist editor-only stage names and disabled drafts separately with reviewed schema/revision compatibility. Adaptive dependency-aware stage edits, direct graphical temperature/restriction editing and combined studio scales remain open.

RC9.3 is source-only and retains the pump and thermal controllers, existing native profile parser, A/B persistence and all 71 mandatory gate definitions. Current outstanding native machine settings, Nextion synchronization/remaining warmup removal, device-side preferences, live programmed target overlays, qualified networking/recovery, flasher compatibility and RC10 hardware qualification remain open. No scale management or permanent shot history development. Do not use a release-build marker yet. Before a consolidated build, run full preflight and review the matching flasher pin. Last successful documented target compile is RC8.4.2.


## RC9.4 development checkpoint (historical) — community source compatibility

Retain global and per-stage temperature overrides (user decision supersedes prior proposed removal); verify brew-delta interaction and physical thermal response later. The community source workspace now exposes all recognized fields: name/source ID, dose/output/ratio, skipped stages, names, temperatures, pressure/flow/manual type, restrictions, transition curves and time/volume, phase and global stops and manual flags. Edits preserve untouched decimal tokens, distinguish absent/zero, can add optional sections, and require re-inspection before source-format export. Original source export is available. Temporary source state is browser memory only, not machine RAM; no native recipe conversion or controller selection. Source name/skip metadata do not yet persist inside saved native profiles. A host-only volume-clock model and browser candidate curve visualization are implemented; neither is linked to controller execution or proves Gen 3 equivalence. Scale-dependent and manual runtime modes remain unsupported. No weakening of existing limits, screening or release authority. Legacy source audit finds preinfusionFilled passed directly to waterPumpedInPhase, while water is integrated as smoothedPumpFlow * elapsed seconds; no evidence supports divide-by-ten migration. No legacy threshold altered.

Next consolidate a fail-closed Gen 3-to-native translator with source behavior evidence (zero/missing sentinel semantics, curve/dynamic-start, stop comparisons, estimated-volume and predictive fields, per-stage temperature and brew delta). Complete a reviewed versioned metadata/storage design, real temporary machine-RAM selection immutable per shot, on-demand HTTPS catalog fetching without embedding catalog or broadening CSP/authentication, and explicit permanent save. Retain source recipe and disabled stages across saved metadata; never substitute estimated yield for scale weight. Utility profiles must remain excluded from brewing library. Volume ramp integration requires calibrated estimator evidence, independent limits, stop/stall/fault review and supervised qualification. Manual and scale-dependent runtime deferred. Remaining RC9 integration and RC10 gates unchanged. RC9.4 source-only, no GitHub build or physical qualification; flasher v1.7 unchanged and must not bypass source compatibility pin. Run full preflight and review candidate identity before a consolidated build.

## RC9.5 development checkpoint (historical) — legacy phase expansion and volatile drafts

Host-only migration audit compiles the original STM32 phase builder and expands all five factory profiles with and without optional basket prefill. All ten original programs fit the 16-phase structure but fail the unchanged 200 mL native test water policy; a diagnostic-only positive control confirms other represented fields fit the validation envelope. The review report is non-executable. Current community versions of the five presets use 60/65 versus legacy 600/650 and also differ in phase sequences, so are not certified replacements. Keep original source and profiles unchanged; source-derived differences must be reviewed before migration. A bounded single-native-draft component supports revision checks, snapshots, discard, reboot loss and explicit in-memory library copy. Not wired to firmware/HTTP/controller and not a durable save. Existing community source workspace and volume model retained. No live catalog or automatic Gen3 converter yet. Existing web candidate identity remains RC9.4, flasher v1.7 unchanged. All 71 mandatory definitions retained, no target compile or paid build. Continue with reviewed translation, source metadata, authenticated RAM service, one-shot selection and explicit durable save, then on-demand catalog. Preserve per-stage temperature and all independent protections. See WP60-RC9.5-DEVELOPMENT.md.

## RC9.6 development checkpoint (historical) — next-gen default policy and time

User approved upstream next-generation IUIUIU Classic, Londinium, Adaptive, Filter 2.1 and Blooming espresso as installed offline factory defaults. No need to translate old factory recipes into exact equivalents; preserve original source solely for regression/history and remove redundant legacy runtime profile entry paths after replacement. Shared historical `LegacyProgram` class is native engine, not a separate legacy recipe store. Exact upstream JSON downloads unavailable in this session, so no invented values or actual factory installation. A five-source review tool is present and tested with synthetic data. Next obtain exact source bytes, review supported semantics, resolve stops requiring unavailable scale, implement native conversion and explicit installation/selection with user data preservation. No changes to controller or existing profiles. Retain per-stage temperature, temporary machine-RAM draft and one-shot selection objectives.

Isolated synthetic station web firmware now has source-level SNTP startup/resync and read-only UTC clock API, local browser display and offline holdover. No internet wait or wall-time dependency for control; time freshness visible. LCD binding, machine timezone persistence, production networking, outbound HTTPS verification and isolated hardware validation remain open. Local certificate trust remains separate. Candidate identity RC9.6; flasher v1.7 unchanged. All prior RC9.5 native mapping, catalog, durable metadata, native settings, Nextion and qualification requirements remain open. Full CI and target compilation pending; no paid builds used. See WP60-RC9.6-DEVELOPMENT.md.

## RC9.7 development checkpoint (historical) — web-only profile editing and efficiency

All recipe editing belongs to web Profile Studio and advanced numerical settings, including temperature overrides. Native runtime/SDK LCD favorite selection and read-only status retained; old recipe edit/read-form routes removed, historic editor and STM32 reference retained for host regressions. Old compiled Nextion pages still require redesign; do not claim physical LCD behavior verified. Network clock reconnect freshness corrected; browser timezone, daylight saving and 12/24-hour display preferences implemented. Machine timezone/format persistence, LCD clock, actual SNTP and outbound HTTPS verification pending. Bounded response buffer reduced by 640 bytes with declared limits and transport regression checks; graph segmentation and clock formatting work reduced. Shared controller unchanged; target flash/heap/latency unmeasured.

Next obtain exact five upstream Gen 3 recipe sources, complete fail-closed conversion and install offline defaults, wire RAM draft and one-shot selection, implement catalog, metadata and durable save. Remaining native settings, thermal study, Nextion HMI redesign, flasher compatibility and independent qualification remain open. All 71 stage definitions retained; historical tests preserved plus new selection-only checks. RC9.7 source only; no paid build or device testing. See WP60-RC9.7-DEVELOPMENT.md.


## RC9.8 development checkpoint (current)

# WP60 RC9.8 development checkpoint - factory source review and volatile native draft API

Date: 2026-12-19. Baseline: RC9.7 archive and all five companion checksums verified. Source only; isolated synthetic USB composition only. No actual GitHub dispatch, ESP32/Windows compilation, NTP packets, physical LCD, device storage or hardware qualification. Do not use a release-build marker yet. Flasher v1.7 remains unchanged and must reject unreviewed identity.

## Factory presets
The five approved upstream Gen 3 factory profiles were retrieved as rendered JSON from SproFiler via their detail page Download profile links. Local host review inputs in `esp32-dev/tools/esp32_port/profile_security/factory_sources/` preserve all displayed fields and numeric tokens, including fractional decimal literals. They are transcriptions, not authenticated original HTTP bytes, and their digests identify local files only. Exact source review and regression passed. All five have positive global measured-weight stop and zero global time/water stops; some have phase weight stops. Do not treat native estimated yield as measured weight, silently drop stops, or relax policy. Londinium also requests 9 mL/s, exceeding the 8 mL/s isolated screening bound. Factory source files are host-only; no factory installation or executable Gen 3 converter yet. Adopt modern presets rather than converting old numerical recipes; preserve the STM32 reference and shared native engine. Remaining legacy recipe entry paths may be removed only after reviewed replacement and regression; active LCD edit routes were retired in RC9.7.

## Temporary native draft API
`target/TemporaryProfileApi.h` wraps existing bounded `profile_security/temporary_native_draft.h`; optional pointer in `AuthenticatedProfileApi` and instantiated only in `isolated_web/src/main.cpp`. Routes: GET `/api/v1/draft` returns presence/revision; GET `/api/v1/draft/{revision}` returns canonical native JSON; PUT same path validates and replaces; DELETE same path discards; POST `/api/v1/draft-save/{revision}/{catalog_generation}` explicitly copies to resident native library. Access uses existing session/origin/CSRF and write permissions, plus one mutation per second. Stale revisions, malformed paths, oversized inputs, insufficient reply space, invalid native recipes and full library fail closed. Save receipt explicitly says `durable:false`; existing journal owner must independently commit/report. Unsaved RAM is independent of catalog generation and is not written by the profile journal. Draft survives web reconnect in the intended isolated service lifetime, not yet tested on hardware; simulated reboot discards it. 1336 host bytes for service. No new selection/activation/start path, no community conversion, no browser controls connected to this API yet; previous dashboard unchanged. No new physical authority. No operational deployment.

## Verification
New sanitizer-enabled tests integrated into existing WP27 and WP28 stages, factory source assertions into existing WP36. All 71 mandatory stage definitions byte-identical, and 439 development files/source lock verified. Existing native and historical HMI profile tests, community workspace, 101000 host volume-ramp samples, draft lifecycle, authenticated service routing, isolated package and 71-stage rejection fixtures passed. Shared LegacyProgram, MachineShadow, ProfileSelection, ProfileLibrary, PumpRegulation, ThermalPlan and BrewControl verified byte-identical against RC9.7. See WP60-RC9.8-local-results.txt. Initial factory assertion run failed due to missing import; corrected and rerun successfully. Full local preflight was not completed; an attempted streaming invocation was unavailable. Target builds and physical testing not performed. Candidate source/CI/fixture identity RC9.8; dashboard asset remains RC9.7-equivalent. Flasher pin unchanged.

## Next build blockers and acceptance
1. Obtain original downloaded factory JSON bytes, review source semantics and supported alternative stop policy; build fail-closed Gen3-to-native converter, validate all five; install read-only factory defaults without occupying user slots or overwriting user storage. Exclude utility profiles. Retire redundant legacy recipe entry paths after behavior tests. Preserve per-stage temperature and verify brew-delta interaction.
2. Wire temporary draft API to Profile Studio and numerical editor, refresh/reconnect and explicit save/readback; integrate immutable one-shot selection only with idle and controller ownership protections. Keep profile changes from affecting an active shot. Persist source identity, dose/output/ratio, names and disabled stages with versioned storage and migration. Implement bounded trusted HTTPS catalog + individual downloads; keep offline fallback.
3. Implement remaining writable coffee-facing settings through verified controller mappings and persistent journals, including startup profile, brew delta, prefill, steam temperature, temperature offset, timer, return home, brightness/sleep, units, hostname, timezone/format. Remove residual legacy warmup UI without changing independent thermal protection.
4. Redesign/recompile Nextion HMI selection-only pages and clock. Verify actual time sync, timezone and DST, Wi-Fi recovery, TLS trust and production authentication/credential storage. Keep control timers monotonic and independent of wall time.
5. Finish controller/volume transition integration and thermal research with independent review. Existing pump and thermal algorithms are not to be rewritten unnecessarily. Full host preflight, fresh target compilation and packaging, reviewed flasher compatibility, isolated USB tests, actual memory/latency measurements, supervised hardware qualification and final release freeze remain required. Scale, manual modes and permanent shot history deferred.

## RC9.9 integration checkpoint (historical)
Native RAM draft UI and shared editor readback, explicit copy/discard, offline factory-source inspection and optional isolated public catalog browser implemented. Actual source conversion, executable factory defaults, one-shot controller selection, durable editor metadata, live catalog verification, machine settings, LCD and operational qualification remain open. See WP60-RC9.9-DEVELOPMENT.md for exact scope and acceptance. RC9.9 is not a release-build candidate yet. Do not treat source review or mocked catalog as execution support. Flasher v1.7 unchanged. Continue from RC9.9; previous roadmap entries are historical. Prioritize resolution of weight-stop/Gen3 semantics and actual integration rather than cosmetic revisions.


## RC10-pre1 development checkpoint (current)

# WP60 RC10-pre1: approved small LCD design and display projection

Status: cumulative development checkpoint based on RC9.9, not RC10 qualification candidate. Existing embedded firmware/candidate identity remains RC9.9 because no target composition, dashboard asset, controller or compiled HMI was changed. No GitHub dispatch, new executable or target compilation. Flasher v1.7 unchanged. Do not use `[release-build]` or attempt operational deployment.

## Latest owner decisions (supersede conflicting historic documents)

- Next-gen native profiles exclusively; five approved modern upstream factory recipes installed offline after verified conversion. Retire redundant legacy recipe entry paths after replacement; retain shared phase/pump/thermal engine and historical reference regression sources. Profile editing is web-only. Preserve overall and optional per-stage temperatures, stage names, skips and source metadata. Community recipes fetched on demand, temporary RAM by default, explicit durable save only, one-shot immutable selection, no remote start.
- Physical brew switch starts and always can end every shot. Default termination is manual, unless the user explicitly selects weight, estimated pumped water volume, or elapsed time on the brew screen (LCD and web). Imported global stop values are suggested targets, not automatically armed; retain original values. Weight option disabled until a compatible qualified scale exists; never replace scale weight with estimated yield. Weight-dependent *phase* exits still require explicit compatibility review. Allow the user to stop an otherwise compatible recipe manually without requiring a scale solely for an optional global stop. No change to independent safety limits, no automatic restart if switch remains on after automatic stop. Latch selection for a shot and require physical switch reset; review failure behavior before runtime integration. Temporary stop choice defaults to manual at startup; the preview also resets to manual on return home, a proposed conservative UX choice to review.
- Nextion approved 320 x 240 landscape. Preparation screen: profile name, clock, readiness, prominent temperature/pressure, Manual/Weight/Volume/Time controls. During extraction automatically show graph, timer and four prominent numeric readings (pressure, temperature, estimated flow, estimated yield), with optional pump demand, water, logical heater request and real target overlays. Show final trace/summary or return home per preference. No profile editor or community browser on LCD. Physical model, fonts, touch performance, waveform capacity, actual HMI and binding need verification. Preserve faults/popups and independent control timing.

## Implemented this checkpoint

- Host-only `esp32-dev/tools/esp32_port/host/lcd_preview/GraphProjection.h`: pure read-only adapter for the existing `TracePoint` data, no new ring or actuator/UART access. Graph bounds x=23..294, y=39..158, fixed display ranges pressure 0..12 bar, temp 85..100 C, estimated flow 0..10 mL/s, estimated yield 0..60 g, optional water 0..100 mL, pump 0..100%, heater logical on/off. These are display ranges, not qualified operating limits. Unknown, nonfinite and out-of-range samples are unavailable rather than zero; line breaks on gaps. Non-overlapping 30-second pages, no extrapolation or target invention. Existing trace/telemetry and all physical paths unchanged. For long shots, the page model presents a new graph window; complete retained trace stays in existing recorder. Final display selection should use last retained nonempty page.
- Standalone interactive `Nextion-320x240-preview.html` uses synthetic illustrative samples only, independent graph scales, large type, preparation/live/summary, optional simulator-only volume/time targets, disabled weight, switch-off interlock, manual default, 1-second sample stepping, 30-second paging, 2x zoom. No actual machine commands. Numeric input controls outside the LCD illustrate a target-edit workflow; actual touchscreen target keypad/Nextion bindings, target overlays and optional curves need implementation. Time shown in preview is a fixed placeholder. No claim of physical touch sizing, actual 5 Hz graph performance or firmware stop behavior.
- Existing `run_wp19_display.py` retains its original sanitizer-enabled test and additionally builds the host projection test. Standalone Chromium test in the preview directory is optional local verification. All 71 mandatory stage definitions unchanged. Updated development lock; original firmware/hmi assets, target headers, dashboard and workflow candidate identity unchanged.

## Verification performed here

See WP60-RC10-PRE1-local-results.txt. RC9.9 five companion checksums passed. Original display test and 115,200 projection combinations passed under ASan/UBSan. Chromium preview passed manual/time/volume simulation, disabled weight, switch reset, power-cycle default and graph window checks. Initial browser assertion used inner_text on SVG, corrected to text_content and rerun successfully; no functionality assertion removed. Source lock, isolated staging/packaging rejection and 71-stage synthetic release rejection fixtures passed. Full host preflight, actual ESP32/Windows builds and all isolated/physical testing not performed. Historical RC9.9 evidence retained separately; not newly executed.

## Next-build acceptance (still open)

1. Verified Gen3-to-native converter and five installed defaults, with latest optional global stop policy above. Preserve source/metadata, dynamic start and temperature/curve/phase semantics; Londinium 9 mL/s exceeds isolated provisional 8 mL/s screen, do not clamp/relax without evidence. Scale-dependent phase exits need review; no estimated weight substitution. Retire redundant legacy recipe routes only after validated replacement.
2. One-shot immutable recipe and stop selection under existing ownership/idle/physical interlocks, persistent stage metadata and durable save/recovery; both web and LCD stop selector. Actual live catalog and isolated target RAM/journal recovery tests. No new controller activation implemented in this checkpoint.
3. Writable approved machine settings and storage: startup profile, timer, brew delta, prefill, return home, steam temperature, calibration offset, brightness/sleep, units, hostname, machine timezone/format. Finish Nextion HMI assets and verified transport bindings for 320 x 240 graph/summary, clock and warmup removal; no recipe editing. Existing independent thermal/pump protection retained.
4. Review and qualify volume-ramp and thermal simulation approaches, automatic line frequency, security/recovery, actual SNTP and TLS. Final compiled memory/latency audit; no rewriting established pump logic unnecessarily.
5. Full host preflight in developer/CI environment; reviewed matching flasher v1.8 or successor compatibility without weakening partition, preserve-data or identity checks. Fresh ESP32/Windows target build and 71 mandatory CI stages, then isolated USB hardware checks. Last documented target success RC8.4.2, run 50440995107-1. Production authentication/security and independently supervised electrical, thermal and pressure qualification required before physical espresso operation. No owner-side developer tools; preserve history/hidden files on existing branches. No paid builds initiated.


### RC10-pre2: Nextion Wi-Fi provisioning (host-only)

See `WP60-RC10-PRE2-WIFI-HANDOFF.md`. The user intends touchscreen Wi-Fi provisioning to eventually replace captive portal/AP provisioning, but removal is deferred. Latest cumulative Nextion preview and host request gate added; no target authority changes. Keep all production and release qualification gates.

### RC10-pre3: explicit 2.4 GHz Wi-Fi band and scan selection

See `WP60-RC10-PRE3-WIFI-HANDOFF.md`. Preview label and fixture filtering, bounded host catalog and exact-SSID dispatch through the host request gate. Actual radio integration, HMI bindings, secure storage and qualification remain open. Captive portal and AP fallback unchanged.

### RC10-pre4 — isolated radio station polling (source only)

See `WP60-RC10-PRE4-WIFI-HANDOFF.md`. Replaced the isolated test worker's blocking association wait with a polled decision, checked AP evidence/address before saving, retained AP/captive fallback, and tested the pure policy. Actual SDK compile and radio behavior unverified. Nextion UART bindings, scan catalog integration, cancellation reconciliation, production credential protection, and physical qualification remain open. No operational controller changes or paid build. Existing 71-stage release gate retained.

### RC10-pre5 — combined isolated Wi-Fi scan and brew UI contract

See `WP60-RC10-PRE5-INTEGRATION-HANDOFF.md`. Shared scan snapshot wired into isolated web source and USB bench request/list/select path; actual Nextion UART and SDK execution remain open. Host-only brew UI state covers approved readiness, manual pressure/flow choice, Done-only stop targets and rinse navigation. Actual controller mode, stop/rinse, persistence, factory profile conversion, HMI assets, and all target/physical qualification remain open. This supersedes conflicting older LCD UX descriptions. Keep AP/captive fallback; no paid build or flasher change.

### RC10-pre6 — combined native local selection, shadow manual pressure and auto-stop policy

See `WP60-RC10-PRE6-INTEGRATION-HANDOFF.md`. Full native local catalog adapter and selection mailbox service entry points, pressure regulation selection in shadow controller, and a host-tested time/estimated-water auto-stop policy candidate are added. Corrected inherited trace/telemetry mirror drift; all 25 copies match. Actual HMI bindings, factory conversion, online recipe execution, stop/rinse integration, settings persistence, full preflight and target/device qualification remain open. No paid build, no flashable firmware, no production authority. Continue with larger combined checkpoints; do not remove recovery AP until touchscreen provisioning is qualified.

### RC10-pre7 — shadow auto-stop execution, local Done bridge, factory admission review

See `WP60-RC10-PRE7-INTEGRATION-HANDOFF.md`. Time and estimated-water stops now execute before regulation in the shadow brew session. One-shot arming is local/idle only, with correlated bounded display intents and expiry; physical release and existing profile completion remain authoritative. Weight remains unsupported. Factory audit distinguishes optional global suggestions from measured-weight phase dependencies and unresolved screening issues, without installing recipes. All 26 controller mirrors match. Physical HMI/UART, radio binding, profile conversion, rinse, persistence, full preflight, actual target compilation and physical qualification remain open. Captive portal/AP and flasher unchanged.

### RC10-pre8 — stop target persistence, rinse lifecycle and native touch contract

See `WP60-RC10-PRE8-INTEGRATION-HANDOFF.md`. Stop preference A/B journal and POSIX Done-only persistence composition tested; automatic stop remains unarmed on reboot. Local rinse lifecycle and retained shot identity tested, without pump control or actual trace exclusion. Optional native touch-frame decoder and proposed page/component contract tested; physical HMI assets and UART/service integration still pending. No change to radio recovery, controller algorithms, stage definitions or flasher. Target LittleFS ownership, web synchronization, factory conversion, rinse execution, full preflight, compilation and physical qualification remain open.

### RC10-pre9 — shared stop preference owner, local catalog USB bridge, clock text

See `WP60-RC10-PRE9-INTEGRATION-HANDOFF.md`. Shared revision-checked stop target preference service wired to isolated ESP32 NVS A/B keys, authenticated HTTP route and local USB test commands. No persistence of arming, no remote start. Existing local native catalog exposed through USB test list/select/receipt, and 12/24-hour clock display projection host-tested. Actual Nextion panel assets/UART, web stop target controls, device storage qualification, timezone/DST persistence, factory profile conversion, rinse hydraulic command, full preflight, compile and hardware qualification remain open. Captive portal/AP recovery and 71 mandatory stages unchanged.

### RC10-pre10 update

Clock presentation supersedes previous holdover/placeholder UI decisions: blank until a fresh valid network time sample, blank on detected disconnect or stale sample. WAN-only loss while Wi-Fi remains associated is bounded by existing SNTP freshness, not immediate detection. Isolated web stop-target panel now shares revision-checked preference storage with USB; Done-only saving verified in focused Chromium tests. Physical Nextion, production settings/timezone persistence, factory recipes, online execution and rinse remain integration blockers. See RC10-pre10 handoff for test limits.

### RC10-pre11 — shared device display preferences and timezone projection

See `WP60-RC10-PRE11-INTEGRATION-HANDOFF.md`. Isolated device NVS source now owns six display preferences with revision-checked HTTP/USB access and a Done-only web save. Device clock projection uses bounded DST-aware zone data; web clock follows saved device zone/format and remains blank without valid time. Physical display application, factory/online native execution, rinse hydraulic control, production settings ownership, full preflight, compile and physical qualification remain open. Captive portal and AP retained. No paid build or new flasher.

### RC10-pre12 — proposed Nextion component contract and isolated page frames

See `WP60-RC10-PRE12-INTEGRATION-HANDOFF.md`. Fixed, bounded Nextion-format text projection for home, local profile catalog, display preferences, completed shot summary and Wi-Fi network list is now connected to the isolated USB service source. Five proposed pages and 32 fields host-tested, including blank offline clock, saved units and targets, scan tokens and sanitized labels. No physical UART, new .HMI/.TFT or font asset; actual touch bindings, factory/online execution, rinse hydraulics, full preflight, ESP32 compile and physical qualification remain open. No paid build or flasher change. Captive portal and AP recovery retained.

### RC10-pre13 — isolated touch selection and Done-only stop preference composition

See `WP60-RC10-PRE13-INTEGRATION-HANDOFF.md`. Sixth proposed page and two text destinations, explicit context-tagged bench touch commands, local row selection through the existing mailbox, and Done-only stop preference save through the existing journal owner. Host composition and regression tests passed; no physical UART binding, actual HMI/TFT, operational arming or pump authority. See handoff for consolidated remaining release items. Captive portal/AP preserved; no paid build or new firmware.

### RC10-pre14 — graph transport, display edits and local manual selection

See `WP60-RC10-PRE14-INTEGRATION-HANDOFF.md`. Seven proposed display pages, 40 fixed text fields, existing trace-backed line-command batches and live numeric fields, revision-checked local display preference editing, and isolated local manual pressure/flow selection through the existing mailbox. No physical UART, new compiled HMI, factory recipe conversion, rinse hydraulics or operational machine integration. Factory source review and shadow controller regressions passed; all five requested functional milestones still require additional work as listed in the handoff. No paid build or flasher change. Captive portal/AP recovery preserved.


## RC10-integrated status
See RC10-INTEGRATED-HANDOFF.md for the current runtime integration, outstanding operational features, and fresh CI workflow instructions. This supersedes the prior pre14 checkpoint.

### PCBv3a peripheral startup update

See `RC10-PCBV3A-PERIPHERAL-STARTUP.md`. Hardware-facing acquisition now has a separate opt-in ESP32 startup entry and USB report path. Default SDK probe remains inert and the release/flasher gates are unchanged. Operational boot, output backend, actual calibration application, full display, factory profiles, rinse, and operational settings remain open. No SDK or physical build was performed.

## Integration source update (unverified)
See RC10-INTEGRATION-SOURCE-STATUS.md for exact changes and remaining blockers. This is not a completed machine release.


## RC10 PCBv3a actuator-port source

See `RC10-PCBV3A-ACTUATOR-PORT.md`. Physical output sink source connected to the existing controller transaction, not installed by current startup targets. Uncompiled and unqualified; no new tests or builds. Other operational integrations remain outstanding.

## RC10 calibrated controller inputs

See `RC10-PCBV3A-CALIBRATED-RUNTIME.md`. The hardware-facing acquisition workers now feed restored sensor coefficients into the existing controller mailbox path on calibrated shadow startup. Current setup remains inert/acquisition-only; actuator approval is not established. Uncompiled, untested source.


## RC10 rinse and immutable factory catalog integration
See `RC10-RINSE-INTEGRATION.md` and `RC10-FACTORY-CATALOG-INTEGRATION.md`. Ordinary rinse and the first native factory record are connected in source to existing controller/selection paths; four source-only factory references remain blocked. Actual startup/output authority, HMI, remaining settings, Wi-Fi and qualification remain open. No firmware tests or compilation performed.

## RC10 five native factory variants
See `RC10-FIVE-FACTORY-VARIANTS.md`. Five immutable source-level native records, explicit adaptations, unchanged original recipes and protections. No new tests or compile.

## RC10 network discovery and authenticated online profile UI
See `RC10-NETWORK-DISCOVERY-INTEGRATION.md`. Shared station scan and authenticated dashboard paths implemented in source; no operational enrollment, actual HMI, physical output authorization or compile evidence yet.

## RC10 audited keyboard and session Wi-Fi rejoin
See `RC10-WIFI-REJOIN-AUDIT.md`; host compile defects repaired, session join/rollback connected to the existing radio owner. Nine host suites passed, not an ESP32 build. Protected enrollment/persistence, actual HMI and remaining operational integrations remain outstanding.


## Latest consolidated continuation
See `RC10-CONSOLIDATED-THERMAL-STARTUP.md`: steam/delta controller apply with trusted journal restore/commit, first factory profile startup, authenticated network restore adapter, audited shared dependency copies. Ordinary persistent writes, protected credential store, first enrollment, online Nextion, delivery calibration, actual HMI and qualified startup remain open. No ESP32 compile or physical approval.

## RC10 functional consolidation
See `RC10-FUNCTIONAL-CONSOLIDATION.md`. Existing 71 stages preserved; focused checks added within WP39. No ESP32 binary or physical approval.

## RC10 delivery, persistence and protected enrollment integration
See `RC10-DELIVERY-PERSISTENCE-INTEGRATION.md`. Local reviewed delivery fitting and boot restore, a controller/service maintenance handoff, and authenticated encrypted enrollment boot storage are implemented. Four targeted host suites passed; the external inhibit provider, protected key/generation owner, normal provisioning/settings workflow, physical qualification and ESP32 compile remain open. All 71 mandatory release stages are retained. Nextion artwork deferred.

## RC10 preference/delivery capture continuation
See `RC10-PREFERENCE-DELIVERY-CAPTURE.md` for actual implementation paths and limitations. Staged stop/display journal commits and live delivery interval export are integrated in source. No change to physical authority, legacy source or mandatory gate definitions; no qualified binary. Host suites WP27/WP34/WP40/WP42 passed.

## RC10 reviewed delivery import and presentation settings
See `RC10-DELIVERY-IMPORT-PRESENTATION.md`; no hardware approval, no target build, no release gate changes.


## Latest continuation - Wi-Fi lifecycle and local commissioning
Use `Gaggia-RC10-Wifi-Local-Commissioning-Source.zip` as the current cumulative source. See `RC10-WIFI-LOCAL-COMMISSIONING.md` for the first-connection, offline discovery, hidden SSID, protected save/reconnect/forget and actual gated setup composition. Wi-Fi firmware paths now require an actual provisioned local identity and trusted protected key/generation provider; operational AP/captive portal and the real board-local independent inhibit/commissioning provider are not implemented. Measured references, target SDK build, full 71-stage verification and physical qualification remain outstanding; Nextion artwork deferred. Historical status rows above are retained as historical evidence only.

## RC10 native storage and commissioning
See `RC10-NATIVE-STORAGE-COMMISSIONING.md`. User removed additional inhibit feedback, mandatory encryption and captive portal development. Existing machine protections and mandatory verification stages remain applicable. Source-level native save and local commissioning paths integrated; real configuration, calibration, target compilation and physical qualification outstanding.

## RC10 lean source/workflow audit
See `RC10-LEAN-SOURCE-WORKFLOW-AUDIT.md`. All 71 stage definitions retained. The existing sdk_compile stage now includes the acquisition and commissioned setup targets with independent compile-only reports; operational images exclude diagnostic-only anchor files and flags. No actual GitHub run was launched or production binary produced.

## Latest RC10 source revision
`RC10-GUIDED-CALIBRATION-STARTUP-REVIEW.md` records the guided six-reference wizard, startup review generation and remaining limitations. Not a qualified release.
