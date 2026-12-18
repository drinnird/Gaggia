# Gaggia ESP32 automated diagnostic suite (WP53)

## One-time setup (recommended: GitHub Actions)

This ZIP is a repository-root overlay. It contains the cumulative WP53 development package, the automated diagnostic runner and virtual-time scenario suite, and an updated `.github/workflows/esp32-development.yml`. It replaces the previous WP52 automated diagnostics overlay, not the existing production firmware. No physical ESP32, PlatformIO installation, manual tests, secrets or Wokwi subscription are required on your computer.

1. In your existing `drinnird/Gaggia` repository, create or select the branch **esp32-development**. Start from the verified build-5-1 commit `fa92ccacad4749b980c0c201c5eb3f32d8bfc025` if starting afresh. Do not use `main` or replace the existing production workflow. If using GitHub Desktop, select the branch before extracting the ZIP.
2. Extract this ZIP into the root of that branch's local checkout, including the hidden `.github` directory. Allow replacement of the prior development overlay files. Commit the added/updated files and push to `esp32-development`. For example, if using a clean checkout with the desired branch selected:
   ```sh
   git branch --show-current
   # Must print esp32-development before continuing.
   git add esp32-dev .github/workflows/esp32-development.yml ESP32-CI-SETUP.md
   git commit -m "WP53 corrective audit and standalone passive bench candidate"
   git push -u origin esp32-development
   ```
3. On GitHub, open **Actions > Gaggia ESP32 Automated Diagnostics** and open the latest run for the development branch. It starts automatically on a push. Once the run finishes, download the single artifact named `Gaggia-diagnostics-<run ID>-<attempt>` (GitHub downloads a ZIP). Upload the ZIP unchanged to the development conversation, whether the run is green or red. No individual tests need to be run or interpreted by the user.

The workflow runs only on the development branch, has read-only repository permissions, does not publish releases, and does not flash hardware. The original main-branch offline release pipeline is left unchanged. Do not manually dispatch the production STM32 workflow on the development branch. GitHub requires a manually dispatched workflow to exist on the default branch; the push trigger is therefore the primary entry point.

If the artifact is missing (e.g. checkout/setup failure, job cancellation, or service outage), download the GitHub Actions run log archive instead. If Actions is disabled, enable it in the repository settings. The workflow retains reports for 30 days and does not cancel earlier runs automatically. Hosted Actions usage is subject to GitHub account limits.

## What runs unattended

WP13 machine integration and WP14 relief/display/runtime gates are required in addition to the legacy behavioral gate. WP14 includes scheduled sensor-mailbox consumption, physical brew/steam input sampling, latest machine-state publication and a nonblocking popup UART step. No tasks launch from the SDK probe; no watchdog is installed or physical actuator driven.

- Verify 23 audited legacy source files and record their hashes, plus hashes of development files and toolchain versions.
- Run all cumulative WP01-WP17 native regressions (GCC, Python, AddressSanitizer, UndefinedBehaviorSanitizer). Original defects are reproduced intentionally; candidate fixes are applied only in disposable source copies.
- Compile and execute 44 virtual-time integration scenarios: 11 scenarios at each of 50/60/100/120 zero-cross events per second. Includes local stop, stale sensor data, overrange pressure, controller stall, missing line events, failed timer arm, missing display, flash request during a session and invalid demand. These use current host models and synthetic safety policies; they are not physics simulation or actual ESP32/RTOS execution.
- Run 121,200 shadow pump timing comparisons, 32 alarm fault/acknowledgement cases, local input and publication tests, and 40 additional virtual integration scenarios. Run 36,000 paired noise/valid-edge scenarios, 20,000 varying-demand comparisons and two-switch notice checks. Run WP09 comparisons against the patched legacy pump code and 960 flow windows, WP10 predictive detector comparisons, consecutive shadow extractions, snapshot/commit checks and fault injections. Verify all thirteen link anchors in the target ELF. Collect an advisory static ELF ISR call-site inventory; a passing inventory stage means the tool ran, not IRAM qualification. No physical actuator access or target execution is performed.
- Run WP11 original phase comparisons, multi-phase shadow extraction transactions, and revised routine-fill and thermal planner tests. No Gen3 recipe execution or physical thermal/fill authorization.
- Required separate WP12 legacy behavioral gate: whole shadow pressure, multi-phase and changing manual-flow traces against compiled original pump/phase code, with shared estimator inputs; 75-second pulls, bounded missed accounting slots, transient pressure transport recovery and true pressure faults. See the compatibility policy and status in `esp32-dev/docs/esp32/`.
- Run session sequencing and heater lease tests, eight fault paths, and sensor worker scheduling tests (no catch-up bursts, explicit invalid results, fresh reads after skipped slots, queue failure).
- In an isolated temporary environment, install PlatformIO Core 6.1.18 and compile and link the expanded ESP32 SDK probe, peripheral, shadow timer, input, session and acquisition step candidates using its pinned platform/framework/compiler configuration (Arduino-ESP32 2.0.17 candidate). This uses the actual target compiler but builds a compile-only, non-operational probe, not the full espresso controller. It records package lists and hashes of build outputs without including flashable binaries.
- Produce `SUMMARY.md`, `results.json`, per-stage logs, source and development hashes, environment context, and SDK package/output details. Attempt independent stages even if the baseline or host regressions fail. A failing required stage makes the job fail, but the report is still uploaded. No full environment dump or repository credentials are intentionally collected; review logs before sharing if using a custom environment with private package mirrors.

