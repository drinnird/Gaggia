# Gaggia RC10 R3 — completeness and efficiency audit

## Scope and baseline

Audit of the actual supplied `Gaggia-RC10-CI-Output-Fix-Source.zip` plus `Gaggia-RC10-Nextion-R3-Build.zip`. The combined source passed all 562 locked-file checks before changes. The latest cumulative `Gaggia-RC10-R3-Refined-WebUI-Source.zip` produced in the earlier conversation is not available in the current filesystem. Its queued profile workspace and library changes have not been applied or re-audited here. The accompanying four-file patch is deliberately independent of those WebUI changes; it must be applied to the latest cumulative source only if all four input file hashes and its current source lock match. Do not replace the latest source with the older baseline.

Historical target metrics below come from the supplied GitHub diagnostics archive for run 50687787550-1, not a fresh target build and not the current R3 image. Host tests are not physical qualification. No paid CI or flashing occurred.

## Executive findings

1. The most important completion issue is commissioning, not cosmetic UI: operational startup requires actual reviewed configuration and accepted calibration. The first pump references cannot be gathered using an operational boot that already requires accepted delivery calibration. A separately reviewed local acquisition procedure is required. Do not fabricate measurement records or change admission to make an unqualified machine run.
2. Pressure and thermocouple have working reference-capture, fit, NVS and boot-application code in the isolated commissioning path. Native WebUI only exposes diagnostic reads. Neither a rendered wizard nor a successful synthetic calculation means onboard calibration is available. USB accessibility is a known hardware constraint. Resolve the locally operated workflow on the intended installed machine before declaring those wizards complete.
3. Pump capture and import use the same measured-volume fitter and journal. The older advanced wizard is a different experimental architecture and already excluded from the lean operational image. Do not revive a second estimator or duplicate its capture service just for UI reuse.
4. Online browsing has two transport paths (browser and Nextion) but the same native recipe schema and controller admission. Consolidate the user experience without duplicating conversion rules, profile banks or selection paths.
5. Retain the eight custom records until memory budget and persistence migration are addressed. The previous compiled operational binary had only 17.75% application partition headroom; the present image has not been compiled.
6. Implemented and tested one bounded heap optimization in this audit: an individual online recipe fetch no longer allocates a second full catalog. No changes to timing, actuator commands, pressure/thermal limits, admission, authentication, storage authority or Nextion R3 hooks.

## End-to-end feature trace

Paths are relative to `esp32-dev/tools/esp32_port` unless noted. Source-connected means there is a concrete path in the available baseline; it does not mean target hardware was tested.

