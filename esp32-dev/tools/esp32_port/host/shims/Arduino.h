#pragma once
// Host-only compatibility declarations; never part of embedded include paths.
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <array>
using std::size_t;
using std::abs;
using byte = uint8_t;
inline unsigned long millis() { return 0; }
constexpr int PA0=0, PA1=1, FALLING=2, TIM9=9;