The first SDK run requires internet access on the GitHub runner. It does not establish a fully frozen ESP32 dependency archive. Action major tags are not immutable SHA pins and transitive Python packages are recorded rather than completely locked; the production qualification pipeline must address these items later. The old STM32 offline dependency snapshot is not altered.

## Optional local alternative (Linux only)

For a Linux system with Python 3, Git, GCC/G++ and sanitizer runtimes already installed, the same runner works without GitHub or PlatformIO for host tests:

```sh
python3 esp32-dev/tools/esp32_port/diagnostics/run_diagnostics.py --source . --out /tmp/gaggia-diagnostics-local
```

The output directory and matching ZIP must not exist; choose a new name for each run. The script creates `/tmp/gaggia-diagnostics-local.zip` even on a normal test failure. Add `--target` only if you also want the runner to acquire and run the ESP32 SDK in a temporary environment (requires Python venv support and network access). No installation into the system Python or manual test interpretation is required. The GitHub Actions route is preferred if you don't have Linux tools installed.

## Qualification boundaries

A PASS means only that the stages listed as required passed. It is not proof of physical safety, actual machine behavior, networking isolation, or electrical timing. Future stages will add full target compilation and automated software-in-the-loop tests as those modules become available. Bench and actual machine qualification remain mandatory before an operational build can be released. Do not flash the SDK probe. No live machine or physical ESP32 was used in development of this overlay.

Reference documentation: https://docs.github.com/en/actions/concepts/workflows-and-actions/workflow-artifacts and https://docs.platformio.org/en/latest/integration/ci/github-actions.html

WP16 extends the mandatory adaptive_pressure_regressions and machine_integration stages with quiet routine retry exhaustion, manually relieved pressure traces, high-pressure-only warning and separate bounded guard retries. The runtime default remains legacy; do not deploy or copy fixture values to a machine.

WP17 adds the required `timing_placement_regressions` stage and makes the existing ELF inventory reject flash-resident project ISR roots or directly resolved project callees. It does not certify indirect calls, data placement or cache-off operation. Interrupt registrations remain non-IRAM; no physical output is enabled.

WP27 adds the transport-neutral native profile API and mandatory `profile_api_regressions`. The target probe retains 23 anchors; no network listener or credentials are installed. See `esp32-dev/PROFILE-API.md`.

WP33 adds `monitor_api_regressions`, `partition_budget_regressions`, and `sdk_partition_budget`. The isolated SDK probe uses a candidate 4 MiB dual-slot layout; the target check validates the generated partition binary and reports actual image headroom and size-bearing ELF symbols. This changes no production STM32 settings and must not be flashed. See `esp32-dev/WEB-MONITOR.md`.

## WP34 addition
The mandatory `dashboard_regressions` stage uses the GitHub runner's Node.js and G++/OpenSSL toolchain. It checks deterministic embedding, bounded browser data handling and static-page transport; see `esp32-dev/WEB-DASHBOARD.md`. No browser, local provisioning or ESP32 execution is required for this CI run.

WP35 is cumulative over WP34. The mandatory `browser_profile_regressions` stage adds Node.js native editor validation; the existing API and HTTPS tests expand virtual extraction-isolation and real host TLS coverage. Expected 43 diagnostic stages and 30 linked target anchors. The optional local Chromium DOM fixture is documented in `esp32-dev/WEB-PROFILE-EDITOR.md`; no manual test or physical deployment is required.

WP36 adds mandatory `community_preview_regressions`, extends the real host TLS suite and the paired virtual machine-output workload. Expected target run: 44 required stages, 30 linked entry points. No new target entry point or physical startup is required; the existing authenticated path retains the preview implementation.

WP37 adds mandatory `local_enrollment_regressions` and `gaggia_local_enrollment_link_check`. Expected target diagnostics: 45 stages and 31 retained entry points. The local commissioning coordinator is inert in the SDK probe. No network startup or physical deployment is authorized by compilation. See `esp32-dev/LOCAL-ENROLLMENT.md`.

WP38 adds mandatory `profile_temperature_regressions` (46 target-inclusive stages; 31 retained entry points). Native v1/v2 profile interchange and temperature-aware controller selection are compile-only candidates; see `esp32-dev/PROFILE-TEMPERATURE.md`. Do not flash the probe.

WP40 adds the mandatory `persistence_owner_regressions` host stage; the existing storage anchor now links both profile and brew-setting journals. No normal-operation flash writes or remote maintenance entry are introduced. See `esp32-dev/PERSISTENCE-OWNER.md`. The compile-only probe must not be flashed.

