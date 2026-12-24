#pragma once
#include <cstdint>
using esp_err_t=int;
constexpr int ESP_OK=0;
constexpr int GPIO_MODE_OUTPUT=1,GPIO_PULLUP_DISABLE=0,GPIO_PULLDOWN_DISABLE=0,GPIO_INTR_DISABLE=0;
struct gpio_config_t{uint64_t pin_bit_mask;int mode,pull_up_en,pull_down_en,intr_type;};
esp_err_t gpio_config(const gpio_config_t*);
#define GPIO_IS_VALID_OUTPUT_GPIO(n) ((n)>=0&&(n)<34)
#define GPIO_IS_VALID_GPIO(n) ((n)>=0&&(n)<40)
