# Native Nextion build

The v1.1 ESP32 runtime and `nextion/native` display source are a matched pair targeting NX3224F028 Discovery (landscape 320x240, UART 115200, boot page 20). No compiled TFT is supplied by this source revision.

Use the **Gaggia RC10 Nextion R3 (experimental)** workflow on `esp32-firmware`. Select `generate-compile` for generation plus actual Editor compilation, `generate` for source only, `validate` for static checks, or `compile` for an already Editor-reviewed HMI with its device-review JSON. The independent display workflow verifies its own package and UART fixtures, not the ESP32 historical development lockfile. If manual dispatch is unavailable, the workflow must be present on the default branch.

The compiler uses the existing Docker/Wine Nextion Editor wrapper (optionally set the reviewed `NEXTION_COMPILER_IMAGE` digest). The generator uses a runner-installed font. Inspect the third-party image and terms. Download the compiled display artifact on success or `nextion-diagnostics-*` on failure. Generated HMI source alone is not a compiled TFT.

Before integrating the display, verify the model, page transitions, paired touch controls, profile and manual settings, Wi-Fi keyboard, live telemetry and adaptive relief countdown against the matching runtime. The source package contract and synthetic UART fixtures passed locally; actual Editor compilation and panel operation have not been tested here.
