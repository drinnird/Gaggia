#pragma once
// Keep the portable timing helpers in the caller's section on the ESP32.
// This is a placement aid, not a cache-off safety assertion. All target TUs
// use the same definition; host tests exercise the identical algorithms.
#if defined(ARDUINO_ARCH_ESP32) || defined(GAGGIA_TEST_TIMING_INLINE)
#define GAGGIA_TIMING_INLINE inline __attribute__((always_inline))
#else
#define GAGGIA_TIMING_INLINE inline
#endif