| Feature | Owner and end-to-end path | Finding / required closure |
|---|---|---|
| Brew temperature | `web/machine_settings.js` and Nextion thermal settings → `target/MachineSettingsApi.h` → settings mailbox → controller admission → `BrewSettingsJournal` | Source-connected; idle application and persisted readback must be verified on actual commissioned target, including rejection and restart. |
| Steam temperature / brew delta | Web and panel → `ThermalPreferenceApi` → thermal mailbox → `ThermalPlan` → heater owner → journal | Source-connected; host WP39 passed. Preserve binary heater request semantics and all protection limits. No new water-temperature compensation parameter requested. |
| Startup recipe / basket prefill | Web and panel → `BrewingPreferenceService` → selection/controller → brewing journal | Source-connected; WP39 includes startup fallback/reconciliation. Browser nested read continuation was addressed in later UI source but cannot be re-audited here. |
| Display, clock, return home, shot timer | Web and panel → `DisplayPreferenceService` and journal; `native_nextion_service.h` uses the values for page transitions | Source-connected; save receipt and committed state must be shown consistently. One visible setting per function. R3 panel location differs from web category, but keep shared ownership. |
| Stop targets | `StopPreferenceService` → staged save → controller-owned Storage handoff → durable receipt; separate selection/arming | Saving a preference does not arm a stop. Preserve explicit arming and physical brew switch. Weight stop not operational without actual scale support. |
| Factory/custom profile selection | `ProfileLibrary` / `FactoryProfiles` → `ProfileApi` → `ProfileSelection` → `MachineShadow`/`LegacyProgram` | Five immutable factory presets plus eight custom records. Real load/selection and revision check exist; saved versus active distinction must survive redesigned UI. |
| Native profile edit/import/export | `web/profile_editor.js` → `NativeProfileJson` → `ProfileApi` → library → `ProfileJournal` | Native v1/v2/v3 schemas; preserve exact units, disabled sentinels and advanced parameters. New clickable workspace, type-aware fields and two-tab layout still queued in unavailable latest source. |
| Online profiles (WebUI) | Browser fixed public GitHub catalog/blob requests → `CommunityPreviewApi` / `Gen3Compatibility` → native editor or temporary draft API | Existing fetch/inspect/convert path. Do not silently accept unsupported recipe semantics. Unified library sync, chart preview and direct compatible RAM use still need UI integration. Direct Sprofiler not verified. |
| Online profiles (Nextion) | `native_nextion_service.h` → `OnlineProfileService` → `target_online.cpp` (bounded TLS worker, Git object validation, conversion) → local temporary selection | Source-connected; panel catalog paging/preview selection exists; full recipe preview not implemented in R3. Need real TLS heap, clock, cancellation, stale link and matching display test. |
| RAM profile | `TemporaryProfileApi.h` `/api/v1/draft`, `/draft-select/`, `/draft-save/` → `ProfileSelection` or library | Existing upload, one-shot selection and save separation. Integrate into ordinary Use profile UI with receipt checking; selecting never starts a shot. Temporary consumed/rejected state must be reflected on both screens. |
| Adaptive | `LegacyProgram`, `AdaptiveRuntimeObserver`, v3 recipe metadata, guide/preview | Conventional fallback only, not live learned adaptive control. Do not advertise a fully operational learning algorithm. Unsupported legacy estimator flags require reviewed mapping. |
| Wi-Fi | `target_station.cpp` and `native_nextion_service.h` → scan/keyboard/rejoin/save/forget → ordinary store; `routeDevicePreferences` exposes authenticated discovery/save/forget | Native credential selection remains on touchscreen. Isolated WebUI has separate test provisioning; do not treat it as operational native credential entry. Real association, rollback, reboot and target radio verification outstanding. |
| Pressure / thermocouple | `target_peripheral_boot.cpp`, `PeripheralCalibration.h`, `sensor_calibration_nvs.h`, `target_io.cpp`; native `/api/v1/calibration/sensors` | Actual fit and read-only diagnostics exist. No native WebUI reference collection/fit/save route. User wants local machine procedure, not separate remote utility. Capture on actual reference equipment, reviewed acceptance, durable readback and safe boot application need a real shared workflow. |
| Pump delivery | `LiveDeliveryCapture` → `/api/v1/calibration/delivery-capture/*` → six-run bundle → `pack_delivery_evidence.py` → GDI1 import → `DeliveryCalibrationJournal` → boot model | Capture/export and local reviewed import connected; first-reference startup dependency, interval duration, target scheduling and actual reference volumes remain open. Export is not apply. |
| Extraction & shot tools | `LiveTelemetry`, `MonitorApi`, `ShotTrace`, native Nextion trace rendering and WebUI trace cache | Actual bounded telemetry/trace paths exist. The later separate Shot tools chart and six-shot browser session history cannot be checked without the latest ZIP. Permanent onboard shot history remains deferred. |
| Startup / controller / actuators | `sdk_probe/src/main.cpp` → `target_local_commissioning.cpp` / reviewed header → task launch → `target_shadow.cpp`, `pcbv3a_actuator_port.h` | Default setup is inert outside specific commissioning modes. Review configuration/measurements absent. No new inhibit feedback hardware or encryption mandate added; preserve actual existing protections. |
| Nextion physical display | R3 runtime contract, `native_nextion_link.h`, `native_nextion_service.h`, `HmiPageWire.h` | 14 pages and 114 paired touch controls statically verified. Genuine HMI/TFT compile, actual fonts, UART timing, physical screen events and full recipe preview still outstanding. |

