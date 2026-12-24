// Target compilation candidate ONLY. None of these functions are invoked by
// the probe. Do not flash on a machine. No pump, heater or valve output access.
#include <Arduino.h>
#include <memory>
#include <new>
#include <driver/i2c.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include "../../target/Acquisition.h"
#include "../../target/SensorSchedule.h"
#include "../../target/SensorDiagnostics.h"
#if defined(ARDUINO_ARCH_ESP32)
#include "sensor_calibration_nvs.h"
#endif
#include "../../control/NextionIntake.h"
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
namespace gaggia::target {
using namespace rev_b;
// One worker owns the entire I2C bus. No Wire or concurrent clients. Each
// transfer has an SDK timeout; the caller independently rejects late samples.
class EspAdsBus {
public:
    bool begin(){
        i2c_config_t c{};c.mode=I2C_MODE_MASTER;c.sda_io_num=PIN_I2C_SDA;c.scl_io_num=PIN_I2C_SCL;
        c.sda_pullup_en=GPIO_PULLUP_DISABLE;c.scl_pullup_en=GPIO_PULLUP_DISABLE;c.master.clk_speed=100000;
        if(i2c_param_config(I2C_NUM_0,&c)!=ESP_OK)return false;
        return i2c_driver_install(I2C_NUM_0,I2C_MODE_MASTER,0,0,0)==ESP_OK;
    }
    uint64_t now()const{return static_cast<uint64_t>(esp_timer_get_time());}
    bool writeRegister(uint8_t reg,uint16_t val){
        const uint8_t bytes[]={reg,static_cast<uint8_t>(val>>8),static_cast<uint8_t>(val)};
        return i2c_master_write_to_device(I2C_NUM_0,AdsAddress,bytes,sizeof(bytes),waitTicks())==ESP_OK;
    }
    bool readRegister(uint8_t reg,uint16_t& val){
        uint8_t bytes[2]{};
        if(i2c_master_write_read_device(I2C_NUM_0,AdsAddress,&reg,1,bytes,2,waitTicks())!=ESP_OK)return false;
        val=static_cast<uint16_t>((static_cast<unsigned>(bytes[0])<<8)|bytes[1]);return true;
    }
private:
    // Candidate worker timeout. Actual scheduling and bus timing unqualified.
    static TickType_t waitTicks(){auto t=pdMS_TO_TICKS(3);return t?t:1;}
};
class EspThermoBus {
public:
    bool begin(){
        // Explicit read-only software SPI. No MOSI/default SPI bus mapping.
        const auto cs=static_cast<gpio_num_t>(PIN_THERMO_CS), clk=static_cast<gpio_num_t>(PIN_THERMO_CLK), data=static_cast<gpio_num_t>(PIN_THERMO_DO);
        return gpio_set_level(cs,1)==ESP_OK&&gpio_set_level(clk,0)==ESP_OK&&
            gpio_set_direction(data,GPIO_MODE_INPUT)==ESP_OK&&gpio_set_direction(clk,GPIO_MODE_OUTPUT)==ESP_OK&&gpio_set_direction(cs,GPIO_MODE_OUTPUT)==ESP_OK;
    }
    uint64_t now()const{return static_cast<uint64_t>(esp_timer_get_time());}
    bool readWord(uint32_t& raw){
        const auto cs=static_cast<gpio_num_t>(PIN_THERMO_CS), clk=static_cast<gpio_num_t>(PIN_THERMO_CLK), data=static_cast<gpio_num_t>(PIN_THERMO_DO);
        raw=0;bool ok=gpio_set_level(cs,0)==ESP_OK;delayMicroseconds(2);
        for(unsigned bit=0;bit<32&&ok;++bit){
            ok=gpio_set_level(clk,1)==ESP_OK;delayMicroseconds(1);
            raw=(raw<<1)|static_cast<uint32_t>(gpio_get_level(data));
            ok=(gpio_set_level(clk,0)==ESP_OK)&&ok;delayMicroseconds(1);
        }
        return (gpio_set_level(cs,1)==ESP_OK)&&ok;
    }
};
class EspDisplayRx {
public:
    bool begin(){
        uart_config_t c{};c.baud_rate=115200;c.data_bits=UART_DATA_8_BITS;c.parity=UART_PARITY_DISABLE;c.stop_bits=UART_STOP_BITS_1;c.flow_ctrl=UART_HW_FLOWCTRL_DISABLE;c.source_clk=UART_SCLK_APB;
        return uart_param_config(UART_NUM_2,&c)==ESP_OK&&uart_set_pin(UART_NUM_2,PIN_LCD_TX,PIN_LCD_RX,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)==ESP_OK&&uart_driver_install(UART_NUM_2,256,0,0,nullptr,0)==ESP_OK;
    }
    int readByte(){uint8_t b=0;return uart_read_bytes(UART_NUM_2,&b,1,0)==1?b:-1;}
};
} // namespace
// Force all candidate adapters to be linked in the SDK probe, but never run.
// NO operational firmware. This symbol is retained via linker --undefined.
extern "C" __attribute__((noinline)) unsigned gaggia_target_link_check(){
    using namespace gaggia::target;
    EspAdsBus ads;EspThermoBus thermo;EspDisplayRx lcd;
    PressureWorker<EspAdsBus> worker(ads);gaggia::control::DisplayStartup startup;
    unsigned result=0;RawSensorReceipt evidence{};
    if(ads.begin()&&worker.configure(8000,2000)){result+=worker.sample(8000,&evidence).valid;result+=evidence.sample.valid;}
    if(thermo.begin()){result+=readTemperature(thermo,5000,&evidence).valid;result+=evidence.sample.valid;}
    if(lcd.begin()){startup.begin(ads.now(),1000000);result+=pollDisplay(lcd,startup,ads.now(),32);}
    return result;
}

