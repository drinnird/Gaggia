# Gaggia ESP32 - WP53 cumulative development overlay

**Not deployable machine firmware.** Retains all prior development candidates and mandatory legacy behavioral regression gates. No changes to legacy source or the STM32 production workflow. The ESP32 probe remains inert: task launch, timer, GPIO input, sensor and display functions are linked but never called. No physical actuator GPIO access. No imported profile can energize a machine.

Extract over the existing `esp32-development` branch, commit and push, then upload the resulting GitHub diagnostic ZIP. See `../ESP32-CI-SETUP.md` for setup. No manual software tests or physical deployment needed. For Linux host-only tests, run `python3 tools/esp32_port/diagnostics/run_diagnostics.py --source /path/to/Gaggia-build-5-1 --out /tmp/gaggia-wp21-report` from this directory.

WP19 adds immutable timestamped read-only telemetry and a serialized nonblocking Nextion writer. The existing popup behavior is retained. Standard page reports select telemetry fields only; no inbound HMI action changes control. Full legacy HMI compatibility, real task timing, actuator qualification and Wi-Fi/web functionality are pending. Physical scales remain disabled; displayed shot weight is an estimate. See `docs/esp32/WP19_STATUS.md` for limitations and test scope.

WP20 adds volatile bounded shot history, termination metadata, cursor-checked CSV rows and read-only JSON data encoders for future graphs. No server or physical actuation. See `docs/esp32/WP20_STATUS.md`.

WP21 adds a native recipe library with revision-checked edits, favorite mapping, validated binary images and simulated two-slot recovery. No real flash writes, HMI editor or executable community import. See `docs/esp32/WP21_STATUS.md`.

WP30 adds a bounded established-TLS request/response connection candidate, authenticated logout and cooperative mbedTLS I/O adapter. No server or network startup is enabled. See `docs/esp32/WP30_STATUS.md`.

WP31 adds the explicit single-client station-bound HTTPS handshake and admission candidate; the compile probe remains inert. See `docs/esp32/WP31_STATUS.md`.

WP32 adds an explicit station owner, DHCP/link identity, reconnect backoff, session revocation and optional local HTTPS discovery. No RF or service startup in the compile probe. See `docs/esp32/WP32_STATUS.md`.

WP35 extends the embedded monitor with structured native profile editing, import/export, favorites and controller receipts, preserving nonblocking one-request browser pacing. Adds a paired 30-second virtual interface-load regression; physical timing under interface load remains unqualified. See `WEB-PROFILE-EDITOR.md`.

WP36 adds authenticated Gen 3 community JSON inspection in the browser, using the exact existing structural parser and compatibility gap inventory. Preview only, no native insertion, selection, or execution. See `WEB-COMMUNITY-PREVIEW.md`.

WP39 adds a controller-owned, RAM-only default brew-temperature setting with a revision-checked mailbox, authenticated read/apply/receipt routes, and a browser settings view. No blocking work or storage operation in the controller path. See `docs/esp32/WP39_STATUS.md`.

WP43 incorporates the owner-approved adaptive-profile and automatic pump-calibration handoff. Implements increment A's bounded calibration evidence/normalization, rate-model preview and premeasurement frozen holdout records. Wizard actuation, apply/rollback, persistence, adaptive profile schema and flow authority are staged B–D, not enabled. See `ADAPTIVE-PROFILE-PUMP-WIZARD-ROADMAP.md`. The previous WP42 preview and all ordinary control paths are unchanged.

WP45 audits resource usage and removes the full duplicate journal bank, uses pure recipe validation, a byte-compatible nibble CRC and bounded contiguous trace-page copies. Retains all 35 probe anchors and every existing regression, adds resource-efficiency differential gate. See `EFFICIENCY-AUDIT.md`.

WP52 adds shadow runtime adaptive observation, single selected recipe ownership, pre-launch mailbox initialization, task health, wizard verification preparation and a Nextion hot-water target-state correction. See [runtime integration](RUNTIME-INTEGRATION-WP52.md) and [mandatory WP53 audit gate](WP53-AUDIT-GATE.md). The probe is not deployable firmware.

WP53 fixes both reported WP52 CI root failures, consolidates bounded service encoders, improves graph/Nextion work and fixes calibration report mappings. See [audit results](WP53-AUDIT-RESULTS.md). A separate standalone USB-only passive bench project is compile-only until verified; never flash the SDK probe or connect the passive bench to machine wiring. All prior required checks are retained.

WP54: [standalone synthetic runtime USB bench](RUNTIME-BENCH-WP54.md) adds dual-core on-device performance instrumentation while retaining WP53 controller logic. No connected machine testing or Wi-Fi/TLS runtime qualification.

WP55: AP-only TLS and read-only bench dashboard with actual network counters, frozen WP54-compatible release protocol, and conservative static ISR lock-address evidence. See [WP55 network runtime](WP55-NETWORK-RUNTIME.md). Still USB-only synthetic bench, not deployable machine firmware.
