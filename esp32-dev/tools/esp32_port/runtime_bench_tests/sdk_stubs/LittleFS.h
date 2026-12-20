#pragma once
// Declaration-only host syntax audit for target_profiles.cpp. No VFS emulation.
struct LittleFSStub {bool begin(bool);};extern LittleFSStub LittleFS;
