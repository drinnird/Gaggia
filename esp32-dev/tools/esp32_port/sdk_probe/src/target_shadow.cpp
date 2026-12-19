// Compile/link-only timer/GPIO shadow backend for Arduino-ESP32 2.0.17.
// No GPIO25/26/27 access. Never called from setup or loop. NO deployment.
// IRAM placement candidate only: registration remains non-IRAM until the
// complete driver, literal, data and cache-off execution audit is qualified.
#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/timer.h>
#include <esp_intr_alloc.h>
#include <esp_timer.h>
#include <esp_attr.h>
#include <esp_task_wdt.h>
#include "../../target/TaskLaunch.h"
#include "../../target/ShadowPump.h"
#include "../../target/PumpRegulation.h"
#include "../../target/BrewControl.h"
#include "../../target/LegacyProgram.h"
#include "../../target/MachineShadow.h"
#include "../../target/ShadowTransaction.h"
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
namespace gaggia::target {
namespace {
constexpr auto group=TIMER_GROUP_0;
constexpr auto timer=TIMER_0;
constexpr auto zero=static_cast<gpio_num_t>(rev_b::PIN_ZERO_CROSS);
static ShadowPump shadow;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static bool attempted=false,ready=false; // one initiating task, Core 1 only
GAGGIA_TIMING_INLINE uint64_t clockUs(){return static_cast<uint64_t>(esp_timer_get_time());}
struct ArmShadowTimer {
    GAGGIA_TIMING_INLINE bool operator()(uint64_t width) const {
        // Do not overwrite an unacknowledged timer alarm.
        if(timer_group_get_intr_status_in_isr(group)&(1u<<static_cast<unsigned>(timer)))return false;
        const uint64_t count=timer_group_get_counter_value_in_isr(group,timer);
        if(count>UINT64_MAX-width)return false;
        timer_group_set_alarm_value_in_isr(group,timer,count+width);
        timer_group_enable_alarm_in_isr(group,timer);
        return true;
    }
};
void IRAM_ATTR __attribute__((noinline)) zeroEdge(void*){
    portENTER_CRITICAL_ISR(&mux);
    shadow.edge(clockUs(),ArmShadowTimer{});
    portEXIT_CRITICAL_ISR(&mux);
}
bool IRAM_ATTR __attribute__((noinline)) alarmExpired(void*){
    // The IDF 4.4 wrapper clears status before calling this function and
    // disables the one-shot alarm afterwards if it was not reprogrammed.
    portENTER_CRITICAL_ISR(&mux);
    shadow.expired(clockUs());
    portEXIT_CRITICAL_ISR(&mux);
    return false;
}
// Never hold our mux while invoking task-context timer APIs, which may take
// the IDF timer spinlock. Both callbacks are allocated on the initiating core.
bool beginShadow(){
    if(xPortGetCoreID()!=1||attempted||getApbFrequency()!=80000000u)return false;
    attempted=true;
    timer_config_t c{};
    c.divider=80;c.counter_dir=TIMER_COUNT_UP;c.counter_en=TIMER_PAUSE;
    c.alarm_en=TIMER_ALARM_DIS;c.auto_reload=TIMER_AUTORELOAD_DIS;c.intr_type=TIMER_INTR_LEVEL;
    if(timer_init(group,timer,&c)!=ESP_OK)return false;
    bool callback=false,service=false,handler=false;
    auto fail=[&](){
        if(handler){gpio_intr_disable(zero);gpio_isr_handler_remove(zero);}
        if(service)gpio_uninstall_isr_service();
        timer_pause(group,timer);
        if(callback)timer_isr_callback_remove(group,timer);
        timer_deinit(group,timer);
        return false;
    };
    if(timer_set_counter_value(group,timer,0)!=ESP_OK)return fail();
    if(timer_isr_callback_add(group,timer,alarmExpired,nullptr,ESP_INTR_FLAG_LEVEL1)!=ESP_OK)return fail();
    callback=true;
    if(!shadow.reset(clockUs())||timer_start(group,timer)!=ESP_OK)return fail();
    gpio_config_t pin{};pin.pin_bit_mask=1ULL<<rev_b::PIN_ZERO_CROSS;pin.mode=GPIO_MODE_INPUT;
    pin.pull_up_en=GPIO_PULLUP_DISABLE;pin.pull_down_en=GPIO_PULLDOWN_DISABLE;pin.intr_type=GPIO_INTR_DISABLE;
    if(gpio_config(&pin)!=ESP_OK)return fail();
    // Fail closed if a different service already owns GPIO interrupts.
    if(gpio_install_isr_service(ESP_INTR_FLAG_LEVEL1)!=ESP_OK)return fail();
    service=true;
    if(gpio_isr_handler_add(zero,zeroEdge,nullptr)!=ESP_OK)return fail();
    handler=true;
    if(gpio_set_intr_type(zero,GPIO_INTR_NEGEDGE)!=ESP_OK||gpio_intr_enable(zero)!=ESP_OK)return fail();
    ready=true;return true;
}
bool shadowCommand(unsigned demand,uint64_t lease){
    if(!ready||xPortGetCoreID()!=1)return false;
    portENTER_CRITICAL(&mux);
    const bool ok=shadow.command(clockUs(),demand,lease);
    portEXIT_CRITICAL(&mux);return ok;
}
uint64_t takeShadowCount(){
    if(!ready||xPortGetCoreID()!=1)return 0;
    portENTER_CRITICAL(&mux);
    const auto count=shadow.takeCount();
    portEXIT_CRITICAL(&mux);return count;
}
CountSnapshot countSnapshot(){
    if(!ready||xPortGetCoreID()!=1)return {};
    portENTER_CRITICAL(&mux);
    const auto now=clockUs(); shadow.poll(now); const auto st=shadow.stats();
    const CountSnapshot result{now,st.activations,st.rate!=0&&st.fault==ShadowFault::None,st.rate};
    portEXIT_CRITICAL(&mux);return result;
}
// Core-1 task only. Float/control math runs outside the ISR spinlock.
// This is a shadow-only transaction candidate; never called by setup/loop.
bool brewTransaction(BrewControl& brew,SessionInput input,const BrewCommand& requested){
    if(!ready||xPortGetCoreID()!=1)return false;
    portENTER_CRITICAL(&mux);
    const auto captured=clockUs();shadow.poll(captured);const auto observed=shadow.stats();
    portEXIT_CRITICAL(&mux);
    ShadowTransaction plan(captured,observed);
    brew.tick(captured,input,requested,plan);
    portENTER_CRITICAL(&mux);
    const auto commitAt=clockUs();const bool ok=plan.commit(commitAt,brew.maxPlanningUs(),shadow); // bounded by original grant expiry as well
    portEXIT_CRITICAL(&mux);
    if(!ok)brew.abort(captured,plan); // backend is already OFF under lock
    return ok;
}
// Same shadow transaction boundary as the fixed-command controller. No GPIO writes.
bool profileTransaction(ProfileBrew& brew,SessionInput input){
    if(!ready||xPortGetCoreID()!=1)return false;
    portENTER_CRITICAL(&mux);
    const auto captured=clockUs();shadow.poll(captured);const auto observed=shadow.stats();
    portEXIT_CRITICAL(&mux);
    ShadowTransaction plan(captured,observed);
    brew.tick(captured,input,plan);
    portENTER_CRITICAL(&mux);
    const bool ok=plan.commit(clockUs(),brew.maxPlanningUs(),shadow);
    portEXIT_CRITICAL(&mux);
    if(!ok)brew.abort(captured,plan);
    return ok;
}
// Machine owner, Core 1 only. The same lock protects the pump transaction.
// Heater/valve remain expiring logical grants; no physical sink is installed.
bool machineTransaction(MachineShadow& machine,MachineInput input,bool storageWindow,const ShadowAdaptiveInput* adaptiveInput=nullptr){
    if(!ready||xPortGetCoreID()!=1)return false;
    portENTER_CRITICAL(&mux);
    const auto captured=clockUs();shadow.poll(captured);const auto observed=shadow.stats();
    portEXIT_CRITICAL(&mux);
    ShadowTransaction plan(captured,observed);
    machine.tick(captured,input,plan,storageWindow,adaptiveInput);
    portENTER_CRITICAL(&mux);
    const auto at=clockUs();const bool ok=plan.commit(at,machine.maxPlanningUs(),shadow);
    portEXIT_CRITICAL(&mux);
    if(!ok)machine.rejectCommit(); // actual shadow pump was stopped by commit
    return ok;
}
ShadowStats snapshot(){
    if(!ready||xPortGetCoreID()!=1)return {};
    portENTER_CRITICAL(&mux);
    shadow.poll(clockUs());const auto s=shadow.stats();
    portEXIT_CRITICAL(&mux);return s;
}
}
}
// Retain actual target APIs for compilation and linking; never execute.
extern "C" __attribute__((noinline)) unsigned gaggia_shadow_link_check(){
    using namespace gaggia::target;
    if(!beginShadow())return 0;
    // No simulated pump demand from this anchor, even if called accidentally.
    const auto ok=shadowCommand(0,0);
    const auto s=snapshot();
    return static_cast<unsigned>(ok)+s.rate+static_cast<unsigned>(s.callbacks)+static_cast<unsigned>(takeShadowCount());
}