## Memory and performance audit

### Historical target evidence (run 50687787550-1)

| Metric | Value |
|---|---:|
| Local commissioned image binary | 1,509,280 B |
| App slot | 1,835,008 B |
| Binary headroom | 325,728 B (17.75%) |
| Static RAM reported | 91,060 B |
| Profile bank static symbol | 9,988 B |
| Profile journal static symbol | 9,160 B |
| Six configured task stacks, sum of declared sizes | 45,056 B |

Static RAM headroom does not equal free runtime heap; the ESP32 Wi-Fi stack, TLS, allocated buffers, task stacks and fragmentation need target measurement. Do not reduce stack sizes from host estimates. The diagnostic probe forcibly retains code for link checks; its size is not the operational image size.

### Verified change — recipe-fetch workspace

`OnlineProfileService::Reply` previously embedded a 64-entry `OnlineCatalog` even for a single recipe request. The retained catalog also retained the enclosing reply, including an unused native recipe. Split the catalog into a request-specific owning pointer, allocated only when refreshing the catalog. Transfer it to the service without copying on successful catalog response; a recipe fetch has no catalog allocation. Allocation failures leave the mailbox idle; cancellation cannot free a worker's in-flight reply. Preserve the existing catalog size, bounds, epoch checks, deadlines, Git SHA and native conversion. No new protocol or firmware authority.

| Host x86-64 ABI measurement | Before | After |
|---|---:|---:|
| Reply object | 10,472 B | 1,256 B |
| Retained catalog payload object | 10,472 B | 9,224 B |
| Catalog plus in-flight recipe reply (object bytes, excludes allocator overhead/TLS/blob) | 20,944 B | 10,480 B |

The single-fetch reply is 9,216 bytes smaller (88.0%). With an existing catalog, the combined object footprint is 10,464 bytes smaller (50.0%). A catalog refresh now performs two bounded allocations instead of one, adding pointer/allocator overhead for that operation; it is not a claim of universally smaller peak RAM. Actual Xtensa sizes and heap fragmentation require target measurement.

Four modified files: `target/OnlineProfileService.h`, `sdk_probe/src/target_online.cpp`, `target/test_functional_closure.cpp`, `target/test_sdk_memory_workspaces.cpp`. Existing assertions preserved and extended for second-allocation failure and one-allocation recipe admission. Existing 91-file isolated source closure unchanged on supplied baseline; no new isolated flasher pin change from this patch itself. The later WebUI revision still needs its own pin review.

### Other efficiency opportunities (not applied)

