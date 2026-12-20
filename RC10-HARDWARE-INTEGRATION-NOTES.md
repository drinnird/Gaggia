# RC10 hardware-facing integration: incomplete source, not a firmware release

Base: Gaggia-RC10-Integrated-Source.zip. This revision advances the existing hardware-facing SDK project, not a new simulator. It is not a flashable build. Do not deploy the compile-only SDK probe or the disconnected USB candidate on the connected espresso machine.

## Original Black Pill reference

Reviewed original source, retained unchanged: src/gaggiuino.ino, src/pindef.h, src/peripherals/peripherals.h, pressure_sensor.cpp, thermocouple.h, pump.cpp, pump.h, src/lcd/nextion.cpp, src/eeprom_data/eeprom_data.cpp. The single-board variant uses ADS1015 pressure acquisition, MAX31855 temperature acquisition, active-low switches, falling-edge zero-cross detection, and 115200-baud Nextion communication. The pump timing model accounts for 50/60 Hz mains and 100/120 Hz zero-cross event rates. The LEGO valve variant differs in polarity. These observations are reference behavior, not proof of actual ESP32 board wiring, transducer calibration or actuator safety. Existing Rev-B pin definitions and acquisition/task drivers were retained. Legacy HMI/TFT assets are not the approved new layout.

## Implemented in this revision

- Authenticated manual pressure/flow selection and stop-arm routes in the shared profile API; bounded single-owner mailbox, expiry, physical-switch release admission, no remote start. Timed and estimated-volume stop selection enters the existing hardware-facing logical controller. The isolated service also uses monotonic request timestamps.
- Temporary RAM draft selection uses the existing target profile API, subject to the same selection checks.
- Hardware-facing authenticated preference GET routes and journal boot recovery for stop targets and six display preferences. Persistent PUT routes intentionally fail closed until a real independently inhibited maintenance storage window exists; no persistent automatic-stop arming. Target bounds in the adapter are provisional, not qualified operating limits.
- Host tests exercise the actual shared API/controller and filesystem-backed preferences, including denied unsafe writes. Nine source files changed, plus refreshed hashes for reviewed files. Original STM source and mandatory stage manifest unchanged.

## Unresolved implementation and qualification

The actual SDK entry point still has empty setup and is compile-only. Its timer backend tracks logical pump pulses and the grants do not drive physical heater/valve outputs. The independent expiry and electrical reset behavior, sensor calibration, and storage-inhibit authority require verified implementation. Actual HMI project, fonts, UART/touch bindings, touchscreen Wi-Fi enrollment, executable five factory profiles, online conversion, persistent stage metadata, operational rinse, and remaining machine settings are not fully integrated. The exact Nextion model and physical board configuration/calibration are not established here. No actuator sink added. No safety gates waived.

No ESP32 SDK, Nextion Editor, or authorized GitHub build access available in this environment. No new ESP32 firmware binary and no physical testing. All 71 mandatory stages retained, not executed as a release run. Host tests and synthetic release-gate fixtures are not substitutes for actual ESP32 compilation or machine qualification. This archive preserves the actual partial implementation; it does not satisfy the requested feature-complete operational firmware.