// Compile/link only; no initialization, no demand and no actuator access.
extern "C" __attribute__((noinline)) unsigned gaggia_flow_link_check(){
    using namespace gaggia::target;
    const auto snap=countSnapshot();
    PumpRegulation pump({60,.27f,-.2f,12.f}); // synthetic test values only
    FlowAccounting flow(200000);
    flow.begin(snap);
    const auto f=flow.update(countSnapshot(),3.f,pump);
    const auto d=pump.pressure(8.f,2.f,3.f,f.mlPerSecond,0.f);
    return d.valid?d.percent:0;
}

// Compile/link only; never called, no backend initialization or GPIO writes.
extern "C" __attribute__((noinline)) unsigned gaggia_transaction_link_check(){
    using namespace gaggia::target;
    const gaggia::control::Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
    BrewControl brew(policy,{60,.27f,-.2f,12},50000,100000);
    return static_cast<unsigned>(brewTransaction(brew,{},{}));
}

// Compile/link only. Synthetic settings, no initialization or physical loads.
extern "C" __attribute__((noinline)) unsigned gaggia_profile_link_check(){
    using namespace gaggia::target;
    const gaggia::control::Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
    ProfileBrew brew(policy,{60,.27f,-.2f,12},50000,100000,{12,12,100,200,60000});
    Program recipe{};recipe.count=2;recipe.phases[0].end=2;recipe.phases[0].stop.timeMs=1000;recipe.phases[1].meta.pressureMode=true;recipe.phases[1].end=6;
    if(!brew.load(recipe))return 0;
    return static_cast<unsigned>(profileTransaction(brew,{}));
}

