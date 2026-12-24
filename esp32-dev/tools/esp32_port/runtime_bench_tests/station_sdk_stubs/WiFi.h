#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include "esp_wifi.h"
#include <cstdint>
#include <string>
class String {std::string v;public: const char* c_str()const{return v.c_str();}size_t length()const{return v.size();}};
enum wifi_mode_t {WIFI_OFF,WIFI_STA};constexpr int WIFI_SCAN_RUNNING=-1,WIFI_SCAN_FAILED=-2;
struct WifiStub {wifi_mode_t getMode();void persistent(bool);void setAutoReconnect(bool);bool mode(wifi_mode_t);int16_t scanComplete();int16_t scanNetworks(bool,bool);void scanDelete();int32_t channel(int);String SSID(int);wifi_auth_mode_t encryptionType(int);int32_t RSSI(int);};extern WifiStub WiFi;
