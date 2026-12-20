# RC10 - Five native factory variants (implementation only)

Base: Gaggia-RC10-Factory-Catalog-Integration-Source.zip. All five original offline source transcriptions are unchanged. Factory records use existing reserved IDs, immutable flash storage, shared native selection, controller validation, read-only catalog and copy-to-user workflow. Existing Adaptive record and revision unchanged. Four new records use revision 1; no changes to the user journal, partition table, external community screening or machine safety limits.

| Factory record | Source changes for this native variant | Original global weight suggestion (not armed) |
|---|---|---|
| IUIUIU Classic NS | Remove 4 g preinfusion exit; retain original 20 s, pressure above 4 bar, or 60 mL estimated pumped water exits | 36 g |
| Londinium 8mLs | Reduce first flow target from 9 to 8 mL/s; retain original pressure restriction and existing exits | 40 g |
| Adaptive (native) | Existing fixed native pressure/flow sequence; not Gen3 adaptive-learning equivalence | 33 g |
| Filter 2.1 NS | Remove 45 g phase-2 exit and shorten original 90 s hold to 60 s within provisional source-review envelope | 36 g |
| Blooming esp. NS | Remove 5 g bloom exit; retain original 30 s or pressure below 0.6 bar exits | 36 g |

NS means no scale. These are explicit adapted variants, not verified originals; removal of an OR weight condition can delay transition relative to a measured-weight original. No gram-to-volume substitution. All global weight suggestions remain in source references only; physical switch stop remains default, time or estimated-volume stop requires explicit arming. No new automatically armed stop. Profile Studio lists each adaptation beside its read-only record. The panel labels are compact to fit the existing alias field. Source SHA-256 values in FactoryProfiles.h identify the retained transcriptions, not verified upstream HTTP bytes. Original download provenance, extraction equivalence and physical qualification remain open.

Implementation decisions: choose existing non-weight exits instead of inventing substitutes, reduce Londinium flow instead of raising a limit, cap Filter hold at 60 seconds instead of introducing a new longer screening policy. User delegated efficient completion of factory variants; these specific adaptations were chosen for this source revision and require review before use. Factory program validation and selection are unchanged. No new test, compile, or paid build performed. Existing operational startup remains incomplete, physical output installation remains disabled, actual Nextion HMI/TFT remains unbuilt. Do not use as connected-machine firmware.

Next: finish operational startup, touchscreen Wi-Fi/online profiles, shared operational settings and persistence, pump delivery calibration, actual Nextion HMI, then compile and qualify with the existing 71 mandatory release stages.