// Compile-only anchor. No init, no task, no physical load.
extern "C" __attribute__((noinline)) unsigned gaggia_machine_link_check(){
    // Synthetic adaptive fixture for compile/link verification only. Runtime default remains legacy.
    using namespace gaggia::target;
    const MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000,{true,.7f,.4f,2.f,1.f,100.f,0.f,10000,12000,20000,2}};
    MachineShadow machine(cfg);
    Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;
    if(!machine.load(p))return 0;
    return unsigned(machineTransaction(machine,{},false))+unsigned(machine.view().mode);
}

#include "../../target/RuntimeSchedule.h"
#include "../../target/LiveTelemetry.h"
#include "../../target/AdaptiveObservationInput.h"
#include "../../target/ProfileSelection.h"
namespace gaggia::target {
bool peekPressure(SamplePublication&);
bool peekTemperature(SamplePublication&);
bool initRuntimeMailboxes();
bool initRuntimeInputs();
MachineInput readRuntimeInputs(uint64_t);
bool publishTelemetry(const LiveTelemetry&);
bool peekAdaptiveObservation(AdaptiveObservationPublication&);
bool readAdaptiveRuntimeReport(AdaptiveRuntimeReport&);
RecipeIdentity consumeProfileSelection(MachineShadow&,const MachineInput&);

// Candidate single-owner task step: actual mailbox intake and shadow commit.
// No task creation, watchdog registration or physical actuation in the probe.
class RuntimeStep {
public:
    bool begin(uint64_t now,uint64_t period){return xPortGetCoreID()==1&&initRuntimeInputs()&&schedule_.begin(now,period);}
    template<class Feed> bool poll(MachineShadow& machine,Feed&& feed){
        bool supervision=true;
        const bool ok=schedule_.poll(clockUs(),[&](){
            SamplePublication p{},t{};const bool haveP=peekPressure(p),haveT=peekTemperature(t);const auto now=clockUs();
            auto input=readRuntimeInputs(now);
            input.pressure=haveP?pressure_.consume(now,p):control::Sample{};
            input.temperature=haveT?temperature_.consume(now,t):control::Sample{};
            input.inputFault|=pressure_.fault()||temperature_.fault();
            const auto identity=consumeProfileSelection(machine,input); // rejection never aborts a shot
            // Bounded try-read only. The actual target has no qualified hydraulic
            // producer yet; a missing publication always retains conventional flow.
            AdaptiveObservationPublication evidence{};AdaptiveRuntimeReport report{};
            ShadowAdaptiveInput adaptive{};
            if(last_.shotRunning&&identity.id==last_.source.recipeId&&identity.revision==last_.source.recipeRevision&&peekAdaptiveObservation(evidence)&&readAdaptiveRuntimeReport(report))adaptive=shadowAdaptiveInput(now,last_,&evidence,&report);
            const bool committed=machineTransaction(machine,input,false,adaptive.qualified?&adaptive:nullptr);
            last_=telemetry_.captureMachine(clockUs(),machine,input,committed,identity.id,identity.revision);
            publishTelemetry(last_);
            return committed;
        },[&](){shadowCommand(0,0);machine.rejectCommit();publishFault(machine);},[&](){supervision=watchdogAfterCommit(true,feed,[&](){shadowCommand(0,0);machine.rejectCommit();publishFault(machine);});});
        return ok&&supervision;
    }
    void publishFault(MachineShadow& machine){last_={};publishTelemetry(telemetry_.capture(clockUs(),machine.view(),{}, {},machine.telemetryPolicy(),false));}
private:
    RuntimeSchedule schedule_;SampleReceiver pressure_,temperature_;TelemetryCapture telemetry_;LiveTelemetry last_{};
};
}
extern "C" __attribute__((noinline)) unsigned gaggia_runtime_link_check(){
    using namespace gaggia::target;
    const MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow machine(cfg);RuntimeStep task;
    if(!initRuntimeMailboxes()||!task.begin(clockUs(),5000))return 0;
    return unsigned(task.poll(machine,[](){return true;}));
}

