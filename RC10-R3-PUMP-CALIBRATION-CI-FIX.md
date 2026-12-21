# RC10 R3 complete pump calibration - browser CI correction

Baseline: Complete Pump Calibration source candidate. Evidence: GitHub Actions log archive logs_137514636520.zip, 2026-12-21.

- The source lock, packaging rejection fixtures, native calibration and automated pump browser suites passed on GitHub. The native HTTPS browser fixture failed on initial navigation because its 256 KiB host pipe reply cap was smaller than the 290874-byte identity HTML asset. The child could block writing the unread response, masking the first failure with a shutdown timeout.
- Raise only the host fixture reply bound to 1 MiB, check the complete identity asset byte for byte over actual loopback TLS, close the read pipe before waiting for an abandoned child, kill on cleanup timeout, and report relay errors without masking the primary exception.
- Update the stale compatible-community import assertion to test native editor conversion, phase count, target, and unchanged saved profile count. Keep the incompatible Londinium read-only screening check.
- No target firmware, generated assets, physical authority, calibration limits, Windows flasher or release gate changes. Update the source lock for the revised host test. The 71-stage release contract remains unchanged.
- Local checks: 575 source hashes and audited legacy source, generated dashboard/CSP verification, exact native HTTPS identity response, diagnostic cost guard, release gate rejection fixtures, offline preview and Wi-Fi browser regressions passed. Direct Chromium URL navigation is blocked by the local administrator policy; the native regression uses its existing CA-verified HTTPS bridge instead. Target compilation, full hosted CI, hardware and TFT qualification remain outstanding.
