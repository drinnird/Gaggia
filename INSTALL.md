# Build and verification

## GitHub Actions

**Next build checkpoint:** run **Gaggia ESP32 Production Verification** with `build_mode: fast` on `esp32-firmware` now. It has no machine-commissioning environment dependency, compiles the actual operational setup call graph using the existing always-denied compile-only header, checks that the operational symbol survives linking and uploads `Gaggia-fast-diagnostics-<run>-<attempt>`. It does not export a deployable image. Share that artifact or the failed step log. This can run before the independent operating configuration is completed; it is more informative than a generic interface-only link.


1. Replace the old source tree on the `esp32-firmware` branch with this complete archive (including `.github`). Commit deletions as well as additions; do not merge the old and new ZIP contents.
2. Use **Gaggia Operational Firmware Build** (push to that branch or manual dispatch on it). Manual dispatch defaults to `require_reviewed: true`, so a missing reviewed configuration fails before installing PlatformIO instead of silently producing an interface-only image. For an intentional compile/link diagnostic with no reviewed configuration, uncheck `require_reviewed`. The protected GitHub environment may still require repository-side approval. The workflow validates source hashes and portable startup policies, installs PlatformIO 6.1.18, builds the pinned ESP32 target, inspects image/partition/ISR composition as applicable, and uploads `Gaggia-operational-<run>-<attempt>`.
3. Download the Actions artifact and inspect `operational-build.json`, `compile.txt`, and the partition/ISR reports. The inner `Gaggia-operational-firmware.zip` retains the original flat image layout for the existing flasher. Generic builds are **interface-only**, not operational releases; automatic public publishing is disabled in this development workflow.
4. For a genuine reviewed candidate, use the existing protected `machine-commissioning` environment secret `GAGGIA_REVIEWED_STARTUP_JSON`. `FACTORY-PLATFORM-REVIEW-TEMPLATE.json` now contains only the 14 independently supplied machine fields (down from 26). Twelve omitted or null factory fields inherit the existing profile envelope, original steam preferences and the supplied pressure/session bounds. Unknown physical limits, timing and review evidence remain unset. No mandatory measured pump or pressure records are needed on the reviewed factory path. Leave `runtimeCalibration` null for the built-in fixed-sensitivity pressure tare; an explicit multipoint policy is optional. Leave `automatedPump` or `adaptiveRelief` null unless their corresponding policies are supplied. Optional adaptive relief and pump wizard policies still require compatible reviewed limits. Never use synthetic test fixtures as physical machine input.
5. If a build fails, download `Gaggia-build-diagnostics-<run>-<attempt>` from Actions artifacts when available. It contains preflight, policy regression, toolchain installation and available full compile/inspection logs, but no partial firmware images or generated review header. Also save the failed Actions step log. The ESP32 SDK build has not been run locally because the pinned toolchain is unavailable. The manual **Gaggia ESP32 Production Verification** workflow is optional for wider regression coverage; native Nextion build remains separate.

## Local host checks

From the repository root:

```sh
python -B .github/scripts/stage_wp54_development.py --check-only
python -B .github/scripts/test_operational_config_preflight.py
python -B esp32-dev/tools/esp32_port/web/embed_dashboard.py --check
python -B esp32-dev/tools/esp32_port/run_wp15_adaptive.py
```

For the complete existing host diagnostic suite, use `.github/scripts/local_preflight.py --full --out <new-directory-outside-source>`. Tests do not establish physical qualification. Optional browser checks need Playwright and Chromium.

## Existing device behavior and installation boundary

Do not flash an interface-only artifact expecting pump/heater/valve authority. Reviewed builds require independent safe output behavior, operating limits and runtime interlocks. Keep the original independent pressure and thermal protections. Preserve user data for routine firmware updates. Wi-Fi provisioning is separate from reviewed machine startup; the WebUI uses trusted-LAN HTTP, not owner authentication. The new dashboard opens on the extraction panel. A native matching TFT is built separately; legacy TFT files have been removed to avoid mixing display protocols. No physical machine testing or new TFT compilation has been performed here.

## Factory feature verification

The operational workflow now executes the optional-pump lifecycle regression with the actual factory coefficient (0.2225) at 60 Hz, for both 60 and 120 zero-cross edges per second. The host-only simulation tests nominal warm startup without a correction record, optional Quick and Advanced calibration, durable save and reboot. The existing failure cases remain. The configuration preflight constructs Quick, Advanced and Verify plans against the nominal registry, and rejects impossible stage counts even at the maximum whole-cycle mains rate. These are necessary conditions only, not measurements of physical delivery.

The build manifest includes `configured_features` (`factory_nominal`, `pressure_zero_adjustment`, `pump_wizard`, `adaptive_relief`). These flags report the generated configuration, not live hardware or readiness. No physical operating limits or evidence were inferred. A build with optional policies absent is not claimed to include those features; the build summary makes this visible. The actual hardware approval and cold-start local fill gesture are unchanged.
