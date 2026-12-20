# RC10-pre13 — isolated touch selection and stop preference composition

Cumulative source from RC10-pre12. Embedded isolated candidate identity remains RC9.9; flasher v1.7 unchanged. No SDK build, paid CI, physical panel or machine testing. Use isolated USB test composition only on ESP32 physically disconnected from the machine, mains, sensors and actuators.

## Changes

- Added a sixth proposed Nextion page (`stopedit`, ID 22) and two fixed text destinations for the heading and draft target. The contract now contains six pages and 34 fields. Existing page/component IDs and legacy HMI/TFT are unchanged.
- `HmiBenchSession` connects a local profile row selection to the existing revision-checked selection mailbox, and stop target editing to the existing preference owner. Press/release must match the active explicit bench context. Reject stale/replayed context, wrong page, out-of-range row, expired press, and conflicting revision. One use on submit/Done/Off. Bounded +/- 1 and 5 adjustments; only Done commits, Off discards the draft. No arming or pump command is sent. Weight remains a configurable preference only; no scale execution.
- New isolated USB commands: `GAGGIA_HMI_TOUCH_LOCAL <offset>` (zero-based multiples of 3), `GAGGIA_HMI_STOP_EDIT <field>` (0 weight, 1 volume, 2 time), `GAGGIA_HMI_TOUCH <context> <page> <component> <edge>` (1 press, 0 release), `GAGGIA_HMI_TOUCH_CLOSE`. Context response `WEB_USB_HMI_CONTEXT <context>` precedes the existing hex frame. Touch reply `WEB_USB_HMI_TOUCH <result> <value>` where result 0 ignored/press, 1 adjusted (value=draft), 2 closed, 3 saved (journal result), 4 submitted (ticket), 5 rejected (result detail if present). Profile rows 5–7 on page 21; stop edit controls 1–6 on page 22. Existing catalog receipt command remains the asynchronous selection receipt owner. Reopen on rejection; receipt submission is not confirmation of controller selection. Other page frame commands and web shutdown close the bench context. A 30-second context and 2-second press limit are bench-only safeguards, not a production touchscreen inactivity/auto-save policy. Physical events do not contain this context; actual panel protocol correlation remains outstanding.
- The USB-only composition explicitly supplies synthetic admission and the existing synthetic storage permit; it is not production authentication or idle-gate evidence. Captive portal and AP fallback remain. No new machine authority, production radio, graph or hydraulic changes.

## Verification

Display and persistence runners passed, new ASan/UBSan composition test passed using both a simple preference mock and real StopPreferenceService with memory-backed A/B slots (Done-only write, reload, concurrent revision conflict). Isolated source/package rejection tests and 71-stage synthetic release fixture passed. 485 development hashes verified and mandatory stage manifest unchanged. Full preflight, browser suite, SDK compile, physical HMI and machine qualification not run. Last documented successful ESP32 compilation remains RC8.4.2 run 50440995107-1.

## Remaining release work

1. Confirm Nextion model; create/compile HMI and fonts, integrate physical UART, page navigation, touch, live graph, Wi-Fi keyboard and provisioning, settings application.
2. Convert/qualify/install five factory recipes, online temporary native execution and persistent stage metadata; do not invent weight-dependent exits or relax flow limits.
3. Promote shadow manual pressure/flow and time/estimated-volume stops to qualified operational integration; implement rinse hydraulics and retained graph exclusion. Weight deferred until scale qualification.
4. Finish operational persistence, settings/web synchronization, clock/network recovery, production authentication/security; retain AP until touchscreen Wi-Fi qualified.
5. Full preflight and 71-stage target build, matching flasher, isolated USB checks, supervised electrical/thermal/pressure and physical machine qualification. Captive portal/AP removal later.
