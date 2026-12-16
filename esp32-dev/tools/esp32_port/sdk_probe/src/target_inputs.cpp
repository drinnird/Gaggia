// Compile/link-only static mailbox and local switch adapters. No outputs.
#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <freertos/queue.h>
#include <type_traits>
#include "../../target/LocalInputs.h"
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
namespace gaggia::target {
namespace {
// Only latest sensor publications, NOT command/stop messages. A lost invalid
// sample must not be masked by reusing a different mailbox or timestamp.
// Create once before starting either task; one writer per sensor, one reader.
template<class T> class StaticLatest {
    static_assert(std::is_trivially_copyable<T>::value,"Queue requires a value type");
public:
    StaticLatest()=default;
    StaticLatest(const StaticLatest&)=delete;
    StaticLatest& operator=(const StaticLatest&)=delete;
    bool begin(){if(handle_)return false;handle_=xQueueCreateStatic(1,sizeof(T),bytes_,&queue_);return handle_!=nullptr;}
    bool publish(const T& t){return handle_&&xQueueOverwrite(handle_,&t)==pdPASS;}
    bool peek(T& t){return handle_&&xQueuePeek(handle_,&t,0)==pdPASS;}
private:
    StaticQueue_t queue_{};
    alignas(T) uint8_t bytes_[sizeof(T)]{};
    QueueHandle_t handle_=nullptr;
};
static StaticLatest<SamplePublication> pressure;
static StaticLatest<SamplePublication> temperature;
class EspSwitches {
public:
    bool begin(){
        gpio_config_t c{};
        c.pin_bit_mask=(1ULL<<rev_b::PIN_BREW)|(1ULL<<rev_b::PIN_STEAM)|(1ULL<<rev_b::PIN_HOT_WATER);
        c.mode=GPIO_MODE_INPUT;c.pull_up_en=GPIO_PULLUP_ENABLE;c.pull_down_en=GPIO_PULLDOWN_DISABLE;c.intr_type=GPIO_INTR_DISABLE;
        return gpio_config(&c)==ESP_OK;
    }
    Selection sample(uint64_t now){
        return decoder_.sample(now,!gpio_get_level(static_cast<gpio_num_t>(rev_b::PIN_BREW)),
            !gpio_get_level(static_cast<gpio_num_t>(rev_b::PIN_STEAM)),!gpio_get_level(static_cast<gpio_num_t>(rev_b::PIN_HOT_WATER)));
    }
private:
    LocalInputs decoder_{20000}; // provisional debounce; not production qualified
};
 }
// Mailbox API for future acquisition tasks; exactly one producer per sensor.
bool initSensorMailboxes(){return pressure.begin()&&temperature.begin();}
bool publishPressure(const SamplePublication& p){return pressure.publish(p);}
bool publishTemperature(const SamplePublication& p){return temperature.publish(p);}
bool peekPressure(SamplePublication& p){return pressure.peek(p);}
bool peekTemperature(SamplePublication& p){return temperature.peek(p);}
}
extern "C" __attribute__((noinline)) unsigned gaggia_inputs_link_check(){
    using namespace gaggia::target;
    // This anchor is never called. No switch can authorize an output.
    if(!initSensorMailboxes())return 0;
    SamplePublication msg{1,{0,0,false}}, received;
    if(!pressure.publish(msg)||!temperature.publish(msg)||!pressure.peek(received)||!temperature.peek(msg))return 0;
    SampleReceiver rx;const auto now=static_cast<uint64_t>(esp_timer_get_time());
    auto sample=rx.consume(now,received);
    EspSwitches switches;
    return static_cast<unsigned>(sample.valid)+(switches.begin()?static_cast<unsigned>(switches.sample(now)):0u);
}
