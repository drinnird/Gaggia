// Target compilation candidate ONLY. None of these functions are invoked by
// the probe. Do not flash on a machine. No pump, heater or valve output access.
#include <Arduino.h>
#include <driver/i2c.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include "../../target/Acquisition.h"
#include "../../target/SensorSchedule.h"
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
// A step per independently scheduled worker. No actual tasks launched by probe.
// Failed startup remains invalid; retry and bus recovery need qualification.
class AcquisitionSteps {
public:
    bool beginPressure(){pressureReady_=ads_.begin();return pSchedule_.start(ads_.now(),10000);}
    bool beginTemperature(){tempReady_=thermo_.begin();return tSchedule_.start(thermo_.now(),70000);}
    bool pressureStep(){return pSchedule_.poll(ads_.now(),[&](){
        if(!pressureReady_)return Sample{};
        if(!worker_.configured()){worker_.configure(8000,2000);return Sample{};}
        return worker_.sample(8000);
    },publishPressure);}
    bool pressureTransportReady()const{return pressureReady_;}
    bool temperatureTransportReady()const{return tempReady_;}
    bool temperatureStep(){return tSchedule_.poll(thermo_.now(),[&](){return tempReady_?readTemperature(thermo_,5000):Sample{};},publishTemperature);}
private:
    EspAdsBus ads_;EspThermoBus thermo_;PressureWorker<EspAdsBus> worker_{ads_};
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
            if(receipt.action==HmiAction::ReadMain||receipt.action==HmiAction::ReadTemperature||receipt.action==HmiAction::ReadPhase){
                if(receipt.admission==ProfileResult::Ok){
                    if(receipt.generation==selection.generation())mainPending_=true;
                    else lastSelection_.admission=ProfileResult::Conflict;
                    noticeReady_=!mainPending_;
                }
            }
            if(receipt.action==HmiAction::EditMain||receipt.action==HmiAction::EditPhase||receipt.action==HmiAction::ProfileTemperature)mainShown_=false;
        }
        HmiFavoriteLabels incoming{};if(selection.takeLabels(incoming)){
            labels_=incoming;haveLabels_=true;labelsSent_=false;
            if(mainGeneration_!=incoming.generation)mainShown_=false;
            if(mainPending_&&lastSelection_.generation!=incoming.generation)mainPending_=false;
        }
        query_.generationChanged(selection.generation());
        query_.tick(now);
        for(unsigned i=0;i<64;++i){const int b=rx_.readByte();if(b<0)break;const auto e=input_.byte(now,static_cast<uint8_t>(b));
            if(e.kind==HmiKind::Page){query_.pageChanged(int(e.value));if(page_!=int(e.value)){++pageContext_;labelsSent_=false;mainShown_=false;mainPending_=false;mainRequested_=false;mainRequestPage_=0;auxInvalid_=true;noticeReady_=false;unsupported_=false;}page_=int(e.value);pageAt_=now;for(uint8_t v:{uint8_t(0x66),uint8_t(e.value),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);}
            else if(e.kind==HmiKind::Reset){++pageContext_;labelsSent_=false;mainShown_=false;mainPending_=false;mainRequested_=false;mainRequestPage_=0;auxInvalid_=true;noticeReady_=false;unsupported_=false;page_=-1;for(uint8_t v:{uint8_t(e.value),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);if(e.value==0x88)query_.reset();else query_.invalidate();}
            else if(e.kind==HmiKind::Trigger){
                const auto route=hmiTriggerRoute(e.value,page_);
                const bool idle=have&&view.committed&&displayFresh(now,view)&&view.view.mode==MachineMode::Idle&&!popupFrame(view.view).size;
                if(idle&&!selection.pending()&&!mainPending_&&!aux_.size&&selection.generation()!=UINT32_MAX){
                    if(route==HmiTriggerRoute::Select&&labelsSent_&&labels_.generation==selection.generation())query_.trigger(now,selection.generation(),page_,pageAt_);
                    else if(route==HmiTriggerRoute::Temperature){if(mainShown_&&mainGeneration_==selection.generation()&&!aux_.size)query_.trigger(now,selection.generation(),page_,pageAt_,HmiAction::ProfileTemperature);else {unsupported_=true;unsupportedTrigger_=0;noticeAt_=now;}}
                    else if(route==HmiTriggerRoute::ReadMain){mainShown_=false;query_.trigger(now,selection.generation(),page_,pageAt_,HmiAction::ReadMain);}
                    else if(route==HmiTriggerRoute::ReadPhase){mainShown_=false;query_.trigger(now,selection.generation(),page_,pageAt_,HmiAction::ReadPhase);}
                    else if(route==HmiTriggerRoute::EditPhase){if(mainShown_&&mainGeneration_==selection.generation())query_.trigger(now,selection.generation(),page_,pageAt_,HmiAction::EditPhase);else {unsupported_=true;unsupportedTrigger_=0;noticeAt_=now;}}
                    else if(route==HmiTriggerRoute::EditMain){if(mainShown_&&mainGeneration_==selection.generation()&&!aux_.size)query_.trigger(now,selection.generation(),page_,pageAt_,HmiAction::EditMain);else {unsupported_=true;unsupportedTrigger_=0;noticeAt_=now;}}
                    else if(route==HmiTriggerRoute::SaveStatus&&!query_.outstanding()&&now>=pageAt_&&now-pageAt_<=HmiFavoriteQuery::MaxPageAge){
                        FavoriteIntent intent{selection.generation(),0,now,HmiAction::SaveStatus};intent.page=page_;intent.context=pageContext_;selection.submit(intent);
                    }
                    else if(route==HmiTriggerRoute::Unsupported){unsupported_=true;unsupportedTrigger_=e.value;noticeAt_=now;}
                }
            }
            else if(e.kind==HmiKind::Number){FavoriteIntent intent{};if(!have||!view.committed||!displayFresh(now,view)||view.view.mode!=MachineMode::Idle)query_.invalidate();else if(query_.number(now,e.value,intent)){
                intent.context=pageContext_;
                if((intent.action==HmiAction::EditMain||intent.action==HmiAction::EditPhase||intent.action==HmiAction::ProfileTemperature)&&(!mainShown_||intent.generation!=mainGeneration_||intent.slot!=mainSlot_)){unsupported_=true;unsupportedTrigger_=0;noticeAt_=now;}
                else selection.submit(intent);
            }}
            else if(e.kind==HmiKind::Error){query_.invalidate();mainShown_=false;mainPending_=false;auxInvalid_=true;if(e.value==0x00||e.value==0x24){++pageContext_;labelsSent_=false;mainRequested_=false;mainRequestPage_=0;auxInvalid_=true;page_=-1;for(uint8_t v:{uint8_t(0x00),uint8_t(255),uint8_t(255),uint8_t(255)})output_.byte(now,v);}}
            // Unsupported legacy actions are reported, never simulated as successful.
        }
        unsigned total=0;
        auto write=[&](const uint8_t* p,size_t n){
            const int sent=uart_tx_chars(UART_NUM_2,reinterpret_cast<const char*>(p),n);
            if(sent>0)total+=static_cast<unsigned>(sent);
            return sent>0?static_cast<size_t>(sent):size_t(0);
        };
        // Never interleave a query with a partially transmitted display frame.
        if((noticeReady_||unsupported_||mainPending_)&&(now<noticeAt_||now-noticeAt_>500000)){noticeReady_=false;unsupported_=false;mainPending_=false;}
        const bool idle=have&&view.committed&&displayFresh(now,view)&&view.view.mode==MachineMode::Idle&&!popupFrame(view.view).size;
        // Automatically request the page projection once on entry; never overwrite
        // an already displayed edit form on ordinary repeated sendme replies.
        if(idle&&(page_==3||page_==7||hmiPhaseFieldCount(page_))&&selection.generation()!=UINT32_MAX&&!mainShown_&&!mainPending_&&!noticeReady_&&!selection.pending()&&!aux_.size&&!query_.outstanding()&&mainRequestPage_!=pageAt_){
            // Mark only after a successful query; explicit refresh is available.
            if(!mainRequested_&&query_.trigger(now,selection.generation(),page_,pageAt_,page_==3?HmiAction::ReadMain:page_==7?HmiAction::ReadTemperature:HmiAction::ReadPhase)){mainRequested_=true;mainRequestPage_=pageAt_;}
        }
        if(!aux_.size&&!displayPartial_&&!query_.outstanding()&&idle&&page_>=0&&page_<=15&&now>=pageAt_&&now-pageAt_<=HmiFavoriteQuery::MaxPageAge){
            auxMain_=false;
            if((page_==3||page_==7||hmiPhaseFieldCount(page_))&&mainPending_&&lastSelection_.context==pageContext_&&lastSelection_.generation==selection.generation()){
                if(page_==3&&lastSelection_.action==HmiAction::ReadMain)aux_=hmiMainBatch(lastSelection_.main);
                else if(lastSelection_.action==HmiAction::ReadPhase&&lastSelection_.page==page_)aux_=hmiPhaseBatch(page_,lastSelection_.phase);
                else if(page_==7&&lastSelection_.action==HmiAction::ReadTemperature)aux_.number("sT.setPoint.val",lastSelection_.deciC/10);
                auxMain_=aux_.size>0;auxLabels_=false;auxInvalid_=false;mainGeneration_=lastSelection_.generation;mainSlot_=lastSelection_.slot;mainPending_=false;
            }
            else if(page_==0&&haveLabels_&&!labelsSent_&&labels_.generation==selection.generation()){aux_=hmiFavoriteBatch(labels_);auxLabels_=true;auxGeneration_=labels_.generation;auxInvalid_=false;}
            else if(noticeReady_&&hmiCurrentContext(lastSelection_,pageContext_,page_)){if(lastSelection_.action==HmiAction::SaveStatus&&lastSelection_.generation!=selection.generation())lastSelection_.admission=ProfileResult::Conflict;aux_=hmiSelectionNotice(lastSelection_);auxLabels_=false;noticeReady_=false;}
            else if(unsupported_){aux_.append(unsupportedTrigger_==9?"popupMSG.t0.txt=\"Factory reset unavailable\"":unsupportedTrigger_==10?"popupMSG.t0.txt=\"Default restore unavailable\"":(unsupportedTrigger_>=2&&unsupportedTrigger_<=4)?"popupMSG.t0.txt=\"Scale not available\"":"popupMSG.t0.txt=\"Not available yet\"");aux_.append("page popupMSG");auxLabels_=false;unsupported_=false;}
        }
        if(aux_.size){const auto count=aux_.size-auxOffset_;const auto sent=write(aux_.bytes.data()+auxOffset_,count);auxOffset_+=sent;
            if(auxOffset_==aux_.size){if(auxMain_&&!auxInvalid_&&(page_==3||page_==7||hmiPhaseFieldCount(page_))&&mainGeneration_==selection.generation())mainShown_=true;if(auxLabels_&&!auxInvalid_&&page_==0&&auxGeneration_==labels_.generation&&auxGeneration_==selection.generation())labelsSent_=true;aux_={};auxOffset_=0;}
            else if(!auxOffset_)aux_={};
        }
        else if(query_.sending()&&!displayPartial_)query_.send(now,write);
        else output_.step(now,have?&view:nullptr,[&](const uint8_t* p,size_t n){const size_t sent=write(p,n);displayPartial_=sent<n&&(sent>0||displayPartial_);return sent;});
        return total;
    }
private: EspDisplayRx rx_;LiveDisplay output_;AdaptiveRuntimeObserver observer_{250000};
    LegacyHmiInput input_;HmiFavoriteQuery query_;HmiSelectionStatus lastSelection_{};
    HmiFavoriteLabels labels_{};DisplayBatch aux_{};size_t auxOffset_=0;uint32_t auxGeneration_=0;uint64_t noticeAt_=0;uint32_t unsupportedTrigger_=0;
    bool haveLabels_=false,labelsSent_=false,auxLabels_=false,auxInvalid_=false,noticeReady_=false,unsupported_=false;
    bool mainShown_=false,mainPending_=false,mainRequested_=false,auxMain_=false;uint32_t mainGeneration_=UINT32_MAX,mainSlot_=UINT32_MAX,pageContext_=0;uint64_t mainRequestPage_=0;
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
static DisplayStep ownedDisplay;
// Single service-task owner, independent of UART initialization success.
static SharedTrace<768> latestShot;
bool beginPressureTask(){return ownedAcquisition.beginPressure();}
bool pressureTaskStep(){return ownedAcquisition.pressureStep();}
bool beginTemperatureTask(){return ownedAcquisition.beginTemperature();}
bool pressureTransportReady(){return ownedAcquisition.pressureTransportReady();}
bool temperatureTransportReady(){return ownedAcquisition.temperatureTransportReady();}
bool temperatureTaskStep(){return ownedAcquisition.temperatureStep();}
bool beginDisplayTask(){ownedDisplay.begin();return true;}
bool displayTransportReady(){return ownedDisplay.transportReady();}
void displayTaskStep(){ownedDisplay.poll(&latestShot);}
// Service readers take only bounded copies; never wait on the controller.
bool readShotSummary(TraceSummary& out){return latestShot.summary(out);}
bool readAdaptiveRuntimeReport(AdaptiveRuntimeReport& out){return latestShot.adaptiveReport(out);}
TraceRead readShotPage(uint64_t id,uint64_t ordinal,TracePage& out){return latestShot.page(id,ordinal,out);}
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
