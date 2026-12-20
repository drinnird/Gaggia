# RC10 Wi-Fi keyboard source continuation

Base: uploaded Network Discovery source. Added page 30 to the existing native UART service and editor contract. Supported scanned rows open a bounded password draft, with case, symbols, digits, space, delete and back. Only character count is sent to the panel; no password echo or logging. Draft expires after 60 seconds and is wiped on non-idle state, stale telemetry, cancel or leaving the page. Connect is deliberately disabled: the protected enrollment owner, credential commit and rollback are not implemented. This is not completed provisioning. Hidden SSID, visibility toggle and actual editor scripts remain outstanding. No physical output or storage authority changed.

Remaining: protected first-time enrollment and reconnect/persistence; Nextion online browser; machine settings; delivery calibration; operational startup and authorization; actual HMI/TFT/fonts. No tests or compilation performed. No binary. Do not deploy to connected machine.
