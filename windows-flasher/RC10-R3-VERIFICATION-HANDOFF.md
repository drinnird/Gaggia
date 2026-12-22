# Windows Flasher 1.9 RC10 R3 verification support

Based on the supplied v1.8 HTTP-default source and RC10 R3 CI Fix 3 firmware workflow. That workflow uploads verification diagnostics and an HTML preview, but does not publish a flashable package. No operational package protocol was supplied.

- Full and fast diagnostic summaries open in a separate read-only dialog, with an explicit untrusted-report notice. The previous package is cleared before inspection; no report is a FirmwarePackage.
- Source and HTML preview ZIPs are explicitly identified. Unknown archives continue to the existing strict package validator; firmware ZIP limit remains 4 MiB. Local inspection is capped at 32 MiB and diagnostic summary at 64 KiB.
- Historical isolated USB package validation, GitHub gate proof, partition rules, flash commands, data-preserve checks, and HTTP default are unchanged.
- New tests are included in the existing Windows build workflow. No .NET SDK was available locally; C# tests, Windows compilation, UI and hardware were not executed. Archive markers and sizes were checked directly against the supplied diagnostic, source and historical passive fixture ZIPs.

Build on esp32-flasher using Gaggia Windows Flasher Actions. This is source only. No operational firmware, calibration or physical qualification is supplied or implied.
