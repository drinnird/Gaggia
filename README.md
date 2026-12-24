# Gaggia ESP32 v1.1 — lean development source

ESP32 port of [Gaggiuino](https://github.com/Zer0-bit/gaggiuino), retaining the original CC BY-NC 4.0 license and attribution. Target: Gaggia Classic Pro, PCBv3a, Rev-B ESP32 WROOM 4 MiB, 110 V / 60 Hz, ADS1015, 0–12 bar 0.5–4.5 V pressure transducer, ULKA E5, Nextion NX3224F028_011. No physical scale or flowmeter.

**Development candidate, not a hardware-qualified release.** No firmware image is included. Factory startup supports nominal calibration without measured records, but the physical controller still requires genuine reviewed machine settings; missing actual configuration now stops the normal CI build; explicit diagnostic builds remain interface-only. See [current status](V1.1-DEVELOPMENT-STATUS.md) and [build instructions](INSTALL.md).

## Source map

- `esp32-dev/tools/esp32_port/sdk_probe/`: real ESP32 entry point, PlatformIO target `esp32-wroom-local-commissioned`, partition layout, board integration and runtime adapters.
- `esp32-dev/tools/esp32_port/target/`: controller, settings, persistence, profiles, calibration and native service logic.
- `esp32-dev/tools/esp32_port/control/` and `psm/`: control primitives and pump modulation.
- `esp32-dev/tools/esp32_port/web/`: native dashboard, generated asset tooling and browser tests.
- `nextion/native/`: native display contract, source generation and independent TFT validation; [display build](NEXTION-CI-README.md).
- `esp32-dev/hardware/`: board definitions; both adapter maps remain for regression coverage.
- `esp32-dev/tools/esp32_port/host/`, `runtime_bench_tests/`, `isolated_web/`, `diagnostics/`, `run_wp*.py`: host and SDK diagnostic suites, never the normal firmware target.
- `src/`, `lib/`, `test/`, `esp32-dev/review-patches/`: original Blackpill regression reference; not a buildable STM32 distribution and not compiled into the ESP32 application.
- `.github/workflows/`: operational build, optional fast verification, and native Nextion build. Historical distribution workflows removed.

The earlier archives preserve removed legacy distributions, frozen synthetic-controller projects, historical packaging scripts and milestone notes. Do not mix deleted files back into this tree. The active PSM library and native panel assets are unchanged.

Native HTTP now supports certificate-free first-installation Wi-Fi selection on the qualified local controller. At the machine LAN address, the WebUI opens directly to the extraction graph and connects automatically without a password. On a connection failure, the graph remains visible and the reconnect button replaces any sign-in prompt. The settings gear appears when connected; Profiles > Edit or Customize copy opens the interactive extraction plan first. Legacy TLS enrollment records remain readable; existing HTTP session checks and atomic storage are retained. The regular build snapshots current source and records hashes automatically; there is no historical source-lock manifest to regenerate after edits. See [INSTALL.md](INSTALL.md) for remaining actual platform configuration.

The root factory template documents the numerical platform policy. This source package also contains the operator-attested FACTORY-PLATFORM.json used for the reviewed development build. A successful reviewed build publishes the exact inner firmware ZIP as a GitHub prerelease; diagnostic builds never publish. See INSTALL.md and AUDIT.md.
