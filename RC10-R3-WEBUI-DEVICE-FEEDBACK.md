# RC10 R3 device feedback source candidate

Based on RC10 R3 Device Test CI Fix2. No flashable binaries; not a verified release. Use isolated USB testing only.

- Passwordless USB root auto-opens dashboard; HTTP remains HTTP. Authenticated operational login remains required.
- USB HTML gzip negotiation (270225 identity bytes, 71712 gzip bytes); identity fallback retained, header buffer 640 bytes, optional TCP_NODELAY, immediate initial telemetry scheduling. Real load time and flash/RAM footprint need target measurement.
- Removed static HTTP password warning (explicit confirmation for plaintext credential submission remains). Removed brew-setting explanatory copy and revision label.
- Idle target separate from synthetic measured temperature; isolated setting journal commits at the next editable service window rather than waiting for profile debounce. Existing recipe overrides preserved. Physical persistence/restart needs hardware validation.
- Browser temperature units applied to brew/steam/native recipe controls; canonical Celsius storage, calibration and export retained.
- Included five community sources in embedded library; automatic conversion on open for compatible source, read-only compatibility report and Unload profile for incompatible source. Validation not bypassed. Removed separate source editing/export controls from ordinary UI. Unload closes editor, not active controller selection.
- Selection confirmed by receipt and live controller ID/revision; active card and extraction heading updated. Temporary selection is labeled Temporary profile. Operational Nextion refresh hooks updated for shared preference revisions; not physically tested.

## Verification in this environment
- Generated assets deterministic check and directly runnable JS regressions passed; adaptive guide requires its runner-supplied output argument and was not executed here.
- Monitor regression passed with ASan/UBSan, including new selection name and exact response bounds checks.
- USB passwordless HTTP/TLS regression passed at O0 after enlarging the response header; earlier combined O1 run caught the header overflow before the correction, and the entire corrected O1 suite was not rerun.
- Offline Chromium focused smoke passed: bundled cards, auto native chart, temporary selection heading, unsupported read-only report and unload.
- Full browser/CI suites not completed; earlier long browser suite did not complete and historical calibration fixture showed a hidden delivery control. Full target build, actual startup timing, ESP32 reboot persistence and Nextion hardware qualification outstanding. No claim of a successful release build.
- Original mandatory release stage contract preserved. The 566-entry development lock is refreshed; original legacy source baseline unchanged.
