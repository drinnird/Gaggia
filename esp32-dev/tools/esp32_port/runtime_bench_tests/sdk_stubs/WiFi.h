#pragma once
#include "Arduino.h"
enum wifi_mode_t {WIFI_OFF,WIFI_AP};
struct IPAddress {IPAddress(int,int,int,int){}};
struct FakeWiFi {void persistent(bool);bool mode(wifi_mode_t);bool softAPConfig(IPAddress,IPAddress,IPAddress);bool softAP(const char*,const char*,int,bool,int);unsigned softAPgetStationNum();};extern FakeWiFi WiFi;
