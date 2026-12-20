# RC10 CI browser fix 2

Input: Actions log archive `logs_136710089585.zip`. The previous packaging gate passed. The first failure was in `web/test_native_web.py:168`, which asserted outdated sign-out warning text after calibration draft protection had been added. The build stopped before SDK diagnostics or compilation.

Corrections:
- Native regression now requires a fresh confirmation dialog matching the actual warning and still verifies that declining sign-out preserves the unsaved draft and authenticated session.
- Isolated native fixture expects its own unavailable-calibration status, not the operational guided-wizard status. The initial local bridge rerun demonstrated this further stale expectation.
- Standalone preview reuses the existing clock node rather than creating duplicate DOM IDs, hides unsupported online/network controls, and models all seven current display preference fields, including shot timer. Its test uses the specific default-temperature button instead of the ambiguous shared label.
- Wi-Fi fixture supplies display timezone, clock format, and timer fields in both intercepted and offline responses. Local preflight --dom now includes the guided wizard and Wi-Fi tests alongside existing checks.

Verification: five browser suites passed locally (Profile Studio and guided calibration under embedded CSP, complete native C++/CA-verified loopback HTTPS bridge, standalone offline preview, mocked Wi-Fi panel). Direct browser navigation attempts were blocked by the local browser's administrator policy, so the exact hosted direct-network and file-navigation modes have not been verified locally. Source staging verified 555 files; the 91-file isolated candidate source pin, actual embedded firmware assets, frozen legacy bench, original Black Pill source, 71-stage contract and GitHub workflow remain unchanged. Packaging, source inspection and compile orchestration fixtures were rerun. No SDK compilation, physical qualification, or paid Actions run performed.

Use this complete replacement source on esp32-firmware and dispatch Gaggia ESP32 Verify and Release on the new commit (or commit with [release-build]). Do not rerun the previous commit. The v1.8 flasher needs no rebuild for these test/preview-only corrections. Automatic prerelease publication remains gated by all verification stages.
