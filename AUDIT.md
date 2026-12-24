# ESP32 v1.1 audit and release handoff

Baseline: GitHub Actions 51522535244, commit 5d0c7be5d5f4de8b53416fe5b8adb56fb9a3fde9. Reviewed development image, not independently hardware qualified. This revision changes documentation and CI publication, not machine-control code, operating settings, hardware protections or the reviewed platform input. Do not conflate operator attestation or host tests with physical qualification.

## Findings and changes

- The real build inventory contains 70 stale paths absent from the intended source, excluding the generated reviewed header. These include the retired runtime/passive bench, old validators, milestone documentation and IdleRelief.h. Replace the tracked source from a fresh clone, rather than overlaying a previous working directory. A separate removal inventory lists the precise paths. Keep the active source, tests, original Blackpill reference and deferred Nextion sources.
- Successful reviewed operational builds now publish the exact inner Gaggia-operational-firmware.zip and SHA-256 sidecar using the existing v1 release protocol. Compilation remains read-only; only the short publication job receives contents:write. Diagnostic requests, fast verification and failed builds do not publish. Releases are marked prerelease, not latest stable. No external token or automatic flashing. The release points at the actual compiled commit. No Nextion build is required.
- Firmware composition remains the original ESP32 WROOM, 4 MiB, 60 Hz, PCBv3a Rev-B, nominal ADS1015 and ULKA E5 PSM. Factory and optional calibration and adaptive relief are configured; this is a static configuration and host test finding, not proof of machine behavior.
- Existing profile range 9 bar; factory estimation domain 10 bar; controller boundary 11 bar. Flow outside the supported domain can stop an active extraction; the 11-bar boundary does not promise valid flow up to 11 bar. No model or protection changes were made.
- Native HTTP Wi-Fi setup and original USB provisioning remain. Old TLS records and outbound HTTPS community downloads still use compatibility code; do not remove mbedTLS indiscriminately. Fresh USB enrollment can still generate a legacy certificate/verifier silently in the flasher; existing native HTTP records can update Wi-Fi directly. This is a future simplification opportunity, not a new prerequisite.

## Performance evidence (previous actual compiled binary)

| Metric | Value |
|---|---:|
| Reported application flash | 1,491,017 / 1,835,008 bytes (81.3%) |
| Binary size / actual slot spare | 1,497,600 bytes / 337,408 bytes (18.39%) |
| Static RAM | 94,508 / 327,680 bytes (28.8%) |
| Dashboard identity vs gzip | 329,722 / 85,945 bytes; 243,777 saved |
| Actual compile/link | 61.58 seconds |
| Application task stack allocations | 45,056 bytes requested across six tasks, excluding TCB, SDK tasks and other heap allocations |

Controller runs on core 1 (priority 5); pressure/temperature, display, services and online worker use core 0. Three 1-tick polling loops are candidates for scheduler profiling; do not change control scheduling without actual measurements. Largest project static symbols include profile bank (9,988 B), journal (9,160 B) and machine (4,504 B); these are not demonstrably redundant. Existing gzip asset is already linked without its identity copy. Keep partition layout, profile buffers and stacks until runtime high-water/heap measurements support a specific change. Static RAM headroom is not free runtime heap. ISR direct-call IRAM placement passed; indirect calls remain unresolved by static inspection. Timing under Wi-Fi and flash activity, heap low-water, stack high-water, startup/fill, thermal regulation, pressure, real pump accuracy, valve behavior, WebUI and persistence need runtime observations. No physical test, timing guarantee or new safety layer is claimed.

## Local checks for this revision

- Existing reviewed configuration preflight: passed; all four feature flags configured.
- Embedded dashboard generator --check: passed (gzip/identity/CSP).
- Machine integration output: 6,080 integrated control releases, legacy idle relief absent, adaptive cases passed.
- Timing regression output: 680,040 decisions, 36,000 valid edges, missing-edge cases and demand decisions passed. Combined shell invocation reached its overall timeout; test logs show the stated results, but do not establish a complete fresh timing suite exit status.
- Optional fast orchestration unit tests: four tests, OK (including deliberately simulated failure and timeout).
- Exact previous inner ZIP: four SHA-256 hashes, image headers, partition geometry/MD5 and app0 selector checked independently against existing Windows validator requirements. No device writes.
- New CI workflow YAML parsed locally; publication has not executed on GitHub. New ESP32 build and Windows .NET compilation are not available locally. The existing flasher should accept this package format; Windows executable behavior remains to be tested.

## Routine release

Normal push to esp32-firmware: compile once, keep Actions diagnostics, publish reviewed build as a prerelease. Public asset name and v1 manifest stay stable for installed flashers. New compatible firmware revisions do not require another flasher update. Incompatible chip, schema or partition changes intentionally require explicit flasher support. Keep the current successful binary for comparison. This audit does not add any runtime interlock, approval gate or mandatory regression step.
