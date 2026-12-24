#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include "esp_wifi.h"
using esp_event_handler_instance_t=void*;using esp_event_base_t=const char*;
extern esp_event_base_t WIFI_EVENT,IP_EVENT;constexpr int ESP_EVENT_ANY_ID=-1,WIFI_EVENT_STA_DISCONNECTED=1,WIFI_EVENT_STA_STOP=2,IP_EVENT_STA_LOST_IP=3,IP_EVENT_STA_GOT_IP=4;
using EventHandler=void(*)(void*,esp_event_base_t,int32_t,void*);
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int32_t,EventHandler,void*,esp_event_handler_instance_t*);esp_err_t esp_event_handler_instance_unregister(esp_event_base_t,int32_t,esp_event_handler_instance_t);
