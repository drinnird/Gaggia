# RC10-pre4: isolated station connection integration

Source-only development checkpoint from RC10-pre3. The previous approved 320x240 Nextion Wi-Fi preview remains unchanged. The actual isolated ESP32 web test composition now uses a polled station association/address decision instead of the previous blocking 20-second wait loop. This is not the operational machine composition or a compiled firmware build.

## Changes

- Single existing web-worker owner starts a station attempt, returns to its normal loop, and polls a bounded monotonic 20-second deadline. Mode switches, certificate generation and storage calls are still synchronous; this is not a measured nonblocking guarantee for the full service.
- Fresh associated AP information via ESP-IDF 4.4.7 `esp_wifi_sta_get_ap_info` checks exact SSID, WPA2-PSK/mixed WPA/WPA2-PSK advertisement and original ESP32 channels 1–14. The stack remains responsible for regional legality. A nonzero station address is required; no claim is made of independent DHCP packet verification or negotiated cipher attestation.
- Scan results screen out channels outside the original ESP32 2.4 GHz range. Connection is rechecked after listener setup, then the test credential record is saved only for an explicitly requested remembered connection. Failed association does not overwrite stored credentials. A flash commit/readback error is reported as a save failure; atomic rollback on storage faults is not newly established.
- The pending accepted HTTP action takes priority over a competing USB command; busy attempts are rejected. Failed association or station listener initialization returns to the retained AP/captive portal path. Existing test-only NVS format and RAM Wi-Fi SDK configuration remain.
- Added `StationJoin.h` and its host test to the existing display test stage, plus explicit isolated-project allowlist entry. No mandatory stages removed or added. Original STM32 and operational control code unchanged.

## Evidence and limits

See companion verification results. Host policy and source/package fixture tests passed. No SDK compilation, radio execution, physical Nextion, full preflight or GitHub CI run. The existing isolated firmware identity and flasher compatibility have not been revised; this ZIP is not flashable. Only use future isolated test firmware on a USB-powered ESP32 disconnected from all machine wiring and mains. Existing test NVS is unencrypted: use disposable test credentials only. Actual Nextion UART request/result bindings, scan catalog integration with this service, cancellation/drain confirmation, secure production credential storage, retry/recovery and fault-injection qualification remain outstanding.

Next: bind the reviewed local touchscreen request/result protocol to the single-owner radio service, then actual display pages/fonts/touch events, before any removal of captive portal/AP recovery. Continue all existing release and physical safety gates.

Reference: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/network/esp_wifi.html
