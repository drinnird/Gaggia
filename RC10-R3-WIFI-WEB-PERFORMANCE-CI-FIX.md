# RC10 R3 Wi-Fi and WebUI performance CI correction

Baseline: Wi-Fi & WebUI Performance source candidate. Report: logs_137619803602.zip, browser verification stage. No target compilation was reached.

## Failure and correction

The hosted native browser test reached the incompatible Londinium import. The automatic `/api/v1/community/convert` operation and the fallback `/api/v1/community/preview` operation share a native service-wide 1,000,000 microsecond admission interval. The faster browser scheduler no longer inadvertently provided that gap. The fallback received HTTP 429 instead of an inspection report. Temporary RAM profile upload, save, select and discard also share an independent one-second admission interval.

The browser now tracks separate admission groups for these two services. A queued request in either group waits until 1,050 ms after completion of the preceding request in that group. This is a conservative client-side interval; the server remains authoritative. Other requests and reads retain their existing scheduling. There is no automatic retry or new concurrent request. A queued action can still be cancelled on tab hiding. The native rate limit, authorization, CSRF, machine-control and storage authority are unchanged. Concurrent clients can still receive a rate-limit response; the browser does not guarantee exclusive service access.

All three embedded dashboard assets were regenerated with their CSP and, where applicable, gzip and encoding-specific cache tags. The manifest is updated. The isolated dashboard is now 321088 identity bytes / 83621 gzip bytes. The original Wi-Fi performance changes, RSSI SDK-stub correction and 71-stage release contract are retained.

## Local checks

- JavaScript dashboard regression, including the new deterministic service pacing tests: passed.
- Full Profile Studio real Chromium synthetic API regression including request priority: passed.
- Full native Chromium/C++ sanitizer fixture via local HTTPS bridge: passed, including the previously failing incompatible-profile import and compatible conversion, RAM-profile changes, persistence/reboot and authorization. Exact identity asset (319966 bytes) verified over TLS. The final additional explicit status-code assertions were added after this run started and have not been rerun; the original workflow assertions did pass.
- Generated asset consistency, development and legacy integrity check (575 development files), diagnostic cost guard, 71-stage release gate rejection fixtures: passed.

Direct Chromium loopback mode used by CI, entire 71-stage CI suite, ESP32 compilation and physical device performance remain unverified. This is a complete source candidate, not a flashable release. No Windows flasher update required.
