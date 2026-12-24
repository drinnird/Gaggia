#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#define CONFIG_IDF_TARGET_ESP32 1
#define ARDUINO_ARCH_ESP32 1
#define bit(b) (1UL << (b))
struct SerialStub {void begin(unsigned){} int available(); int read(); void println(const char*){} void flush(){} int printf(const char*,...) __attribute__((format(printf,2,3)));}; extern SerialStub Serial;
struct EspStub {unsigned long getFlashChipSize();void restart(){} }; extern EspStub ESP;
