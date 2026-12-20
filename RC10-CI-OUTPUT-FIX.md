# RC10 CI output retention correction

GitHub run 50680065387 attempt 1: 64 PASS, 1 FAIL (sdk_outputs), 6 SKIPPED. All three SDK targets compiled and linked successfully, including the always-denied commissioned fixture. The primary output hash list was empty after additional environments compiled. The exact reason for the missing files is not established by the logs; output cleanup across environments is a plausible cause.

The compile orchestrator now validates and copies the primary ELF, firmware binary and partition table immediately after primary compilation into an exclusive directory in the disposable project outside .pio. Copies are checked against original SHA-256 values. Both full and fast diagnostics inspect the copies; no binaries are uploaded from this directory. Missing or empty artifacts reject the compile gate. No firmware C++ code, partition layout, hardware approval, or mandatory release stages changed.

Host tests: 9 compile orchestration tests including environment cleanup and missing-output rejection; 4 fast workflow tests; 5 cost-guard failure cases; 6 partition budget tests; isolated web checks and 562 source hashes passed. No new actual target compilation performed locally.

For a fast development build use workflow gaggia-passive-bench-firmware.yml on esp32-firmware with build_mode=fast. The supplied diagnostic was from the full path, not fast mode. For release assets select release; only isolated qualified-for-USB-test packages publish. Actual machine firmware remains unqualified, with the CI commissioned fixture always denying operational startup.
