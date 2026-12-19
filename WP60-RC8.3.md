# WP60 RC8.3 - Stored credential foundation

Cumulative source from RC8.2. RC6 is still the last documented target-CI pass, and RC4 the isolated device-tested baseline.

## Implemented and locally tested

- Shared network input validation for new enrollment and credential restoration.
- Fixed canonical versioned in-memory record for SSID, Wi-Fi passphrase, TLS certificate/private key and the existing PBKDF2 verifier. No plaintext owner password is included. Explicit lengths, bounds, reserved/padding checks, verifier validation and buffer wiping. The record is plaintext and MUST NOT be persisted directly or logged. Caller-owned copies and views have explicit lifetime obligations.
- Host-instantiated enrollment restoration path: independent authenticated-record admission and local/network permission required, TLS setup and verifier installation before station start, no listener until link readiness and subsequent service admission, no new password derivation during restoration. Failure tears down acquired resources. There is no target adapter or automatic boot caller for this path.
- Enrollment suite exercises maximum sizes, malformed/truncated input, denied admission, timeout, cancellation, failed acquisition/TLS/verifier/radio and a genuine owner login using the restored verifier; existing KDF and cancellation regressions pass. The authentication flag is simulated trust, not a cryptographic storage check. The certificate and radio are fixtures.
- Updated release marker and source/package locks. Existing 71-stage gate and cost controls retained. No synthetic bench behavior change apart from marker.

## Limits and next action

Actual credential persistence is NOT implemented. Require a reviewed protected storage backend with device binding, authenticated encryption, rollback policy, key lifecycle, atomic replacement and recovery, and a trusted local commissioning/maintenance boundary. No unencrypted credential disk file, no remote provisioning, no default credentials, no physical authority. Target compile and full cumulative host preflight remain pending. Permanent Nextion saving, defaults/reset/scale, selection persistence, certificate renewal and isolated integration image remain open. Do not spend a paid build merely for this checkpoint or flash the compile-only probe. All eight physical qualification stages remain open. Keep RC4 on the isolated ESP32, disconnected from the machine and adapter.