namespace gaggia::target {
// Synthetic fixture, no persistent settings/profile input. Compile-only.
static const MachineSettings runtimeFixture{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};
static MachineSettings runtimeConfig=runtimeFixture;
MachineSettings& bootRuntimeConfig(){return runtimeConfig;} // prelaunch owner only
static MachineShadow& ownedMachine(){static MachineShadow machine(runtimeConfig);return machine;}
static RuntimeStep& ownedRuntime(){static RuntimeStep runtime;return runtime;}
bool beginControllerTask(){
    // Subscribe to the existing SDK watchdog; do not reconfigure the global
    // timeout or panic behavior. No controller starts without subscription.
    if(xPortGetCoreID()!=1||esp_task_wdt_add(nullptr)!=ESP_OK)return false;
    if(!ownedMachine().selectManual(2.f,0.f)||!ownedRuntime().begin(clockUs(),5000)||!beginShadow()){
        esp_task_wdt_delete(nullptr);return false;
    }
    return true;
}
bool controllerTaskStep(){return ownedRuntime().poll(ownedMachine(),[](){return esp_task_wdt_reset()==ESP_OK;});}
void stopControllerTask(){shadowCommand(0,0);ownedMachine().rejectCommit();ownedRuntime().publishFault(ownedMachine());esp_task_wdt_delete(nullptr);}
}