namespace gaggia::target {
bool initRuntimeMailboxes();
bool publishPressure(const SamplePublication&);
bool publishTemperature(const SamplePublication&);
bool publishPressureDiagnostic(const SensorDiagnostic&);
bool publishTemperatureDiagnostic(const SensorDiagnostic&);
#if defined(ARDUINO_ARCH_ESP32)
static PressureLiveUpdate pressureUpdates;
PressureLiveUpdate& operationalPressureUpdates(){return pressureUpdates;}
bool operationalPressureUpdateFailed(){return pressureUpdates.failed();}
#endif
// A step per independently scheduled worker. No actual tasks launched by probe.
// Failed startup remains invalid; retry and bus recovery need qualification.
class AcquisitionSteps {
public:
    // Only the prelaunch owner calls this, before any sensor task starts.
    // Commissioning stays raw. Operational shadow startup requires pressure calibration only; thermocouple remains factory decoded.
    bool restoreControllerCalibration(const control::Policy& policy,const FitPolicy* reviewed,bool allowFactory){
#if defined(ARDUINO_ARCH_ESP32)
        if(calibrated_||!policy.valid())return false;
        SensorCalibrationNvs store;SensorCalibrationCoefficients p{};
        bool factory=false;
        if(!store.effectivePressure(allowFactory,p,factory)||!pressureStartupAccepted(p,reviewed,allowFactory))return false;
        pressureCalibration_=p;policy_=policy;calibrated_=true;return true;
#else
        (void)policy;(void)reviewed;(void)allowFactory;return false;
#endif
    }
    bool beginPressure(){pressureReady_=ads_.begin();return pSchedule_.start(ads_.now(),10000);}
    bool beginTemperature(){tempReady_=thermo_.begin();return tSchedule_.start(thermo_.now(),70000);}
    bool pressureStep(){return pSchedule_.poll(ads_.now(),[&](){
#if defined(ARDUINO_ARCH_ESP32)
        PressureLiveUpdate::Request update{};
        if(calibrated_&&pressureUpdates.take(update)){pressureCalibration_=update.coefficients;pressureUpdateToken_=update.token;}
#endif
        pReceipt_={};
        if(!pressureReady_)return Sample{};
        if(!worker_.configured()){worker_.configure(8000,2000);return Sample{};}
        return worker_.sample(8000,&pReceipt_);
    },[&](const SamplePublication& p){const SensorDiagnostic raw{p,pReceipt_};auto corrected=controllerSample(raw,RawSensorKind::Pressure1015,ads_.now());
#if defined(ARDUINO_ARCH_ESP32)
        if(pressureUpdates.failed())corrected.sample={0,p.sample.time,false,control::SampleFailure::Integrity};
#endif
        if(!publishPressure(corrected))return false;
        (void)publishPressureDiagnostic(raw);
#if defined(ARDUINO_ARCH_ESP32)
        if(pressureUpdateToken_&&corrected.sample.valid&&pressureUpdates.publish({pressureUpdateToken_,corrected.sequence}))pressureUpdateToken_=0;
#endif
        return true;});}
    bool pressureTransportReady()const{return pressureReady_;}
    bool temperatureTransportReady()const{return tempReady_;}
    bool temperatureStep(){return tSchedule_.poll(thermo_.now(),[&](){tReceipt_={};return tempReady_?readTemperature(thermo_,5000,&tReceipt_):Sample{};},[&](const SamplePublication& p){const SensorDiagnostic raw{p,tReceipt_};if(!publishTemperature(controllerSample(raw,RawSensorKind::Temperature31855,thermo_.now())))return false;(void)publishTemperatureDiagnostic(raw);return true;});}
private:
    SamplePublication controllerSample(const SensorDiagnostic& raw,RawSensorKind kind,uint64_t now)const{
        auto pub=raw.publication;
#if defined(ARDUINO_ARCH_ESP32)
        if(!calibrated_||!pub.sample.valid)return pub; // preserve transport failure semantics
        const bool pressure=kind==RawSensorKind::Pressure1015;
        const auto age=pressure?policy_.maxPressureAge:policy_.maxTempAge;
        const float low=pressure?policy_.minPressure:policy_.minTemperature;
        const float high=pressure?policy_.maxPressure:policy_.maxTemperature;
        if(!pressure){if(!control::usable(pub.sample,now,age,low,high)||!diagnosticUsable(raw,kind,now,age))pub.sample={0,pub.sample.time,false,control::SampleFailure::Integrity};return pub;}
        const auto& c=pressureCalibration_;
        double value=0;
        // Preserve original decoded safety envelope AND check corrected value.
        // No corrected reading can renew the raw acquisition timestamp or hide
        // a raw range, transport, freshness or integrity violation.
        if(!control::usable(pub.sample,now,age,low,high)||!c.convert(raw,now,age,value)||value<low||value>high){
            pub.sample={0,pub.sample.time,false,control::SampleFailure::Integrity};return pub;
        }
        pub.sample.value=static_cast<float>(value);
#else
        (void)kind;(void)now;
#endif
        return pub;
    }
#if defined(ARDUINO_ARCH_ESP32)
    SensorCalibrationCoefficients pressureCalibration_{};uint32_t pressureUpdateToken_=0;
    control::Policy policy_{};bool calibrated_=false;
#endif
    EspAdsBus ads_;EspThermoBus thermo_;PressureWorker<EspAdsBus> worker_{ads_};
    RawSensorReceipt pReceipt_{},tReceipt_{};
    SensorSchedule pSchedule_,tSchedule_;bool pressureReady_=false,tempReady_=false;
};
}
extern "C" __attribute__((noinline)) unsigned gaggia_workers_link_check(){
    using namespace gaggia::target;
    if(!initRuntimeMailboxes())return 0;
    AcquisitionSteps s;unsigned n=0;
    if(s.beginPressure())n+=s.pressureStep();
    if(s.beginTemperature())n+=s.temperatureStep();
    return n;
}

