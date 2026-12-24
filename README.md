# Gaggia ESP32 v1.1 — lean development source

ESP32 port of [Gaggiuino](https://github.com/Zer0-bit/gaggiuino), retaining the original CC BY-NC 4.0 license and attribution. Target: Gaggia Classic Pro, PCBv3a, Rev-B ESP32 WROOM 4 MiB, 110 V / 60 Hz, ADS1015, 0–12 bar 0.5–4.5 V pressure transducer, ULKA E5, Nextion NX3224F028_011. No physical scale or flowmeter.

**Development candidate, not a hardware-qualified release.** No firmware image is included. Factory startup supports nominal calibration without measured records, but the physical controller still requires genuine reviewed machine settings; missing review produces interface-only firmware. See [current status](V1.1-DEVELOPMENT-STATUS.md) and [build instructions](INSTALL.md).

## Source map

- `esp32-dev/tools/esp32_port/sdk_probe/`: real ESP32 entry point, PlatformIO target `esp32-wroom-local-commissioned`, partition layout, board integration and runtime adapters.
- `esp32-dev/tools/esp32_port/target/`: controller, settings, persistence, profiles, calibration and native service logic.
- `esp32-dev/tools/esp32_port/control/` and `psm/`: control primitives and pump modulation.
- `esp32-dev/tools/esp32_port/web/`: native dashboard, generated asset tooling and browser tests.
- `nextion/native/`: native display contract, source generation and independent TFT validation; [display build](NEXTION-CI-README.md).
- `esp32-dev/hardware/`: board definitions; both adapter maps remain for regression coverage.
- `esp32-dev/tools/esp32_port/host/`, `runtime_bench*`, `isolated_web/`, `passive_bench/`, `diagnostics/`, `run_wp*.py`: host and SDK diagnostic suites, never the normal firmware target.
- `src/`, `lib/`, `test/`, `test-lib/`, `esp32-dev/review-patches/`: original Blackpill regression reference; not a buildable STM32 distribution and not compiled into the ESP32 application.
- `.github/workflows/`: operational build, manual verification, and native Nextion build. Historical distribution workflows removed.

The previous complete factory-integration source ZIP is the archive of removed milestone notes, logs and original legacy distributions. Do not mix deleted files back into this tree when updating the branch. The lean baseline is retained; this revision updates factory startup and optional pressure tare without changing PSM or Nextion source.
