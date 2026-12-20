# RC10-integrated — isolated USB integration candidate

## Status and scope
This supersedes RC10-pre14 as development source, not as flashable firmware. The existing ESP32 target is an isolated synthetic web service, not an operational machine target. This revision replaces its canned shot trace with a continuously stepped MachineShadow controller and shared telemetry/trace. Do not connect this candidate to the espresso machine, adapter, mains, sensors or actuators. USB-only testing on the disconnected ESP32, after independent flasher compatibility review, is the intended target.

## Integrated workflows
- Native library selection, manual pressure and flow selection, and immutable temporary native draft selection reach the same simulated brew controller. A USB bench-only switch event starts/stops the simulated pull; selection alone does not start it. A temporary draft is consumed once, with no persistent recipe copy. Authenticated revision-checked draft selection is exposed in the isolated web editor.
- Done-only local stop-target saves use the existing journal and arm the next synthetic pull for time or estimated pumped volume. Off disarms; weight remains unarmed. Web preference saves store values without arming. Switch release is required before another pull. Fixed the normal-stop final estimate so trace and telemetry retain the stopping sample. Fault invalidation remains intact.
- The web graph now reads the same controller-produced trace (192 points, approximately 38.4 seconds at 5 Hz). Longer shots can exceed that retained window. Simulated rinse navigation and switch lifecycle preserve the completed trace, but do not command a real hydraulic rinse.
- Existing Wi-Fi/AP recovery and preference services retained. No new physical Nextion UART or compiled HMI/TFT assets; no actual rinse outputs or operational machine settings mapping. Five factory source definitions retained but not installed as executable recipes. External catalog conversion, persistent stage metadata and actual hardware authority remain unresolved.

## Verification
See RC10-INTEGRATED-VERIFICATION.txt. Eight targeted host suites completed successfully. Full browser suite did not finish; full preflight, target SDK compilation, actual panel/radio tests and physical machine qualification are not completed. 71 mandatory stage definitions unchanged. The last known actual target compile predates this revision. No new binary or flasher produced.

## Fresh CI build
Apply the archive contents at the repository root of the esp32-firmware branch, preserving .github and esp32-dev. Review the changes and run the existing Gaggia ESP32 Verify and Release workflow manually on esp32-firmware with full_regression enabled. A successful build should produce the distinct Gaggia-WP60-RC10-integrated-Web-USB-Candidate.zip; do not reuse or relabel older binaries. Review the stage evidence, packaging integrity and independent flasher compatibility before any USB-only isolated test. This does not qualify connected machine use. No GitHub dispatch or SDK compile was performed here.