#include "../../target/LiveDisplay.h"
#include "../../target/HmiSelectionBridge.h"
#include "../../target/MonitorApi.h"
#include "../../target/AdaptiveObservationInput.h"
#include "native_nextion_link.h"
// Compile-only UART TX adapter. UART FIFO writes are nonblocking; never call
// this on the machine control task. No HMI command can authorize an actuator.
namespace gaggia::target {
bool peekTelemetry(LiveTelemetry&);
HmiSelectionBridge& localHmiSelection();
bool peekAdaptiveObservation(AdaptiveObservationPublication&);
class DisplayStep {
public:
    bool begin(){ready_=rx_.begin();return ready_;}
    bool transportReady()const{return ready_;}
    unsigned poll(SharedTrace<768>* trace=nullptr){
        LiveTelemetry view{};const bool have=peekTelemetry(view);
        const auto now=static_cast<uint64_t>(esp_timer_get_time());
        // Absent, stale or wrong-shot evidence cannot qualify the observation.
        // No real evidence producer is installed yet; fallback remains active.
        AdaptiveObservationPublication evidence{};const bool haveEvidence=peekAdaptiveObservation(evidence);
        consumeAdaptivePublication(observer_,now,have?&view:nullptr,haveEvidence?&evidence:nullptr,250000);
        if(have&&trace){const auto report=observer_.report();trace->consume(now,view,&report);}
        if(!ready_)return 0;
        auto& selection=localHmiSelection();
        HmiSelectionStatus receipt{};if(selection.take(receipt)&&hmiCurrentContext(receipt,pageContext_,page_)){
            lastSelection_=receipt;noticeAt_=now;noticeReady_=true;

        }
        HmiFavoriteLabels incoming{};if(selection.takeLabels(incoming)){
            labels_=incoming;haveLabels_=true;labelsSent_=false;
        }
        query_.generationChanged(selection.generation());
        query_.tick(now);
        for(unsigned i=0;i<64;++i){const int b=rx_.readByte();if(b<0)break;const auto e=input_.byte(now,static_cast<uint8_t>(b));
            const bool wasNative=native_.active();native_.event(now,e);
            if(native_.active()||wasNative){
                if(!wasNative&&native_.active()){query_.invalidate();labelsSent_=false;noticeReady_=false;unsupported_=false;if(!auxOffset_)aux_={};}
                if(native_.active()||e.kind!=HmiKind::Page)continue;
            }
            if(e.kind==HmiKind::Page){query_.pageChanged(int(e.value));if(page_!=int(e.value)){++pageContext_;labelsSent_=false;auxInvalid_=true;noticeReady_=false;unsupported_=false;}page_=int(e.value);pageAt_=now;for(uint8_t v:{uint8_t(0x66),uint8_t(e.value),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);}
            else if(e.kind==HmiKind::Reset){++pageContext_;labelsSent_=false;auxInvalid_=true;noticeReady_=false;unsupported_=false;page_=-1;for(uint8_t v:{uint8_t(e.value),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);if(e.value==0x88)query_.reset();else query_.invalidate();}
            else if(e.kind==HmiKind::Trigger){
                const auto route=hmiTriggerRoute(e.value,page_);
                const bool idle=have&&view.committed&&displayFresh(now,view)&&view.view.mode==MachineMode::Idle&&!popupFrame(view.view).size;
                if(idle&&!selection.pending()&&!aux_.size&&selection.generation()!=UINT32_MAX){
                    if(route==HmiTriggerRoute::Select&&labelsSent_&&labels_.generation==selection.generation())query_.trigger(now,selection.generation(),page_,pageAt_);
                    else if(route==HmiTriggerRoute::SaveStatus&&!query_.outstanding()&&now>=pageAt_&&now-pageAt_<=HmiFavoriteQuery::MaxPageAge){
                        FavoriteIntent intent{selection.generation(),0,now,HmiAction::SaveStatus};intent.page=page_;intent.context=pageContext_;selection.submit(intent);
                    }
                    else if(route==HmiTriggerRoute::Unsupported){unsupported_=true;unsupportedTrigger_=e.value;noticeAt_=now;}
                }
            }
            else if(e.kind==HmiKind::Number){FavoriteIntent intent{};if(!have||!view.committed||!displayFresh(now,view)||view.view.mode!=MachineMode::Idle)query_.invalidate();else if(query_.number(now,e.value,intent)){
                intent.context=pageContext_;
                selection.submit(intent);
            }}
            else if(e.kind==HmiKind::Error){query_.invalidate();auxInvalid_=true;if(e.value==0x00||e.value==0x24){++pageContext_;labelsSent_=false;auxInvalid_=true;page_=-1;for(uint8_t v:{uint8_t(0x00),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);}}
            // Unsupported legacy actions are reported, never simulated as successful.
        }
        unsigned total=0;
        auto write=[&](const uint8_t* p,size_t n){
            const int sent=uart_tx_chars(UART_NUM_2,reinterpret_cast<const char*>(p),n);
            if(sent>0)total+=static_cast<unsigned>(sent);
            return sent>0?static_cast<size_t>(sent):size_t(0);
        };
        if(native_.active()||native_.writing()){
            // Finish any legacy frame that was already partly transmitted.
            if(auxOffset_&&aux_.size){auxOffset_+=write(aux_.bytes.data()+auxOffset_,aux_.size-auxOffset_);if(auxOffset_==aux_.size){aux_={};auxOffset_=0;}return total;}
            if(displayPartial_){output_.step(now,have?&view:nullptr,[&](const uint8_t* p,size_t n){const size_t sent=write(p,n);displayPartial_=sent<n;return sent;});return total;}
            if(query_.sending()){query_.send(now,write);return total;}
            native_.step(now,write);return total;
        }
        // Never interleave a query with a partially transmitted display frame.
        if((noticeReady_||unsupported_)&&(now<noticeAt_||now-noticeAt_>500000)){noticeReady_=false;unsupported_=false;}
        const bool idle=have&&view.committed&&displayFresh(now,view)&&view.view.mode==MachineMode::Idle&&!popupFrame(view.view).size;
        if(!aux_.size&&!displayPartial_&&!query_.outstanding()&&idle&&page_>=0&&page_<=15&&now>=pageAt_&&now-pageAt_<=HmiFavoriteQuery::MaxPageAge){
            if(page_==0&&haveLabels_&&!labelsSent_&&labels_.generation==selection.generation()){aux_=hmiFavoriteBatch(labels_);auxLabels_=true;auxGeneration_=labels_.generation;auxInvalid_=false;}
            else if(noticeReady_&&hmiCurrentContext(lastSelection_,pageContext_,page_)){if(lastSelection_.action==HmiAction::SaveStatus&&lastSelection_.generation!=selection.generation())lastSelection_.admission=ProfileResult::Conflict;aux_=hmiSelectionNotice(lastSelection_);auxLabels_=false;noticeReady_=false;}
            else if(unsupported_){aux_.append(unsupportedTrigger_==9?"popupMSG.t0.txt=\"Factory reset unavailable\"":unsupportedTrigger_==10?"popupMSG.t0.txt=\"Default restore unavailable\"":(unsupportedTrigger_>=2&&unsupportedTrigger_<=4)?"popupMSG.t0.txt=\"Scale not available\"":"popupMSG.t0.txt=\"Use web profile editor\"");aux_.append("page popupMSG");auxLabels_=false;unsupported_=false;}
        }
        if(aux_.size){const auto count=aux_.size-auxOffset_;const auto sent=write(aux_.bytes.data()+auxOffset_,count);auxOffset_+=sent;
            if(auxOffset_==aux_.size){if(auxLabels_&&!auxInvalid_&&page_==0&&auxGeneration_==labels_.generation&&auxGeneration_==selection.generation())labelsSent_=true;aux_={};auxOffset_=0;}
            else if(!auxOffset_)aux_={};
        }
        else if(query_.sending()&&!displayPartial_)query_.send(now,write);
        else output_.step(now,have?&view:nullptr,[&](const uint8_t* p,size_t n){const size_t sent=write(p,n);displayPartial_=sent<n&&(sent>0||displayPartial_);return sent;});
        return total;
    }
private: EspDisplayRx rx_;LiveDisplay output_;AdaptiveRuntimeObserver observer_{250000};
    LegacyHmiInput input_{true};NativePanelTransport native_;HmiFavoriteQuery query_;HmiSelectionStatus lastSelection_{};
    HmiFavoriteLabels labels_{};DisplayBatch aux_{};size_t auxOffset_=0;uint32_t auxGeneration_=0;uint64_t noticeAt_=0;uint32_t unsupportedTrigger_=0;
    bool haveLabels_=false,labelsSent_=false,auxLabels_=false,auxInvalid_=false,noticeReady_=false,unsupported_=false;
    uint32_t pageContext_=0;
    uint64_t pageAt_=0;int page_=-1;bool ready_=false,displayPartial_=false;
};
}
extern "C" __attribute__((noinline)) unsigned gaggia_popup_link_check(){
    gaggia::target::DisplayStep display;
    return display.begin()?display.poll():0;
}

// Dedicated task owners, initialized only by the shadow launch candidate.
namespace gaggia::target {
static AcquisitionSteps ownedAcquisition;
bool restoreControllerCalibration(const control::Policy& policy,const FitPolicy* reviewed,bool allowFactory){return ownedAcquisition.restoreControllerCalibration(policy,reviewed,allowFactory);}
static DisplayStep ownedDisplay;
// Single service-task owner, independent of UART initialization success.
static std::unique_ptr<SharedTrace<768>> latestShot;
// Allocate before the task launch barrier, never while brewing or in an ISR.
// The acquisition-only image and the inert SDK probe do not reserve a trace.
bool prepareShotTrace(){if(!latestShot)latestShot.reset(new(std::nothrow) SharedTrace<768>);return bool(latestShot);}
void discardShotTraceBeforeLaunch(){latestShot.reset();}
bool beginPressureTask(){return ownedAcquisition.beginPressure();}
bool pressureTaskStep(){return ownedAcquisition.pressureStep();}
bool beginTemperatureTask(){return ownedAcquisition.beginTemperature();}
bool pressureTransportReady(){return ownedAcquisition.pressureTransportReady();}
bool temperatureTransportReady(){return ownedAcquisition.temperatureTransportReady();}
bool temperatureTaskStep(){return ownedAcquisition.temperatureStep();}
bool beginDisplayTask(){ownedDisplay.begin();return true;}
bool displayTransportReady(){return ownedDisplay.transportReady();}
void displayTaskStep(){ownedDisplay.poll(latestShot.get());}
// Service readers take only bounded copies; never wait on the controller.
bool readShotSummary(TraceSummary& out){return latestShot&&latestShot->summary(out);}
bool readAdaptiveRuntimeReport(AdaptiveRuntimeReport& out){return latestShot&&latestShot->adaptiveReport(out);}
TraceRead readShotPage(uint64_t id,uint64_t ordinal,TracePage& out){return latestShot?latestShot->page(id,ordinal,out):TraceRead::Missing;}
}

// Compile-only data-export anchor, never invoked by the probe.
extern "C" __attribute__((noinline)) unsigned gaggia_trace_link_check(){
    using namespace gaggia::target;
    char row[768]{};TraceSummary s{};const bool summary=readShotSummary(s);TracePage page{};LiveTelemetry live{};
    const bool have=peekTelemetry(live);const auto now=static_cast<uint64_t>(esp_timer_get_time());
    const bool point=summary&&readShotPage(s.id,s.discarded,page)==TraceRead::Ok&&page.count;
    return unsigned(s.count)+unsigned(point&&traceCsv(page.points[0],row,sizeof row))+unsigned(summary&&traceSummaryJson(now,s,row,sizeof row))+unsigned(telemetryJson(now,have?&live:nullptr,row,sizeof row));
}

// Compile-only observer entry. Synthetic callers can exercise the qualified
// evidence path; the actual shadow service above never supplies such evidence.
extern "C" __attribute__((noinline)) gaggia::target::AdaptiveRuntimeReport gaggia_adaptive_runtime_link_check(gaggia::target::AdaptiveRuntimeObserver& observer,uint64_t now,const gaggia::target::LiveTelemetry* snapshot,const gaggia::target::AdaptiveQualification* qualification,const gaggia::target::QualifiedFlowEvidence* evidence){
    observer.consume(now,snapshot,qualification,evidence);return observer.report();
}
