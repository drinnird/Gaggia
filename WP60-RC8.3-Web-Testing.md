# WP60 RC8.3 web interface testing increment

This is a source and browser-testing increment on RC8.3, not RC8.4 or a new flashable firmware. Existing firmware identity, 71-stage release gate, isolated runtime bench, and machine authority restrictions are unchanged. No local tools are required for the owner: GitHub Actions installs the browser dependencies on the hosted runner. The existing explicit release-build trigger remains unchanged.

## Test the interface now

Download the standalone `Gaggia-Web-Interface-Preview.html` file and open it in an ordinary desktop browser. Use the demo password `demo` (never your real Wi-Fi or owner password). The exact embedded application UI is used; the API is a synthetic fixture shared with the DOM regression. All test data resets on refresh; no connection to an ESP32, real storage, or machine outputs is possible through the preview. The preview CSP denies network connections and the fixture never calls real fetch. This is not a credential, server-side validation, or persistence test.

Test the live extraction charts, native profile creation/editing/deletion, profile-specific temperatures, phase ordering, favorites, import/export, guided adaptive draft, Gen 3 inspector, brew-temperature settings, diagnostics and calibration measurement form. The top test controls toggle stale telemetry, busy/idle receipts, lost connection, catalog generation conflicts, lost create response, calibration fixture and simulated session revocation. The demo API is approximate and is not a substitute for native C++ validation or real calibration. Do not use demo recipes or readings as qualified machine settings.

## GitHub workflow

The existing release-marker-triggered workflow now performs the full real Chromium DOM test plus offline preview smoke test before the existing diagnostic and target build stages. It publishes the preview as a separate Actions artifact (never inside the flat flashing ZIP). Browser tests run fresh, regardless of host regression-cache status. They fail the job if unsuccessful. No second workflow or extra runner cycle is introduced, but Chromium installation and browser testing will increase runner time. The test artifact is independent of a successful firmware release and is not a firmware file.

## Remaining device work

The firmware currently published by the existing workflow is still the read-only synthetic USB bench; it cannot serve this interface. Do not flash it merely for this source change. To reach ESP32 browser integration, implement and inspect the distinct no-output runtime composition with real HTTPS/session, profile/settings service, telemetry, maintenance-scoped persistence and commissioning adapters, and add its own artifact/authority contract. Secure credential storage and recovery remain open. All physical qualification gates are unchanged. No real firmware, physical test or GitHub run was produced by this increment.