- **Profile capacity:** each additional resident record is roughly 1,240 B on the previous ESP32 build (based on native record symbol), with 1,139 B maximum journal buffer per record. Adding 24 records to both arrays would cost about 57,096 B of fixed memory, before other structures. Keep eight slots. If larger capacity is wanted, design a flash-indexed catalog with bounded active record cache, transactional migration/recovery, and unchanged active extraction memory.
- **ProfileJournal:** full 9,149-byte serialization buffer is always resident. Consider a single bounded service-owned buffer acquired only for boot/commit; preserve atomic readback, corrupt-slot handling and allocation failure behavior. Requires explicit tests and target heap checks, not a blind deletion.
- **LiveDeliveryCapture:** 512 windows, 50 ms minimum separation / 100 ms maximum gap. Host window allocation is 24,576 B. Retains completed evidence until next run or cancel. At 50 ms cadence buffer covers 25.6 s of windows; actual interval varies with service timing. A long capture can overflow and must be rejected. Do not weaken sampling rules to fit a longer run. Provide visible capture limits/progress; release workspace only after positively acknowledged export or explicit cancellation. Test long-run admission and service contention; no assumption all 30 s runs fit.
- **Trace memory:** 768 points, host `SharedTrace` 24,736 B; bounded and allocated at boot. Retain this for reliable live data; do not multiply device trace buffers for shot review. Browser history is preferable while permanent history is deferred.
- **Browser polling:** available dashboard uses serial background requests with telemetry/summary/page rotation and a clock interval. Avoid sending unnecessary summary/page reads when completed shot and revision unchanged; ensure stale/fresh transitions still polled and cancel page jobs on view change. Implement only against current UI and test request counts, slow requests, gap handling and latest-shot detection.
- **Graph redraw:** current baseline sets canvas dimensions and reconstructs plotting data during draws. Cache by trace/reference revision, selected sample, visible curves, theme and dimensions; resize backing store only if size changes. Coalesce pointer updates via requestAnimationFrame. Preserve separate graphs, touch, keyboard and accessibility. Verify against latest chart code before editing.
- **Nextion UART:** R3 already limits active page requests to 150 ms and settings to 500 ms and deduplicates wire frames; preserve paired touch/ack and page context. Measure traffic before further throttling. Do not slow physical control loops for UI performance.
- **Shared service task:** network, capture, storage and panel service share a 20 ms cadence. Profile/status/clock snapshots and work should be reused only when coherent; instrument worst-case execution and capture gap under TLS/flash load before changing scheduler. Controller/ISR timing not part of UI optimization.
- **Online catalog browsing:** keep lightweight catalog metadata, fetch detail on selection, no eager fetching/converting all 64 recipes and no flash writes for browsing. Reuse native conversion and selection for browser and Nextion; direct browser and on-device HTTPS transports serve different deployment constraints and should not be merged blindly.
- **UI asset size:** available authored HTML/CSS/JS total 173,168 B; embedded dashboard is 187,230 B. This is the pre-Refined WebUI baseline, not the size of the latest UI. Generated assets are three variants of one source and separate images; three repository files do not imply three operational copies in flash. Keep one generator, remove genuinely unused production UI markup and legacy-only scripts from the production variant after proving feature closure. Do not embed simulator data, full offline fixtures or duplicate profile editors in production. Measure actual linked flash before proposing gzip/compression; do not introduce a large decompression heap buffer or weaken CSP.

## Orphaned or incomplete paths

- Historical `makeLocalCalibrationCoordinator`, `bindCalibrationUiForLocalService`, advanced wizard bridge: no operational caller; guarded by non-operational build composition. Eleven diagnostic translation units and forced linker anchors already excluded from lean builds by prior audit. Retain host/diagnostic tests for now; do not claim additional production savings by deleting files already excluded.
- `WizardUiApi` legacy presentation: operational `AuthenticatedProfileApi` receives null for the historical wizard bridge; only the native delivery capture path is active. Remove misleading UI from native variant, not the actual six-run measurement path. Do not turn unconnected pressure/temperature controls into fake success states.
- Adaptive learned control: experimental preview/fallback only; retain transparent availability status. Do not expose unsupported legacy fields as operative tuning.
- Original factory source reference UI: not the same as executable factory presets. Remove duplicate browsing controls per queue, retain internal compatibility validation. A source recipe must not be directly executable simply because preview succeeded.
- Captive portal, scale management, permanent shot history, duplicate USB companion for routine calibration: deferred/nonrequired. Do not expand these in this revision.
- Nextion full local/online recipe chart preview and retained summary reopening: explicitly not implemented in R3 README. Complete only with matched HMI contract, shared profile data and actual firmware hook tests.
- Repository-wide reachability/dead code cannot be proven from text search alone: compile variants, template instantiations, conditional paths and link maps matter. Keep reference firmware, host fixtures, and mandatory checks outside production scope. Do not delete test evidence to reduce firmware size.

