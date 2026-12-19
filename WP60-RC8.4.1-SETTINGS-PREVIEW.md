# Settings UI checkpoint (RC8.4.1 cumulative build fix)

This is a development UI increment, not an RC9 release or a new qualified firmware. All 19 original global legacy EEPROM settings are present in a responsive settings inventory. Values were checked against the supplied Black Pill EEPROM defaults; raw values are not necessarily equivalent ESP32 settings. Active profile selection is handled separately in the profile library. The existing default brew-temperature API and idle/receipt semantics remain unchanged. No new target configuration writes, storage, calibration or physical authority were implemented.

Offline browser preview: open the provided HTML, sign in with `demo`, select Machine settings. Apply preview draft changes browser memory only; discard restores the applied preview values; restore preview defaults stages the original legacy defaults. Refresh resets the simulator. Preview validation is not target or hardware validation. On the embedded dashboard all 19 legacy reference fields are disabled and preview actions hidden.

Tests executed: real Chromium offline preview (including invalid preview value rejection, draft apply/discard/defaults, no extra API writes, zero external HTTP(S) requests); real Chromium production asset DOM fixture (19 disabled fields and hidden preview actions); settings JS unit suite (131 decimal values); embedded CSP hash regeneration and verification; 413-file development source lock with no extras and legacy source checks. No ESP32 SDK compile, GitHub run, or hardware test was performed. Existing build fix and CI test paths retained. Consolidate with backend mappings and storage before a new paid build unless specifically testing the existing native candidate.

## User menu refinement

Retain eight legacy fields: brew delta, basket prefill, return home, steam temperature, temperature offset, heater power parameter, warmup mode and LCD sleep. Default brew temperature remains separate. Remove pump/electrical, scale, LED/disco/RGB and main/brew divider fields from both preview and embedded menu; retain original audited legacy code. Automatic frequency detection and internal scale tare/calibration are design requirements, not newly implemented or qualified functionality. Tare can establish zero offset; gain requires a verified calibration reference. No change to electrical/thermal authority or device write paths. Additional menu items are deferred pending user input.

RC8.4.2 supersedes this historical UI checkpoint: HPWR removed; seven legacy reference preferences remain. See WP60-RC8.4.2.md.
