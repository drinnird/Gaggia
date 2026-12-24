#pragma once
// Host-only declarations for source syntax checks. Not SDK definitions or target verification.
#include "esp_wifi.h"
struct esp_netif_t;struct esp_netif_ip_info_t {struct{uint32_t addr;}ip;};struct ip_event_got_ip_t {bool ip_changed;};
esp_netif_t* esp_netif_get_handle_from_ifkey(const char*);esp_err_t esp_netif_get_ip_info(esp_netif_t*,esp_netif_ip_info_t*);
