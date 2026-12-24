// Timer/PSM owner for Arduino-ESP32 2.0.17.
// Physical PCBv3a sink may be staged by the trusted qualified boot entry.
// Default setup and isolated targets never request installation. NO deployment.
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
#include "../../target/RuntimeStorageHandoff.h"
#include "../../target/OperationalPumpLink.h"
#include "pcbv3a_actuator_port.h"
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
namespace gaggia::target {
wizard::OperationalPumpLink* operationalPumpLink();
bool takeOperationalPumpCurve(PumpDeliveryCurve&);
bool operationalPressureUpdateFailed();
namespace {
constexpr auto group=TIMER_GROUP_0;
constexpr auto timer=TIMER_0;
constexpr auto zero=static_cast<gpio_num_t>(rev_b::PIN_ZERO_CROSS);
static ShadowPump shadow;
static Pcbv3aActuatorPort outputs;
constexpr auto leaseTimer=TIMER_1;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static bool attempted=false,ready=false,outputAttempted=false; // one initiating task, Core 1 only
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
    const auto now=clockUs();const auto before=shadow.stats();
    shadow.edge(now,ArmShadowTimer{});
    if(!outputs.edge(now,before,shadow.stats()))shadow.command(now,0,0);
    portEXIT_CRITICAL_ISR(&mux);
}
bool IRAM_ATTR __attribute__((noinline)) alarmExpired(void*){
    // The IDF 4.4 wrapper clears status before calling this function and
    // disables the one-shot alarm afterwards if it was not reprogrammed.
    portENTER_CRITICAL_ISR(&mux);
    outputs.pulseEnded(); // physical pump clear precedes timing bookkeeping
    const auto now=clockUs();shadow.expired(now);
    if(outputs.enabled()&&shadow.stats().fault!=ShadowFault::None)outputs.trip();
    portEXIT_CRITICAL_ISR(&mux);
    return false;
}
// Separate peripheral timer for withdrawal of heater/valve/pump authority
// if the controller stops publishing. Periodic latency is not hard real-time
// certification; an external independent cutoff is still mandatory.
bool IRAM_ATTR __attribute__((noinline)) outputLeaseTick(void*){
    portENTER_CRITICAL_ISR(&mux);
    if(outputs.enabled()){
        const auto now=clockUs();shadow.poll(now);
        if(!outputs.supervise(now)||shadow.stats().fault!=ShadowFault::None){outputs.trip();shadow.command(now,0,0);}
    }
    portEXIT_CRITICAL_ISR(&mux);return false;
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
    // Raw commands are only a diagnostic path. Once physical outputs are
    // installed, only the full machine transaction may request nonzero power.
    if(outputs.enabled()&&demand){outputs.trip();shadow.command(clockUs(),0,0);portEXIT_CRITICAL(&mux);return false;}
    const bool ok=shadow.command(clockUs(),demand,lease);
    if(!demand||!ok)outputs.off();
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
    if(!ready||xPortGetCoreID()!=1||outputs.enabled())return false;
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
    if(!ready||xPortGetCoreID()!=1||outputs.enabled())return false;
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
// Machine owner, Core 1 only. Pump transaction and physical output lease
// are committed under the same lock, when a qualified sink is installed.
bool machineTransaction(MachineShadow& machine,MachineInput input,bool storageWindow,const ShadowAdaptiveInput* adaptiveInput=nullptr,RuntimeStorageHandoff* storage=nullptr){
    if(!ready||xPortGetCoreID()!=1)return false;
    portENTER_CRITICAL(&mux);
    const auto captured=clockUs();shadow.poll(captured);const auto observed=shadow.stats();
    const bool physical=outputs.enabled()&&outputs.healthy(),off=outputs.storageOff();
    portEXIT_CRITICAL(&mux);
    ShadowTransaction plan(captured,observed);
    // Handle only actual controller state, never a forged service view.
    bool acknowledgeStorage=false,storageEnded=false;
    if(storage){
        const auto state=storage->state();
        const uint64_t pressureAt=state==StorageHandoffState::Done?storage->pressureAppliedAt():0;
        const bool pressureWait=pressureAt&&input.pressure.time<pressureAt&&captured>=pressureAt&&captured-pressureAt<=machine.telemetryPolicy().maxPressureAge;
        if(!pressureWait&&(state==StorageHandoffState::Done||state==StorageHandoffState::Failed||state==StorageHandoffState::CancelRequested)){
            const bool wasStorage=machine.view().mode==MachineMode::Storage;
            bool applied=true;PumpDeliveryCurve curve{};
            if(takeOperationalPumpCurve(curve))applied=state==StorageHandoffState::Done&&wasStorage&&machine.installDeliveryCurve(curve);
            if(pressureAt){const auto& policy=machine.telemetryPolicy();applied=applied&&wasStorage&&input.pressure.time>=pressureAt&&control::usable(input.pressure,captured,policy.maxPressureAge,policy.minPressure,policy.maxPressure)&&machine.pressureCalibrationChanged();}
            const bool ended=wasStorage?machine.endStorage(true,state==StorageHandoffState::Done&&applied):state==StorageHandoffState::CancelRequested;
            if(!applied||operationalPressureUpdateFailed())machine.rejectCommit();
            if(!ended)machine.rejectCommit();
            acknowledgeStorage=true;storageEnded=ended;
        }
        storageWindow=storage->requested()&&input.rinse==RinseState::Disarmed&&!input.brew&&!input.steam&&!input.stop&&!input.inputFault&&input.selection==Selection::None;
        if(storageWindow)machine.requestSave();
    }
    if(storage)if(auto* link=operationalPumpLink())input.pumpMaintenance=link->step(captured,input,machine.view(),machine.telemetryPolicy(),observed,physical,off);
    machine.tick(captured,input,plan,storageWindow,adaptiveInput);
    portENTER_CRITICAL(&mux);
    shadow.setCountCeiling(input.pumpMaintenance.run?input.pumpMaintenance.countCeiling:0);
    const auto at=clockUs();bool ok=plan.commit(at,machine.maxPlanningUs(),shadow);
    if(ok)ok=outputs.commit(at,machine.view().grant,shadow.stats());
    if(ok&&storage&&storageWindow&&outputs.storageOff()&&storage->requested()&&machine.beginStorage(captured,shadow,true,storage->startupPressure())){
        // Demand already withdrawn and quiescent under ISR mux. If the
        // service cancelled before this receipt, keep outputs off and exit
        // through the same release interlock; no flash has been started.
        if(!storage->entered()){
            if(!machine.endStorage(true,false))ok=false;
            storage->acknowledge(false);
        }
    }
    if(!ok){outputs.off();shadow.command(at,0,0);}
    portEXIT_CRITICAL(&mux);
    if(!ok)machine.rejectCommit();
    if(acknowledgeStorage)storage->acknowledge(ok&&storageEnded&&machine.view().fault==MachineFault::None);
    return ok;
}
// Coherent post-commit observation of the installed output sink and its
// timing owner. Logical activations are NOT evidence of delivered water.
CountSnapshot deliveryCountSnapshot(){
    if(!ready||xPortGetCoreID()!=1)return {};
    portENTER_CRITICAL(&mux);const auto now=clockUs();shadow.poll(now);const auto st=shadow.stats();
    const CountSnapshot out{now,st.activations,outputs.enabled()&&outputs.healthy()&&st.rate&&st.fault==ShadowFault::None,st.rate};
    portEXIT_CRITICAL(&mux);return out;
}
ShadowStats snapshot(){
    if(!ready||xPortGetCoreID()!=1)return {};
    portENTER_CRITICAL(&mux);
    shadow.poll(clockUs());const auto s=shadow.stats();
    portEXIT_CRITICAL(&mux);return s;
}
}
// Not wired to synthetic settings, HTTP, NVS or any existing startup. Only a
// qualified local commissioning owner may invoke this before actuation.
bool installPcbv3aActuatorPort(const Pcbv3aOutputApproval& approval){
    if(xPortGetCoreID()!=1||!ready||!approval.allowed()||outputAttempted)return false;
    outputAttempted=true;
    if(!shadowCommand(0,0))return false;
    const auto st=snapshot();if(st.pending||st.logicalGate||st.fault!=ShadowFault::None)return false;
    if(!Pcbv3aActuatorPort::configurePins(approval))return false;
    portENTER_CRITICAL(&mux);outputs.markConfigured();portEXIT_CRITICAL(&mux);
    timer_config_t c{};c.divider=80;c.counter_dir=TIMER_COUNT_UP;c.counter_en=TIMER_PAUSE;
    c.alarm_en=TIMER_ALARM_EN;c.auto_reload=TIMER_AUTORELOAD_EN;c.intr_type=TIMER_INTR_LEVEL;
    if(timer_init(group,leaseTimer,&c)!=ESP_OK){portENTER_CRITICAL(&mux);outputs.trip();portEXIT_CRITICAL(&mux);return false;}
    bool callback=false;
    auto fail=[&](){timer_pause(group,leaseTimer);if(callback)timer_isr_callback_remove(group,leaseTimer);timer_deinit(group,leaseTimer);portENTER_CRITICAL(&mux);outputs.trip();portEXIT_CRITICAL(&mux);return false;};
    if(timer_set_counter_value(group,leaseTimer,0)!=ESP_OK||timer_set_alarm_value(group,leaseTimer,1000)!=ESP_OK)return fail();
    if(timer_isr_callback_add(group,leaseTimer,outputLeaseTick,nullptr,ESP_INTR_FLAG_LEVEL1)!=ESP_OK)return fail();
    callback=true;
    if(timer_start(group,leaseTimer)!=ESP_OK)return fail();
    portENTER_CRITICAL(&mux);if(shadow.stats().fault==ShadowFault::None)outputs.enableLeaseClock();else outputs.trip();const bool enabled=outputs.enabled();portEXIT_CRITICAL(&mux);if(!enabled)return fail();return true;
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
#include "../../target/RinseIntent.h"
#include "native_nextion_link.h"
namespace gaggia::target {
bool peekPressure(SamplePublication&);
bool peekTemperature(SamplePublication&);
bool initRuntimeMailboxes();
bool initRuntimeInputs();
MachineInput readRuntimeInputs(uint64_t);
bool publishTelemetry(const LiveTelemetry&);
bool peekAdaptiveObservation(AdaptiveObservationPublication&);
bool readAdaptiveRuntimeReport(AdaptiveRuntimeReport&);
RecipeIdentity consumeProfileSelection(MachineShadow&,const MachineInput&,uint64_t);
RuntimeStorageHandoff& runtimeStorageHandoff();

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
            // Consume local rinse intent only on the actual controller owner.
            // Compare the retained, committed shot identity; the service
            // cannot assert release, sensor health, line or pump quiescence.
            const auto& policy=machine.telemetryPolicy();const auto st=snapshot();
            const bool healthy=last_.committed&&displayFresh(now,last_)&&!input.stop&&!input.inputFault&&st.rate&&st.fault==ShadowFault::None&&machine.view().fault==MachineFault::None&&
                control::usable(input.pressure,now,policy.maxPressureAge,policy.minPressure,policy.maxPressure)&&
                control::usable(input.temperature,now,policy.maxTempAge,policy.minTemperature,policy.maxTemperature);
            const RinseObservation observation{healthy,input.brew,input.steam,input.selection};
            if(machine.view().rinseTimedOut)rinse_.invalidate();
            RinsePanelRequest request{};
            if(rinseReplyPending_&&rinsePanelReplies().put(rinseReply_))rinseReplyPending_=false;
            if(!rinseReplyPending_&&rinsePanelRequests().take(request)){
                bool accepted=false;
                if(request.ticket&&request.shot&&request.shot==last_.shotId&&now>=request.at&&now-request.at<=500000&&healthy&&!st.pending&&!st.logicalGate){
                    if(request.home)accepted=rinse_.retainedShot()==request.shot&&rinse_.home(observation);
                    else if(machine.rinseCanPrepare()&&!last_.shotRunning)accepted=rinse_.prepare(now,request.ticket,last_.shotId,last_.shotEnd,observation);
                }
                rinseReply_={request.ticket,accepted};rinseReplyPending_=!rinsePanelReplies().put(rinseReply_);
            }
            input.rinse=rinse_.observe(now,observation,last_.shotId);
            const auto identity=consumeProfileSelection(machine,input,now); // rejection never aborts a shot
            // Bounded try-read only. The actual target has no qualified hydraulic
            // producer yet; a missing publication always retains conventional flow.
            AdaptiveObservationPublication evidence{};AdaptiveRuntimeReport report{};
            ShadowAdaptiveInput adaptive{};
            if(last_.shotRunning&&identity.id==last_.source.recipeId&&identity.revision==last_.source.recipeRevision&&peekAdaptiveObservation(evidence)&&readAdaptiveRuntimeReport(report))adaptive=shadowAdaptiveInput(now,last_,&evidence,&report);
            const bool committed=machineTransaction(machine,input,false,adaptive.qualified?&adaptive:nullptr,&runtimeStorageHandoff());
            const auto delivery=committed&&machine.view().mode==MachineMode::Brew?deliveryCountSnapshot():CountSnapshot{};
            last_=telemetry_.captureMachine(clockUs(),machine,input,committed,identity.id,identity.revision);
            if(delivery.valid&&last_.shotRunning&&!last_.view.pressureHeld&&control::usable(last_.pressure,delivery.timeUs,last_.pressureAge,policy.minPressure,policy.maxPressure))last_.deliveryCount=delivery;
            publishTelemetry(last_);
            return committed;
        },[&](){shadowCommand(0,0);machine.rejectCommit();publishFault(machine);},[&](){supervision=watchdogAfterCommit(true,feed,[&](){shadowCommand(0,0);machine.rejectCommit();publishFault(machine);});});
        return ok&&supervision;
    }
    void publishFault(MachineShadow& machine){last_={};publishTelemetry(telemetry_.capture(clockUs(),machine.view(),{}, {},machine.telemetryPolicy(),false));}