WP41 adds `calibration_evidence_regressions` and the 32nd inert target anchor `gaggia_calibration_link_check`. See `esp32-dev/CALIBRATION-EVIDENCE.md`. No live calibration apply, new network route, actual fixture operation or deployment.

WP42 adds mandatory `delivery_calibration_regressions` and the 33rd inert target entry `gaggia_delivery_calibration_link_check` (50 target-inclusive stages). See `esp32-dev/DELIVERY-CALIBRATION.md`. Offline evidence evaluation only; no live calibration, acquisition, deployment or changes to normal brewing.

WP43 adds the required `pump_wizard_evidence_regressions` host check and inert `gaggia_pump_wizard_evidence_link_check` target anchor. The cumulative target run requires 51 diagnostic stages and 34 anchors, including all WP42 checks. See `esp32-dev/ADAPTIVE-PROFILE-PUMP-WIZARD-ROADMAP.md` for the approved sequence and release blockers.

### WP47 consolidated diagnostics
WP47 is cumulative over WP46; run WP47 directly without a separate WP46 run. Expect 55 mandatory stages and 37 link anchors. The additional `wizard_service_regressions` stage covers nonblocking shadow mailbox, typed measurement validation, standalone frozen existing/factory verification and exact interpolation regression. The probe remains inert; never flash it. All preceding stage requirements remain unchanged.

### WP48 consolidated diagnostics
WP48 adds the mandatory `wizard_capture_regressions` stage and `gaggia_wizard_capture_link_check`. Expect 56 diagnostic stages and 38 anchors; anchor count is now generated from the actual required set. The service candidate is inert; no local authorization hardware or physical actuation is enabled. See `esp32-dev/WIZARD-CAPTURE-SERVICE.md`.

### WP49 consolidated diagnostics
WP49 is cumulative over WP48. New required `calibration_adaptive_regressions` (C++ sanitizer and Node) and three inert link anchors. Expect 57 stages and 41 retained target entries. `esp32-dev/CALIBRATION-ADAPTIVE-WP49.md` defines current preview-only scope and storage restrictions. No physical actuation or production flash authorization.

### WP50 guided adaptive profile diagnostics
WP50 is cumulative over verified WP49 (57/57, 41 anchors). New required `adaptive_guide_regressions` runs Node draft generation and the actual C++ native decoder/observer under sanitizers. Expect 58 stages and 41 anchors. No new physical actuation. Real Chromium DOM regression remains optional locally and uses a synthetic API. See `esp32-dev/ADAPTIVE-GUIDE-WP50.md`.

### WP51 runtime provenance and pump decision efficiency
WP51 is cumulative over verified WP50 (58/58, 41 anchors). New required `runtime_provenance_efficiency_regressions` covers exact WP50 pump-math differential checks, immutable shot provenance and paired shadow releases. Expect 59 stages and 41 retained compile-only anchors. See `esp32-dev/RUNTIME-PROVENANCE-WP51.md`. No deployment.

### WP52 shadow runtime integration
WP52 is cumulative over verified WP51 (59/59, 41 anchors). Required `runtime_integration_regressions` covers qualified advisory versus rejected adaptive runtime evidence, task health and corrected Nextion target state; existing machine and wizard gates additionally exercise phase provenance, canonical recipe recovery and prepared verification handoff. Expect 60 stages and 44 retained compile-only anchors. See `esp32-dev/RUNTIME-INTEGRATION-WP52.md` and `esp32-dev/WP53-AUDIT-GATE.md`. No deployment; WP53 hardware readiness remains conditional on audit evidence.

### WP53 corrective audit and independent passive bench
WP52 CI failed (53 PASS, 3 FAIL, 4 SKIPPED); WP51 is the last verified target. WP53 fixes the Arduino macro collision and splits the timed-out host test while preserving all comparisons and sanitizers. The required target run has 63 stages and 44 retained SDK-probe anchors. The new independent passive bench is compile-only pending GitHub verification. It has no machine source/forced anchors and is intended only for an electrically disconnected standalone USB ESP32 after review. No binaries are uploaded; never flash the full SDK probe. See `esp32-dev/WP53-AUDIT-RESULTS.md` for unresolved audit and qualification gates.

### WP54 runtime USB bench
The WP54 overlay preserves WP53 cumulative gates and adds runtime dependency equality, composition, scenario regressions, separate SDK runtime compile and symbol inspection (68 expected). See `esp32-dev/RUNTIME-BENCH-WP54.md`. The separate firmware overlay replaces the existing automatic release workflow filename on `esp32-firmware` so only the WP54 runtime USB package is published. No target executable is produced locally. Do not flash the machine SDK probe.

### WP55 unified release
Continue using `esp32-firmware` as the only required build/release branch. The WP54 v1 release-family names and 71 mandatory stage identities remain fixed for flasher v1.1. WP55 expands the runtime, packaging and ISR audit checks inside those existing groups. See `GITHUB-WP55-FIRMWARE-BUILD.md` and `esp32-dev/WP55-NETWORK-RUNTIME.md`. Only the isolated synthetic USB bench is exported. No change to original firmware or machine authority.
