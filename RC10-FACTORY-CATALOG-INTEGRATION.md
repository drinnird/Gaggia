# RC10 - Immutable native factory catalog integration (source only)

Base: Gaggia-RC10-Rinse-Integration-Source.zip. Confirmed Classic Pro / PCBv3a / Rev-B / ESP32-WROOM-32 or 32D / NX3224F028. The original STM32 source and the 71 required release stages remain unchanged.

## Implemented in source
- `target/FactoryProfiles.h` contains a constant native translation of the retained Adaptive Gen3 source transcription. It is identified as **Adaptive (native)**, not an exact Gen3 equivalent and not the native adaptive-learning algorithm. Source digest recorded in the header. The global 33 g target remains a suggestion in the original source, not an armed stop; no measured-weight phase exit is removed. The existing native curve, dynamic start, restriction and stop semantics apply. Manual switch stopping and existing machine limits still apply.
- `ProfileLibrary` accepts a static read-only factory catalog separately from its eight mutable resident user records. The factory record is not saved into LittleFS/NVS or overwritten by user restore. IDs in the reserved range are excluded from new user IDs in a factory-enabled bank; a conflicting/out-of-range legacy journal fails closed. No partition layout or journal encoding changed. Favorite assignment remains user-only for the legacy favorites interface. Factory data uses static const storage; actual placement/size requires the target link map.
- The existing profile API and Nextion local selection mailbox use the combined catalog with the same revision/generation checks, controller admission and selection receipts. No remote start. Factory entries are visible in the native catalog and can be opened as a separate user draft, selected or exported, not overwritten or deleted. Native panel pagination accommodates up to five factory entries plus eight user records. Both the hardware-facing service and machine-disconnected isolated web target reference the same native factory record. The actual hardware startup still does not launch the service/controller.
- Browser catalog distinguishes factory and user counts, prevents factory mutation in the UI, and preserves the user slot capacity. The web assets and isolated staging dependency allowlist are updated. All five original offline source references remain available in Profile Studio.

## Factory status
| Source | Native catalog status | Reason |
|---|---|---|
| Adaptive | Source-level native candidate included | Original preserved fixed pressure/flow sequence; no measured-weight phase exit. Existing native semantics, not qualified Gen3 equivalence or adaptive-learning policy. |
| IUIUIU Classic | Source reference only | Preinfusion measured-weight exit (4 g). |
| Filter 2.1 | Source reference only | Phase 2 measured-weight exit (45 g). |
| Blooming espresso | Source reference only | Bloom/soak measured-weight exit (5 g). |
| Londinium | Source reference only | 9 mL/s flow target exceeds current 8 mL/s community screening envelope. |

Do not silently delete or substitute any of these phase exits, treat estimated water as measured beverage weight, or raise the screening limit to get recipes admitted. Original download bytes and control equivalence remain unverified. The existing source editor permits explicit review of alternate recipes; no such alternative is approved or installed here. The factory record revision must be incremented when native semantics/parameters change in a future build.

## Remaining critical path
1. Finish operational startup composition and trusted output/storage authorization; all current targets remain disconnected/inhibited or compile-only.
2. Complete guided delivery calibration and remaining machine settings, actual Nextion HMI/TFT/fonts, touchscreen Wi-Fi, native online browsing and review of four remaining factory variants. Rinse source path is present from the previous revision but not physically qualified.
3. Compile the integrated ESP32 target, preserve the mandatory 71 stages and independent protections, qualify actual hardware and review flasher compatibility before a connected-machine release. No new tests, firmware compilation, device use or paid build dispatched in this revision. Archive preparation and manifest updates are not firmware verification. Do not flash this source onto a connected machine.
