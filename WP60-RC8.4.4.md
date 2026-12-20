# WP60 RC8.4.4 - dual protocol browser network setup (source candidate)

USB-isolated synthetic test only. Never connect this composition to the machine,
adapter, mains, sensors or actuators. Not hardware qualified.

- Both HTTP port 80 and HTTPS port 443 serve the same embedded synthetic dashboard
  and all supported APIs, including network status, scan, connect and forget. No
  forced HTTPS redirect; no login password. Tokens are origin/transport-specific.
- HTTPS uses a locally generated certificate; verify its SHA-256 fingerprint against
  the USB console. HTTP is plaintext including Wi-Fi passwords and session tokens.
  Use a separate test network, not a trusted home/production network. HTTPS is preferred
  for sending secrets, but not mandatory for this synthetic image.
- Fallback SSID Gaggia-RC844-Web-USB is open; manually open http://192.168.4.1 or
  https://192.168.4.1. Wildcard DNS and HTTP probe redirects offer a captive portal.
  Automatic browser popup is platform-dependent. HTTPS interception is not attempted.
- Network tab: Refresh status, Scan, select a supported WPA/WPA2 test SSID or enter
  manually, enter password, choose Remember network, Connect. The radio changes to
  station mode if association succeeds. Obtain the assigned IP from the router or
  USB console. On failure, reconnect to the fallback AP. USB provisioning remains
  available. No password is returned by the API or intentionally printed to serial.
- Saved Wi-Fi uses existing unencrypted test NVS record; profile/settings journal
  layout unchanged from RC8.4.3. Compatible preserve-mode reflash is designed to
  retain data. Reboot/reflash retention needs physical verification.
- Flasher v1.6 is the matching source candidate, with RC8.4.2/3/4 source evidence
  verification and original preserve-data checks. The API token build fix is retained.

Verification: C++ host WebConnection and WebSession regressions passed (including
HTTP and HTTPS synthetic sessions, cross-transport rejection and captive redirect;
production plaintext remains rejected). Dashboard/CSP and isolated packaging fixtures
passed. Offline Chromium with mocked Wi-Fi API passed. Direct-origin browser test
blocked locally by policy, and is configured in GitHub Actions for both schemes.
The new Wi-Fi/radio/DNS target code, actual SDK compile, .NET compile, direct-origin
browser test, 71-stage cumulative CI and device tests are pending. No binary generated.

GitHub branches: esp32-firmware and esp32-flasher. Firmware commit marker:
[release-build] WP60 RC8.4.4 Dual HTTP HTTPS Network Setup
Flasher commit: Windows Flasher v1.6 - RC8.4.4 Dual Protocol Support
