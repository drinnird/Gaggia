// Default: compile-only API probe. Separate opt-in peripheral acquisition target.
// Never deploy this probe on the espresso machine.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_timer.h>
#include <esp_task_wdt.h>
#include <driver/gpio.h>
#include <esp32-hal-timer.h>
#include <type_traits>
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
#include "../../psm/PsmCore.h"
#include "../../control/ControlPrimitives.h"
#include "../../control/ServicePrimitives.h"
#include "../../control/NextionIntake.h"
#include <driver/timer.h>
#include <esp_intr_alloc.h>
static_assert(sizeof(float)==4, "Expected float32");
static_assert(std::numeric_limits<float>::is_iec559, "Expected IEEE 754 floats");
// Type-check legacy IDF timer callback signature without allocating a timer.
static_assert(std::is_same<decltype(&timer_isr_callback_add), esp_err_t(*)(timer_group_t,timer_idx_t,timer_isr_t,void*,int)>::value, "Review IDF timer API");

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Expected original ESP32, not S2/S3/C3
#endif
#if defined(CONFIG_FREERTOS_UNICORE) && CONFIG_FREERTOS_UNICORE
#error Expected dual-core FreeRTOS
#endif
static_assert(ESP_ARDUINO_VERSION == ESP_ARDUINO_VERSION_VAL(2,0,17), "Review changes before upgrading Arduino core");
static_assert(ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(4,4,7), "Review changes before upgrading IDF");
static_assert(std::is_same<decltype(&timerBegin), hw_timer_t*(*)(uint8_t,uint16_t,bool)>::value, "Arduino 2.x timer API required");
static_assert(std::is_same<decltype(&timerAlarmWrite), void(*)(hw_timer_t*,uint64_t,bool)>::value, "Unexpected timer alarm API");
static_assert(std::is_same<decltype(&timerAttachInterrupt), void(*)(hw_timer_t*,void(*)(void),bool)>::value, "Unexpected timer interrupt API");
static_assert(std::is_same<decltype(esp_timer_get_time()), int64_t>::value, "Unexpected monotonic clock API");
static_assert(std::is_same<decltype(esp_task_wdt_init(5,true)), esp_err_t>::value, "Unexpected watchdog API");
using namespace gaggia::rev_b;
static_assert(GPIO_IS_VALID_OUTPUT_GPIO(PIN_PUMP) && GPIO_IS_VALID_OUTPUT_GPIO(PIN_HEATER) && GPIO_IS_VALID_OUTPUT_GPIO(PIN_VALVE), "Actuator GPIO must support output");
static_assert(GPIO_IS_VALID_GPIO(PIN_ZERO_CROSS) && !GPIO_IS_VALID_OUTPUT_GPIO(PIN_ZERO_CROSS), "Expected input-only zero-cross GPIO");
static_assert(!GPIO_IS_VALID_OUTPUT_GPIO(PIN_SCALE_DATA1) && !GPIO_IS_VALID_OUTPUT_GPIO(PIN_SCALE_DATA2), "Expected input-only scale data GPIOs");
static_assert(GPIO_IS_VALID_OUTPUT_GPIO(PIN_SCALE_CLK), "Scale clock requires output");
static_assert(!HARDWARE_SCALES_DEFAULT_ENABLED, "Scales must start disabled");
// Normal SDK probe is inert and not an upload target. The explicitly named
// peripheral-commissioning environment can exercise actual low-voltage inputs
// on an isolated fixture. Neither environment can authorize actuators.
#if defined(GAGGIA_PERIPHERAL_COMMISSIONING) && GAGGIA_PERIPHERAL_COMMISSIONING == 1
extern "C" bool gaggia_peripheral_startup_compile_check();
namespace gaggia::target {void pollPeripheralCommissioning();}
void setup() { (void)gaggia_peripheral_startup_compile_check(); }
void loop() { gaggia::target::pollPeripheralCommissioning(); vTaskDelay(1); }
#elif defined(GAGGIA_LOCAL_COMMISSIONED_RUNTIME) && GAGGIA_LOCAL_COMMISSIONED_RUNTIME == 1
#include "local_commissioning.h"
// Concrete local boot adapter uses reviewed configuration and existing
// output pads. No mandatory key/counter or added GPIO.
void setup(){
    Serial.begin(115200);
    using namespace gaggia::target;
    static LocalCommissioning local{};BootStoragePermit permit{};DeliveryPreview preview{};
    unsigned result=unsigned(OperationalBootResult::Denied);
    if(gaggia_read_local_commissioning(permit,local))result=gaggia_local_commissioned_boot(permit,local,preview);
    // No keys, credentials, reference data or false qualification assertions.
    Serial.printf("{\"local_boot_result\":%u,\"delivery_fit_status\":%u}\n",result,unsigned(preview.status));
    if(preview.status==DeliveryStatus::AcceptedPreview){
        Serial.printf("{\"delivery_candidate\":%.9g,\"baseline_holdout_rmse_ml\":%.9g,\"candidate_holdout_rmse_ml\":%.9g}\n",preview.candidate,preview.legacyHoldoutRmse,preview.candidateHoldoutRmse);
    }
}
void loop(){vTaskDelay(pdMS_TO_TICKS(1000));}
#else
void setup() {}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
#endif
