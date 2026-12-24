// Actual low-voltage acquisition startup. Never launches the controller or
// grants output authority. No Wi-Fi, HMI writes or controller calibration apply.
// This is an isolated commissioning target, not an operational machine image.
#include <Arduino.h>
#include <esp_timer.h>
#include "../../target/PeripheralCalibration.h"
#include "../../target/MachineShadow.h"
#include "../../target/TaskLaunch.h"
#if defined(ARDUINO_ARCH_ESP32)
#include "sensor_calibration_nvs.h"
#include "local_usb_import.h"
#endif
namespace gaggia::target {
bool launchPeripheralAcquisition();
TaskHealthSnapshot shadowTaskHealth();
MachineInput readRuntimeInputs(uint64_t);
bool readPressureDiagnostic(SensorDiagnostic&);bool readTemperatureDiagnostic(SensorDiagnostic&);
bool peekPressure(SamplePublication&);bool peekTemperature(SamplePublication&);
namespace {
bool attempted=false,active=false,reported=false,factoryCapture=false;
uint64_t lastReport=0,lastNow=0;
PeripheralCalibration calibration;
#if defined(ARDUINO_ARCH_ESP32)
SensorCalibrationNvs sensorStore;
LocalUsbImport localImport;
CalibrationPreview pendingFit{};RawSensorKind pendingKind=RawSensorKind::Pressure1015;
#endif
char command[224]{};size_t commandSize=0;bool discardCommand=false;
void emitPoint(const CalibrationPoint& p,unsigned index){
    Serial.printf("{\"calibration\":\"point\",\"index\":%u,\"kind\":\"%s\",\"reference\":%.12g,\"count\":%u,\"low\":%d,\"high\":%d,\"sum\":%lld,\"first_us\":\"%llu\",\"last_us\":\"%llu\"}\n",index,p.kind==RawSensorKind::Pressure1015?"pressure":"temperature",p.reference,p.count,p.low,p.high,static_cast<long long>(p.sum),static_cast<unsigned long long>(p.first),static_cast<unsigned long long>(p.last));
}
void reply(const char* status){Serial.printf("{\"calibration\":\"%s\"}\n",status);}
void handleCommand(std::string_view line,uint64_t now,bool allowed){
#if defined(ARDUINO_ARCH_ESP32)
    if(factoryCapture&&line.substr(0,6)=="LOCAL "){
        // Locked composition has no controller or network storage writes.
        // USB Wi-Fi recovery preserves the existing device identity and reboots.
        if(line=="LOCAL WIFI STATUS"){Serial.println("{\"local_import\":\"wifi_ready\"}");return;}
        if(line.substr(0,11)=="LOCAL WIFI "){
            const bool ok=allowed&&!calibration.active()&&localImport.updateWifi(line.substr(11));
            Serial.println(ok?"{\"local_import\":\"wifi_saved\"}":"{\"local_import\":\"wifi_failed\"}");
            if(ok){Serial.flush();ESP.restart();}return;
        }
        // Never format or replace identity with network tasks running.
        if(line=="LOCAL CANCEL"||line=="LOCAL COMMIT"||line.substr(0,15)=="LOCAL DELIVERY "||line.substr(0,11)=="LOCAL DATA ")localImport.handle(line,allowed&&!calibration.active());
        else {localImport.cancel();reply("denied");}return;
    }
    if(localImport.handle(line,allowed&&!calibration.active()))return;
    if(localImport.active()){localImport.cancel();reply("local_import_cancelled");return;}
#endif
    if(line=="CAL CANCEL"){
        calibration.cancel();
#if defined(ARDUINO_ARCH_ESP32)
        pendingFit={};
#endif
        reply("cancelled");return;
    }
    if(!allowed){reply("denied");return;}
#if defined(ARDUINO_ARCH_ESP32)
    if(line=="CAL SAVE"){
        if(calibration.active()||pendingFit.status!=FitStatus::AcceptedPreview){reply("no_accepted_fit");return;}
        const bool ok=sensorStore.store(pendingKind,&pendingFit);pendingFit={};reply(ok?"saved_diagnostic_only":"save_failed");return;
    }
    if(line=="CAL CLEAR P"||line=="CAL CLEAR T"){
        if(factoryCapture){reply("denied");return;}
        if(calibration.active()){reply("busy");return;}
        pendingFit={};reply(sensorStore.store(line.back()=='P'?RawSensorKind::Pressure1015:RawSensorKind::Temperature31855,nullptr)?"cleared":"clear_failed");return;
    }
    // New evidence or policy invalidates a previously accepted pending fit.
    if(line.substr(0,10)=="CAL RESET "||line.substr(0,10)=="CAL POINT "||line.substr(0,8)=="CAL FIT ")pendingFit={};
#endif
    if(line=="CAL RESET P"||line=="CAL RESET T"){
        reply(calibration.reset(line.back()=='P'?RawSensorKind::Pressure1015:RawSensorKind::Temperature31855)?"reset":"busy");return;
    }
    if(line.substr(0,10)=="CAL POINT "){
        double ref=0;SamplePublication latest{};
        const bool ready=calibration.selected()&&(calibration.kind()==RawSensorKind::Pressure1015?peekPressure(latest):peekTemperature(latest));
        reply(ready&&calibrationDecimal(line.substr(10),ref)&&calibration.begin(now,ref,latest.sequence,allowed)?"collecting":"rejected");return;
    }
    if(line.substr(0,8)=="CAL FIT "){
        FitPolicy policy{};if(!calibrationFitFields(line.substr(8),policy)){reply("invalid_policy");return;}
        const auto fit=calibration.fit(policy,allowed);
#if defined(ARDUINO_ARCH_ESP32)
        if(fit.status==FitStatus::AcceptedPreview){pendingFit=fit;pendingKind=calibration.kind();}
#endif
        Serial.printf("{\"calibration\":\"fit\",\"status\":%u,\"accepted\":%s,\"counts_per_unit\":%.12g,\"zero_code\":%.12g,\"temperature_offset\":%.12g,\"corrected_error\":[%.12g,%.12g,%.12g],\"applied\":false}\n",unsigned(fit.status),fit.status==FitStatus::AcceptedPreview?"true":"false",fit.countsPerUnit,fit.zeroCode,fit.temperatureOffset,fit.correctedError[0],fit.correctedError[1],fit.correctedError[2]);return;
    }
    reply("unknown_command");
}
void pollCommands(uint64_t now,bool allowed){
    for(unsigned n=0;n<64&&Serial.available()>0;++n){const int c=Serial.read();if(c<0)break;
        if(c=='\n'){if(discardCommand)reply("invalid_command");else if(commandSize)handleCommand({command,commandSize},now,allowed);volatile char* wipe=command;for(size_t i=0;i<sizeof command;++i)wipe[i]=0;commandSize=0;discardCommand=false;continue;}
        if(c=='\r')continue;
        if(c<32||c>126||commandSize==sizeof command){discardCommand=true;continue;}
        if(!discardCommand)command[commandSize++]=char(c);
    }
}
}
bool beginPeripheralCommissioning(){
    if(attempted)return false;
    attempted=true;Serial.begin(115200);
    Serial.println("GAGGIA PERIPHERAL COMMISSIONING: isolated low-voltage inputs only; no actuators");
    if(ESP.getFlashChipSize()!=4194304UL){Serial.println("BOOT_DENIED_FLASH_SIZE");return false;}
    if(!launchPeripheralAcquisition()){Serial.println("BOOT_FAILED_ACQUISITION");return false;}
    active=true;return true;
}
// Prelaunch only, after the locked composition has created acquisition and
// interface tasks. This path cannot create a controller or grant output power.
void enableFactoryCommissioningCapture(){attempted=true;factoryCapture=true;active=true;}
bool factoryCommissioningCaptureActive(){return factoryCapture&&active;}
void pollPeripheralCommissioning(){
    if(!active)return;
    const auto tick=esp_timer_get_time();
    if(tick<0||uint64_t(tick)<lastNow){active=false;Serial.println("CLOCK_FAULT");return;}
    const auto now=uint64_t(tick);lastNow=now;
    // Maintain switch decoder at loop cadence rather than report cadence.
    const auto input=readRuntimeInputs(now);
    const auto health=shadowTaskHealth();
    // This entry point has no actuator backend, controller, or radio. The USB
    // operator must keep both switches released throughout local capture.
    const bool captureAllowed=!input.brew&&!input.steam&&!input.stop&&!input.inputFault&&input.selection==Selection::None&&
        (health.initialized&3u)==3u&&!(health.failed&3u)&&!(health.exited&3u);
#if defined(ARDUINO_ARCH_ESP32)
    if(!captureAllowed){pendingFit={};localImport.cancel();}
#endif
    pollCommands(now,captureAllowed);
    if(calibration.active()){
        SamplePublication latest{};SensorDiagnostic evidence{};
        const bool pressure=calibration.kind()==RawSensorKind::Pressure1015;
        if(!(pressure?peekPressure(latest):peekTemperature(latest)))latest={};
        if(!(pressure?readPressureDiagnostic(evidence):readTemperatureDiagnostic(evidence)))evidence={};
        const auto update=calibration.poll(now,latest,evidence,captureAllowed);
        if(update==PeripheralCalibration::Update::Complete)emitPoint(calibration.point(calibration.count()-1),calibration.count());
        else if(update==PeripheralCalibration::Update::Rejected)reply("rejected");
    }
    if(reported&&now-lastReport<1000000)return;
    reported=true;lastReport=now;
    SensorDiagnostic p{},t{};SamplePublication latest{};
    if(!readPressureDiagnostic(p)||!peekPressure(latest)||latest.sequence!=p.publication.sequence)p={};
    if(!readTemperatureDiagnostic(t)||!peekTemperature(latest)||latest.sequence!=t.publication.sequence)t={};
    // Failed/exited tasks cannot contribute evidence even if a last good
    // mailbox publication happens to remain within the freshness bound.
    const auto unavailable=unsigned(health.failed|health.exited|uint8_t(~health.initialized));
    if(unavailable&1u)p={};
    if(unavailable&2u)t={};
#if defined(ARDUINO_ARCH_ESP32)
    // Corrections are a separate diagnostic channel; never modify raw sample
    // publications or protection inputs. A missing/invalid record yields null.
    double cp=0,ct=0;const bool hp=sensorStore.corrected(p,RawSensorKind::Pressure1015,now,cp),ht=sensorStore.corrected(t,RawSensorKind::Temperature31855,now,ct);
    char bp[48]="null",bt[48]="null";
    if(hp)std::snprintf(bp,sizeof bp,"%.8g",cp);
    if(ht)std::snprintf(bt,sizeof bt,"%.8g",ct);
    Serial.printf("{\"calibration\":\"stored_projection\",\"pressure_bar\":%s,\"temperature_c\":%s,\"controller_applied\":false}\n",bp,bt);
#endif
    char sensors[512]{};
    const auto reply=sensorDiagnosticsJson(now,p,t,sensors,sizeof sensors);
    if(reply.status!=200){Serial.println("REPORT_FAILED");return;}
    Serial.printf("{\"schema\":1,\"mode\":\"peripheral-commissioning\",\"actuator_backend\":false,\"task_initialized\":%u,\"task_failed\":%u,\"task_exited\":%u,\"brew_switch\":%s,\"steam_switch\":%s,\"selection\":%u,\"input_fault\":%s,\"sensors\":%s}\n",
        unsigned(health.initialized),unsigned(health.failed),unsigned(health.exited),input.brew?"true":"false",input.steam?"true":"false",unsigned(input.selection),input.inputFault?"true":"false",sensors);
}
}
// Retained in the ordinary compile-only SDK probe so the real boot path is
// target-compiled even when that probe's setup remains inert.
extern "C" __attribute__((noinline)) bool gaggia_peripheral_startup_compile_check(){return gaggia::target::beginPeripheralCommissioning();}
extern "C" __attribute__((noinline)) void gaggia_peripheral_poll_compile_check(){gaggia::target::pollPeripheralCommissioning();}
