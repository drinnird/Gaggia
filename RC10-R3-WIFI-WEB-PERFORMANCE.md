# RC10 R3 - Wi-Fi and WebUI performance candidate

Baseline: RC10 R3 Shared Pump Wizard UX. This is a cumulative source candidate, not a compiled ESP32 image or a physically qualified release.

## Changes

- Browser requests retain one owner and one in-flight request. Queued explicit actions take the next available slot; page entry and refresh are scheduled immediately. Settings/catalog hydration uses 100 ms gaps instead of 1 s; receipt polling retains its pacing and failed requests use bounded backoff. Mutations are not automatically retried. Idle live telemetry is due every 1 s and shot summary every 3 s; active telemetry is due every 400 ms and shot summary every 500 ms. Due telemetry, summaries and trace pages share the service fairly. These are scheduling targets, not guaranteed on-device periods. Calibration uses a 250 ms polling delay in active stages and 1 s otherwise; simulation no longer monopolizes the service while idle.
- Isolated USB HTTP body writes are bounded at 4096 bytes rather than 1024. Receive buffers and TLS write size remain unchanged. The isolated transport may perform up to two consecutive complete writes per worker step; partial writes or transport wait stop the burst. Production controller transport retains the default single operation. USB clean closes allow immediate next admission, but failure cooldowns remain. The listener backlog is two per isolated listener, with only one active connection. TCP_NODELAY is retained in USB and enabled on the operational socket.
- Public isolated dashboard root has encoding-specific SHA-256 ETags and private revalidation. A matching tag returns 304 with no body. API/authentication responses and operational HTML remain no-store. Existing request admission, session, origin, CSRF and TLS checks remain.
- Isolated station requests WIFI_PS_NONE to avoid modem-sleep latency (may increase power consumption; the return result is logged). SDK scan/join status is checked at 50 ms intervals instead of every iteration. Existing reconnection/backoff and permission policies remain. Physical machine radio power-save policy and task priorities are unchanged.
- Existing serial health interval now also reports WEB_USB_PERF: loop_gap_us, web_step_us, storage_us and synthetic_us are maximum durations within the reporting window; accepted, completed, failed and timeouts are counters since listener startup. No new periodic diagnostics task or per-request logging was added.
- Host-only Wi-Fi SDK stub now declares RSSI to match the operational status field.
- Dashboard assets regenerated; development lock updated. Legacy files, calibration functionality, controller safety authority, 240 MHz CPU configuration, flash/package protocol and 71 mandatory release stages preserved.

## Transfer estimates

Final isolated dashboard: 320135 bytes identity, 83296 bytes gzip. At full 1024-byte writes the compressed body requires at least 82 writes (prior asset 82716 bytes required 81). At 4096 bytes it requires at least 21. With two successful writes per isolated worker step, the ideal body plus header transfer takes about 11 write steps. Partial writes, TCP window, TLS, scheduling, and RF conditions may change actual timings. No device benchmark has been performed. Matching cache revalidation avoids sending the dashboard body; API data remains live. Single-connection scheduling and per-request connections remain; this is not a concurrent HTTP or persistent-connection redesign.

## Verification

Completed host checks: generated asset consistency and JavaScript policy tests; isolated USB HTTP/TLS sanitizer regression (cache, encoding, admission, write burst and partial-write bounds); lifecycle and 28 real OpenSSL TLS exchanges under sanitizer; station retry/rejoin and SDK syntax tests; complete Quick, Advanced, standalone verify and restore Chromium workflow using the C++ service; offline dashboard and mocked Wi-Fi browser tests; isolated package safety and release gate tests. These are host and synthetic network tests, not radio, target compilation or physical machine tests.

The full 71-stage CI suite, ESP32 target compilation, full native HTTPS browser fixture rerun and actual device throughput are unverified in this environment. No compiler toolchain was available for the ESP32. Operational hardware remains subject to the existing qualification process. No flasher change is needed.

## Device evaluation

Build the complete source through the existing GitHub Release workflow. Flash only the isolated USB candidate on the disconnected ESP32. In browser developer tools Network, compare initial dashboard load, ordinary refresh (conditional 304 when cached), API duration and responsiveness during calibration. Use a normal refresh with cache enabled for the cache test, not a hard refresh. In the Windows Flasher serial monitor, capture WEB_USB_PERF lines during idle monitoring and during a calibration run. Compare loop, web, storage and synthetic maxima with observed delays; log the actual connection quality and whether HTTP or HTTPS was used. These data will help isolate remaining latency without changing machine-control timing.
