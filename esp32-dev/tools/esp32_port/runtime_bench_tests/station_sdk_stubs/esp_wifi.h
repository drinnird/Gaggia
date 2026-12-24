#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include <cstdint>
using esp_err_t=int;
constexpr esp_err_t ESP_OK=0;
enum wifi_auth_mode_t {WIFI_AUTH_WPA2_PSK,WIFI_AUTH_WPA_WPA2_PSK};
constexpr int WIFI_STORAGE_RAM=0,WIFI_IF_STA=0;
struct wifi_config_t {struct {uint8_t ssid[32],password[64];struct{wifi_auth_mode_t authmode;}threshold;struct{bool capable;}pmf_cfg;}sta;};
struct wifi_ap_record_t {uint8_t ssid[33],primary;wifi_auth_mode_t authmode;int8_t rssi;};
esp_err_t esp_wifi_set_storage(int);esp_err_t esp_wifi_set_config(int,wifi_config_t*);esp_err_t esp_wifi_get_config(int,wifi_config_t*);esp_err_t esp_wifi_connect();esp_err_t esp_wifi_disconnect();esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t*);esp_err_t esp_wifi_scan_stop();
