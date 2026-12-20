#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include "esp_wifi.h"
#include <cstddef>
esp_err_t mdns_init();void mdns_free();esp_err_t mdns_hostname_set(const char*);esp_err_t mdns_service_add(const char*,const char*,const char*,uint16_t,void*,size_t);

esp_err_t mdns_service_instance_name_set(const char*,const char*,const char*);
