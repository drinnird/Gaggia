# WP60 RC7 - source-only consolidation checkpoint

RC6 GitHub diagnostics 50421701422-1 reported PASS, 71 fresh stages. RC7 is based on the exact RC6 source ZIP. RC7 is not an independently compiled target or device-tested release. Keep the existing RC4 isolated USB bench; there is no reason to reflash a marker-only synthetic bench. Never flash the SDK probe or connect this candidate to the machine or adapter. All P01-P08 remain NOT_RUN.

## Integrated work

- Preserve the originating page, page-context token, generation, slot and action in all HMI results, including expired reads and delayed selection receipts. Ignore results from a departed page; clear queued notices on page changes. Reject unknown action values instead of falling through to favorite selection.
- Temperature edit intents now carry their originating page. Outstanding queries are invalidated when the actual catalog generation changes, rather than being disarmed by an unrelated same-generation label publication. Reject stale projections and show conflict where possible. No claim of HMI acknowledgment, perfect UART recovery, or actual display execution. A partially sent UART batch cannot be recalled.
- A regular development push to esp32-firmware skips the hosted verification job. Put `[release-build]` in the head commit message when intentionally starting a complete build. Manual dispatch (if available from the repository default-branch workflow setup) also runs the complete gate. The optional `full_regression` dispatch input forces all groups fresh. Otherwise only exact eligible host evidence may be reused; all required target, security and release checks still run fresh. First changed-source run may have no cache hit. No workflow executed in this environment.
- New `.github/scripts/local_preflight.py` gives a fail-fast focused host check, full host-only option and optional real Chromium simulated API test. It writes logs outside the source tree and cannot publish or flash. Use Linux/WSL with Python, g++, Node and existing dependencies; Chromium + Playwright for `--dom`.
- RC7 markers, isolated bench source lock, development manifest and release fixture updated together. WP54 asset protocol, 71 required stage inventory, pinned SDK configuration, fixed image hashes, physical qualification dependencies and original audited legacy source retained. Bench changes only the serial version marker, not functionality.

## Recommended next action

Keep RC7 as an intermediate source checkpoint; do not pay for a separate RC7 build unless diagnosing an urgent issue. Incorporate the next interface and commissioning work before tagging a consolidated RC8 release-build commit. See WP60-RELEASE-ROADMAP.md.

No persistent-write, reset, default restoration, scale, credential provisioning, commissioned runtime or new physical authority is implemented by RC7. Focused host and fixture results are documented in WP60-RC7-local-results.txt. The modified operational UART translation unit requires real target compilation, and the full 71-stage suite has not been rerun for RC7.
