# WP60 RC8.2 - Nextion save-status and service admission

Cumulative source from RC8.1. RC6 remains the last documented CI-verified source; RC4 remains the last isolated device-tested baseline.

## Implemented

- Legacy trigger 8 now requests a read-only profile journal status from the profile service on a fresh known page, with the same idle and transaction gates. The display distinguishes unavailable, no verified record, last verified record matches, unsaved changes, and uncertain storage. Status describes the whole resident profile library, not individual unsent form fields or a live filesystem scan. It never writes, queues a save, or grants maintenance authority. On changed catalog generation, the service rejects the intent; the adapter rejects a stale save-status notice before composing its display batch.
- The service checks action/page and generation again before dispatching an HMI intent. Unsupported factory reset, defaults restore and scale requests display explicit unavailable messages. No profile conversion, factory erase, scale actuation or permission has been added.
- Five save-status cases and invalid/stale requests are host tested. The POSIX cross-interface test checks dirty status without creating a journal file, then checks matching status after an explicit authorized host-fixture commit. Existing profile API and runtime integration suites passed.
- Version marker, package lock, development manifest and release verification fixture updated. Existing 71-stage gate and cost controls retained. Synthetic bench functionality unchanged.

## Limits and next action

This is a partial Nextion completion checkpoint, not the planned paid integration build. Permanent Nextion saves, persistent selected profile, verified legacy default recipe conversion and restore, reset authorization, scale interface, credential persistence and isolated integration image remain open. Legacy dose/preset controls need a lossless mapping; native global stop weight alone cannot represent their separate values. No target compilation, real UART, LittleFS, physical test, or GitHub run was done. Full host preflight was not executed. Keep RC4 on the isolated module; do not flash the compile-only probe or connect the module to the machine or adapter. All eight physical qualification stages remain open.