## Latest queued UI requirements (preserve / implement against Refined WebUI)

1. Two profile views only: My profiles and Editor; categories All/Saved/Presets/Favorites/Online; search, simple custom capacity count, no catalog-generation jargon.
2. Unified import and New profile (including adaptive template); remove Discover, Tools, redundant Build or import, source-reference dropdown and verbose instructions. Sync existing public GitHub catalog; investigate Sprofiler separately. Online preview/edit/validated temporary use/optional save, without consuming slots merely by browsing.
3. Chart phase regions are directly selectable, selected phase highlighted and Profile workspace populated with its applicable settings. Keep target/curve/exit semantics, phase add/duplicate/reorder/delete, optional controls, undo, exact seconds-to-ms and unsaved edits. Align fields and remove redundant graph help. A single shared draft model for all origins, with no repeated editor or unsynchronized controls.
4. Preserve Refined WebUI extraction visualization legend/spacing, shot tools review graph/session history, control-panel back navigation, three settings categories, single return-home setting, collapsed diagnostics, light/dark soft-lime contrast, clickable Wi-Fi list subject to real backend capabilities, and staged pump wizard. No regression to older UI.

## Acceptance sequence for next cumulative revision

- First merge the four-file patch into the latest matching Refined WebUI source and implement queued UI changes. Validate schema/controller requests, RAM one-shot receipt, persistence, stale data rejection, and exact graph/editor values. Review all UI actions against actual API and panel owners; disable unsupported actions truthfully.
- Resolve local installed-machine calibration and first-reference commissioning with approved configuration and actual independent measurements. Use one fitter per sensor/model; preserve authorization, fault handling, reviewed limits and durable readback. Test UI against real handlers, including cancel/fail/rollback/reboot, before claiming end-to-end completion.
- Keep all current R3 hooks unless a matched HMI/firmware change is expressly needed. Verify panel pages/touch pairs, updated UI actions, browser/direct native HTTPS, source pin, and all existing mandatory checks. No lowering verification coverage solely for speed.
- Consolidate one fast target compile after source work, inspect actual `.map`/ELF/partition reports, task stack high-water, minimum free heap/largest free block under TLS and scan/recipe/calibration workload, sample gaps and control jitter. Compare baseline to revised target. Only then consider additional RAM/flash reductions and full release build.

## Fresh verification in this audit

- 562-file source lock before and after guarded patch, audited legacy source unchanged, no extra files.
- WP39 settings/functional closure and workspace allocation tests: passed (ASan/UBSan); second allocation failure, zero-copy catalog transfer, smaller recipe reply and cancellation lifetime verified.
- WP27 profile API including strict host syntax audit of actual profile service in probe/native branches: passed. SDK declarations only.
- WP34 dashboard: passed; 769 overlay comparison cases, trace paging, CSP/framing/auth and 10,000 clock projections. Available older UI, not Refined WebUI.
- WP41 calibration: passed; 1,000 pressure and 1,000 thermocouple synthetic fits, raw receipts and diagnostic endpoint validation.
- WP42 delivery: passed; six-run bundle, GDI1 interchange, fitter, journal/reboot, invalid data and startup manifest rejection. Synthetic measurement data only.
- R3 static package: passed (14 pages, 161 contract objects, 114 paired controls, 59 UART destinations), 236 synthetic commands. No actual panel.
- Embedded dashboard check: passed; 91-file isolated source inspection unchanged for this patch.
- Initial direct functional closure invocation omitted its mandatory temp directory argument; corrected run and full WP39 passed. No failed substantive assertion suppressed.
- Not run: current Refined WebUI/queued changes, full browser/native HTTPS regression on latest source, actual Xtensa compile (including patched network worker), actual HMI/TFT compile, full 71-stage hosted run, real target heap/stack/latency, physical commissioning or calibration. No claim of target size/performance savings or hardware qualification.
