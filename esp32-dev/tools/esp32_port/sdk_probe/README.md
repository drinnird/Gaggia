# ESP32 SDK compile-only compatibility probe

Do not upload the generated binary. This is **not** D1 diagnostic firmware or a machine controller. The code checks SDK API declarations and compiles/links candidate peripheral implementations. The probe setup and loop do not call actuator or peripheral initialization APIs. The candidate link entry point is retained but never invoked. It does not prove timer interrupt safety, physical pin states, linker IRAM closure, or electrical compatibility.

The separate PlatformIO project avoids changing the repository's root configuration and existing five STM32 build targets. The candidate uses the same PlatformIO platform revision as the uploaded GaggiMate snapshot: espressif32 6.12.0, Arduino-ESP32 2.0.17, IDF 4.4.7. The official platform manifest declares framework `~3.20017.0` and Xtensa toolchain `8.4.0+2021r2-patch5`; the probe requests these exact package versions. The core-version check prevents accidental substitution of 3.x. Board `esp32dev` is a provisional generic WROOM configuration, not a confirmation of the owner's flash size or chip revision.

From the package root on a development computer with PlatformIO 6 installed:

```sh
pio run -d tools/esp32_port/sdk_probe -e esp32-wroom-sdk-probe
pio pkg list -d tools/esp32_port/sdk_probe -e esp32-wroom-sdk-probe
```

The first acquisition may require internet. Record PlatformIO version, resolved package versions, build log and SDK package hashes; freeze exact assets for subsequent independent/offline builds. Do not add this project to the current STM32 release workflow. No `upload` target is requested. The older framework is a compatibility candidate only; reassess security/support and consider a separately pinned supported SDK before network exposure.

Official references (checked 2026-12-16):
- https://github.com/platformio/platform-espressif32/releases/tag/v6.12.0
- https://raw.githubusercontent.com/platformio/platform-espressif32/v6.12.0/platform.json
- https://raw.githubusercontent.com/espressif/arduino-esp32/2.0.17/cores/esp32/esp32-hal-timer.h
- https://raw.githubusercontent.com/espressif/arduino-esp32/2.0.17/cores/esp32/esp_arduino_version.h

The 2.x timer signatures are not the 3.x GPTimer-based Arduino interface. Even if the probe compiles, choose the actual backend only after examining cache/ISR safety, resource conflicts and interrupt allocation for the exact SDK. A compile-time signature check is not evidence that any function is safe in an ISR.
