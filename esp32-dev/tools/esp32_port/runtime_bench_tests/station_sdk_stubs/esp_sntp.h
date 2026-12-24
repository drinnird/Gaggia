#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include <cstdint>
enum sntp_sync_status_t {SNTP_SYNC_STATUS_RESET,SNTP_SYNC_STATUS_COMPLETED};enum esp_sntp_operatingmode_t {ESP_SNTP_OPMODE_POLL};
void esp_sntp_stop();void esp_sntp_init();void esp_sntp_set_sync_status(sntp_sync_status_t);sntp_sync_status_t esp_sntp_get_sync_status();void esp_sntp_setoperatingmode(esp_sntp_operatingmode_t);void esp_sntp_setservername(uint8_t,const char*);void esp_sntp_set_sync_interval(uint32_t);
