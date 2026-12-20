# RC10 fast development CI / full release CI

Based on Fix5. Firmware, SDK versions, partition layout, the 562-file development lock and 71-stage release manifest are unchanged. No new firmware binary is provided.

## Usage

Actions > Gaggia ESP32 Verify and Release > Run workflow > esp32-firmware. Select `fast` (default) for development and compiler troubleshooting; select `release` for full release verification and automatic prerelease publication. Normal pushes still do not start a paid job. A push with `[release-build]` still runs full verification. `full_regression` applies to release mode only. Fast output is diagnostics only, never a flashable artifact. If GitHub shows old dispatch inputs, use the updated workflow on the branch and check the default-branch registration; do not trigger the old workflow accidentally.

## Changes

Fast mode checks source integrity, partition-budget unit tests, embedded dashboard consistency and compile orchestration, then builds SDK probe, acquisition-only and local commissioned targets with the existing pinned SDK. The commissioned target retains its denied fixture if no reviewed header is staged. It inspects primary partition budget and ISR inventory and retains the additional-target audits and failed-link maps. It runs 13 fresh selected host suites after successful compilation. No browser install or legacy USB package builds. Fast mode does not publish releases, cannot satisfy the old release evidence schema, and has read-only repository permissions. Full release mode retains all existing tests and automatic prerelease publication.

## Audit of all 71 original stages

| Stage | Fast mode |
|---|---|
| adaptive_guide_regressions | Full release only |
| adaptive_pressure_regressions | Full release only |
| browser_profile_regressions | Full release only |
| calibration_adaptive_regressions | Full release only |
| calibration_evidence_regressions | Fresh host suite |
| community_preview_regressions | Full release only |
| compat_editor_regressions | Full release only |
| dashboard_regressions | Full release only |
| delivery_calibration_regressions | Fresh host suite |
| environment_gcc | Implicit environment/checkout; no separate diagnostic record |
| environment_git | Implicit environment/checkout; no separate diagnostic record |
| environment_python | Implicit environment/checkout; no separate diagnostic record |
| gen3_wire_preview_regressions | Full release only |
| host_regressions | Fresh host suite |
| https_lifecycle_regressions | Full release only |
| legacy_behavior_regressions | Full release only |
| live_display_regressions | Full release only |
| local_enrollment_regressions | Fresh host suite |
| machine_integration | Fresh host suite |
| machine_settings_regressions | Fresh host suite |
| monitor_api_regressions | Full release only |
| native_json_regressions | Full release only |
| partition_budget_regressions | Fresh equivalent check |
| passive_bench_composition | Full release only |
| persistence_owner_regressions | Fresh host suite |
| profile_api_regressions | Full release only |
| profile_journal_regressions | Fresh host suite |
| profile_library_regressions | Full release only |
| profile_selection_regressions | Fresh host suite |
| profile_temperature_regressions | Full release only |
| pump_wizard_evidence_regressions | Full release only |
| pump_wizard_sequence_regressions | Full release only |
| resource_efficiency_regressions | Full release only |
| response_budget_regressions | Full release only |
| runtime_bench_composition | Full release only |
| runtime_bench_dependencies | Full release only |
| runtime_bench_regressions | Full release only |
| runtime_display_regressions | Full release only |
| runtime_integration_regressions | Fresh host suite |
| runtime_packager_regressions | Full release only |
| runtime_provenance_efficiency_regressions | Full release only |
| scenario_compile | Full release only |
| scenario_run | Full release only |
| sdk_compile | Fresh equivalent check |
| sdk_install | Fresh workflow setup (not full gate record) |
| sdk_isr_inventory | Fresh equivalent check |
| sdk_link_anchor | Compilation and additional-target symbol checks; full primary anchor inventory only in release mode |
| sdk_link_symbols | Compilation and additional-target symbol checks; full primary anchor inventory only in release mode |
| sdk_outputs | Compilation and additional-target symbol checks; full primary anchor inventory only in release mode |
| sdk_packages | Fresh equivalent check |
| sdk_partition_budget | Fresh equivalent check |
| sdk_passive_compile | Full release only |
| sdk_passive_symbols | Full release only |
| sdk_python_packages | Full release only |
| sdk_runtime_compile | Full release only |
| sdk_runtime_envdump | Full release only |
| sdk_runtime_package | Full release only |
| sdk_runtime_symbols | Full release only |
| sdk_venv | Fresh workflow setup (not full gate record) |
| sdk_version | Full release only |
| shot_trace_regressions | Full release only |
| source_commit | Implicit environment/checkout; no separate diagnostic record |
| source_integrity | Fresh equivalent check |
| station_owner_regressions | Fresh host suite |
| task_launch_regressions | Fresh host suite |
| timing_placement_regressions | Fresh host suite |
| web_connection_regressions | Full release only |
| web_password_regressions | Full release only |
| web_session_regressions | Full release only |
| wizard_capture_regressions | Full release only |
| wizard_service_regressions | Full release only |

The separate browser workflow step (Playwright/Chromium, profile DOM, delivery wizard DOM, native HTTPS, standalone preview, Wi-Fi DOM and isolated web package) is full release only, except embedded dashboard consistency, which runs in both. Rejection and packaging fixtures remain in the full release. This is a deliberate coverage reduction for development, not evidence reuse or a claim that omitted tests passed on new source.

## Measured basis for estimate

| Run | Previous pre-SDK diagnostics | Selected 13 suites | Reduction |
|---|---:|---:|---:|
| 50592679474 | 1195.18 s | 272.87 s | 77.2% |
| 50669067139 | 1170.66 s | 268.80 s | 77.0% |
| 50673524117 | 1611.69 s | 386.12 s | 76.0% |

Last run included two timed-out suites; these are retrospective sums, not measured new workflow elapsed time. Browser setup and build time are additional. A compiler error now stops before selected host suites. Actual fast-mode duration, target linking, and DRAM/runtime heap qualification remain unverified.

## Local verification

- 562/562 source hashes and legacy baseline verified.
- Existing compile orchestration: 7 tests passed.
- Existing partition budget: 6 tests passed.
- Embedded dashboard/CSP check passed.
- New fast workflow orchestration: 4 tests passed, including simulated compile failure, subprocess failure/timeout, virtualenv path preservation, and publication separation.
- Workflow YAML parsed; mode default and publish job dependency verified.
- No target build, full host suite, or hosted Actions run performed. Existing flasher v1.8 compatibility is unchanged because no firmware or pinned source files were modified.
