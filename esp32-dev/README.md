# Gaggia ESP32 - WP09 cumulative development overlay

**Not deployable machine firmware.** Supersedes WP08 and retains all earlier development tests, source candidates, security reference and Rev A/B specifications. No changes to legacy source or the STM32 release workflow. The ESP32 probe remains inert; concrete timer/GPIO shadow, sensor, mailbox, session and acquisition step functions are linked but never called. No actuator GPIO access in the new modules.

See `../ESP32-CI-SETUP.md` for the automated workflow. Extract into the existing `esp32-development` branch, commit/push, then upload the one diagnostic ZIP. No manual test or physical flash required.

Local host-only alternative: `python3 tools/esp32_port/run_wp09.py --source /path/to/Gaggia-build-5-1` (Linux, Python, g++ and sanitizers). See `docs/esp32/WP09_STATUS.md` and actual run logs for results, provisional assumptions and qualification blockers. The target SDK is tested by CI; this local run did not build the target. The two hardware revisions retain their original mappings and physical scales remain disabled. No imported profiles can operate the machine.

WP08 defaults to brew/steam only, and adds a provisional shadow zero-cross phase predictor. No LCD popup transport or physical actuator output has been implemented.

WP09 adds validated pump-demand math and time/count snapshots with frequency consistency checks. The code remains shadow-only.