private:
    RuntimeSchedule schedule_;SampleReceiver pressure_,temperature_;TelemetryCapture telemetry_;LiveTelemetry last_{};
    RinseIntent rinse_;RinsePanelReply rinseReply_{};bool rinseReplyPending_=false;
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
static Pcbv3aOutputApproval stagedOutput{};
static bool qualifiedOutputRequested=false;
LaunchState shadowLaunchState();
// Prelaunch only; never call this from web, Nextion, NVS or a synthetic path.
// The supplied configuration must come from the same reviewed local owner as
// the independent electrical and calibration evidence. No fixture fallback.
bool stageQualifiedController(const MachineSettings& config,const Pcbv3aOutputApproval& approval){
    if(shadowLaunchState()!=LaunchState::Dormant||qualifiedOutputRequested||!approval.allowed())return false;
    if(!config.policy.valid()||!config.calibration.valid()||!config.thermal.valid()||!config.fill.valid()||!config.flowPeriod||!config.maxFlowInterval||!config.recoveryUs||config.policy.maxLease>30000||!defaultBrewTemperatureAllowed(config.thermal.brewTemp,config))return false;
    runtimeConfig=config;stagedOutput=approval;qualifiedOutputRequested=true;return true;
}
void discardQualifiedController(){if(shadowLaunchState()==LaunchState::Dormant){qualifiedOutputRequested=false;stagedOutput={};runtimeConfig=runtimeFixture;}}
MachineSettings& bootRuntimeConfig(){return runtimeConfig;} // prelaunch owner only
static MachineShadow& ownedMachine(){static MachineShadow machine(runtimeConfig);return machine;}
static RuntimeStep& ownedRuntime(){static RuntimeStep runtime;return runtime;}
bool applyBootMachinePreferences(MachineShadow&);
bool beginControllerTask(){
    // Subscribe to the existing SDK watchdog; do not reconfigure the global
    // timeout or panic behavior. No controller starts without subscription.
    if(xPortGetCoreID()!=1||esp_task_wdt_add(nullptr)!=ESP_OK)return false;
    if(!applyBootMachinePreferences(ownedMachine())||!ownedRuntime().begin(clockUs(),5000)||!beginShadow()){
        esp_task_wdt_delete(nullptr);return false;
    }
    if(qualifiedOutputRequested&&!installPcbv3aActuatorPort(stagedOutput)){
        shadowCommand(0,0);ownedMachine().rejectCommit();ownedRuntime().publishFault(ownedMachine());esp_task_wdt_delete(nullptr);return false;
    }
    return true;
}
bool controllerTaskStep(){return ownedRuntime().poll(ownedMachine(),[](){return esp_task_wdt_reset()==ESP_OK;});}
void stopControllerTask(){shadowCommand(0,0);ownedMachine().rejectCommit();ownedRuntime().publishFault(ownedMachine());esp_task_wdt_delete(nullptr);}
}
