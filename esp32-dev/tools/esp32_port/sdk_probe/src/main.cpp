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
#include "local_usb_import.h"
#include <esp_partition.h>
namespace gaggia::target {
unsigned startFactoryInterface(const BootStoragePermit&);
bool setupIdentityReady(const BootStoragePermit&);
void pollPeripheralCommissioning();
bool factoryCommissioningCaptureActive();
}
namespace {
using namespace gaggia::target;
static bool waitingForIdentity=false,setupExistingIdentity=false,setupWifiFinished=false;
static int64_t setupWifiRequestedAt=0;
static LocalUsbImport setupImport;
static char setupLine[224]{};static size_t setupUsed=0;static bool setupDiscard=false;
// Only erased filesystem regions are auto-initialized. A corrupt/unknown
// existing filesystem is never formatted without explicit owner consent.
static bool blankFilesystem(){
    const auto* part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
    if(!part||part->address!=0x390000||part->size!=0x60000)return false;
    uint8_t b[256];for(size_t at=0;at<part->size;at+=sizeof b){
        if(esp_partition_read(part,at,b,sizeof b)!=ESP_OK)return false;
        for(auto v:b)if(v!=0xff)return false;
    }return true;
}
static bool prepareFilesystem(){return LittleFS.begin(false)||(blankFilesystem()&&LittleFS.begin(true));}
static void pollFirstSetup(){
    // No service/controller/acquisition task has been launched in this state.
    for(unsigned i=0;i<128&&Serial.available()>0;++i){const int ch=Serial.read();
        if(ch=='\r')continue;
        if(ch=='\n'){
            const std::string_view line(setupLine,setupUsed);
            if(setupDiscard){setupImport.cancel();Serial.println("{\"local_import\":\"invalid_command\"}");}
            else if(setupExistingIdentity){
                // Before task launch, with the same output-off state as first boot.
                // Update only network credentials; do not replace machine records.
                if(line=="LOCAL WIFI STATUS"){setupWifiRequestedAt=esp_timer_get_time();Serial.println("{\"local_import\":\"wifi_ready\"}");}
                else if(line.substr(0,11)=="LOCAL WIFI "&&setupWifiRequestedAt){
                    const bool ok=setupImport.updateWifi(line.substr(11));setupWifiFinished=true;
                    Serial.println(ok?"{\"local_import\":\"wifi_saved\"}":"{\"local_import\":\"wifi_failed\"}");
                    if(ok){Serial.flush();ESP.restart();}
                }else if(line=="LOCAL CANCEL"){setupWifiFinished=true;Serial.println("{\"local_import\":\"cancelled\"}");}
                else Serial.println("{\"local_import\":\"denied\"}");
            }
            else if(line=="LOCAL REBOOT"&&!setupImport.active()){
                Serial.println("{\"local_import\":\"rebooting\"}");Serial.flush();ESP.restart();
            }else if(line=="LOCAL SETUP STATUS"||line=="LOCAL WIFI STATUS"){setupWifiRequestedAt=esp_timer_get_time();Serial.println("{\"local_import\":\"setup_waiting\"}");}
            // First-boot transport is intentionally identity-only; no delivery
            // import, calibration approval, or actuator commands here.
            else if(line=="LOCAL FS STATUS"||line=="LOCAL IDENTITY"||line=="LOCAL COMMIT"||line=="LOCAL CANCEL"||line.substr(0,11)=="LOCAL DATA "){
                if(line=="LOCAL IDENTITY")setupWifiRequestedAt=esp_timer_get_time();
                setupImport.handle(line,true,true);
                if(line=="LOCAL CANCEL")setupWifiFinished=true;
            }
            else Serial.println("{\"local_import\":\"denied\"}");
            volatile char* w=setupLine;for(size_t j=0;j<sizeof setupLine;++j)w[j]=0;setupUsed=0;setupDiscard=false;continue;
        }
        if(ch<32||ch>126||setupUsed==sizeof setupLine){setupDiscard=true;continue;}
        if(!setupDiscard)setupLine[setupUsed++]=char(ch);
    }
}
}
// Concrete local boot adapter uses reviewed configuration and existing
// output pads. No mandatory key/counter or added GPIO.
void setup(){
    if(!gaggia::target::Pcbv3aActuatorPort::forceSafePins())return;
    Serial.begin(115200);
    using namespace gaggia::target;
    static LocalCommissioning local{};BootStoragePermit permit{};DeliveryPreview preview{};
    if(ESP.getFlashChipSize()!=4194304UL)return;
    const BootStoragePermit setupPermit{true,true,true};
    if(!prepareFilesystem()){Serial.println("Setup blocked: filesystem unavailable; preserve existing data and inspect locally.");return;}
    const bool reviewed=gaggia_read_local_commissioning(permit,local);
    const bool haveIdentity=setupIdentityReady(setupPermit);
    // Network enrollment is not a prerequisite for a reviewed controller.
    // Unreviewed images retain the existing acquisition-only setup transport.
    if(!haveIdentity&&!reviewed){
        waitingForIdentity=true;Serial.println("GAGGIA_SETUP_WAITING: local USB identity for diagnostic WebUI; outputs locked.");return;
    }
    // Bounded output-off USB recovery window. A first identity import can
    // start here as well, without requiring a network or permanent setup mode.
    setupExistingIdentity=haveIdentity;const auto recoveryStart=esp_timer_get_time();
    if(!haveIdentity)Serial.println("No network identity: starting offline unless USB provisioning requested.");
    const int64_t initialWindow=haveIdentity?2000000:5000000;
    while(!setupWifiFinished&&esp_timer_get_time()-recoveryStart<60000000&&esp_timer_get_time()-(setupWifiRequestedAt?setupWifiRequestedAt:recoveryStart)<(setupWifiRequestedAt?25000000:initialWindow)){
        pollFirstSetup();vTaskDelay(1);
    }
    setupExistingIdentity=false;setupImport.cancel();setupUsed=0;setupDiscard=false;
    {volatile char* w=setupLine;for(size_t j=0;j<sizeof setupLine;++j)w[j]=0;}
    unsigned result=unsigned(OperationalBootResult::Denied);
    if(reviewed)result=gaggia_local_commissioned_boot(permit,local,preview);
    else result=startFactoryInterface(setupPermit);
    // No keys, credentials, reference data or false qualification assertions.
    Serial.printf("{\"local_boot_result\":%u,\"delivery_fit_status\":%u}\n",result,unsigned(preview.status));
    if(preview.status==DeliveryStatus::AcceptedPreview){
        Serial.printf("{\"delivery_candidate\":%.9g,\"baseline_holdout_rmse_ml\":%.9g,\"candidate_holdout_rmse_ml\":%.9g}\n",preview.candidate,preview.legacyHoldoutRmse,preview.candidateHoldoutRmse);
    }
}
void loop(){const bool capture=gaggia::target::factoryCommissioningCaptureActive();if(waitingForIdentity)pollFirstSetup();else if(capture)gaggia::target::pollPeripheralCommissioning();vTaskDelay(waitingForIdentity||capture?1:pdMS_TO_TICKS(1000));}
#else
void setup() {}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
#endif
