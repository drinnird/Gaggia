#pragma once
#include <cstdint>
struct HostGpioDeclarations{volatile uint32_t out,out_w1tc,out_w1ts;};extern HostGpioDeclarations GPIO;
