#pragma once
// Proposed 320x240 page contract, isolated test output only. No UART, GPIO,
// start, arm, storage or page-navigation authority. All destinations are fixed.
#include "DeviceTimeZone.h"
#include "HmiLocalCatalog.h"
#include "StopTargetJournal.h"
#include "LiveTelemetry.h"
#include "ShotTrace.h"
#include "../host/lcd_preview/BrewScreenState.h"
#include "../isolated_web/src/ScanSession.h"
namespace gaggia::target {
enum class HmiField : uint8_t { Clock, Status, Profile, Pressure, Temperature, WeightTarget, VolumeTarget, TimeTarget,
    LocalRow0, LocalRow1, LocalRow2, LocalPage, LocalToken, Zone, Format, Brightness, Sleep, Units, ReturnHome, ShotTime, ShotWater, ShotWeight, ShotEnd, WifiRow0, WifiRow1, WifiRow2, WifiInfo0, WifiInfo1, WifiInfo2, WifiPage, WifiToken, WifiState, StopTitle, StopDraft, LiveTime, LivePressure, LiveTemp, LiveFlow, LiveYield, LivePhase, RinseStatus, RinsePressure, RinseTemp, WifiDraftName, WifiDraftMask, WifiDraftStatus, SteamTarget, BrewDelta, ThermalStatus, BasketPrefill, StartupProfile, BrewingStatus, OnlineStatus, ShotTimer, MachineNameLabel, DateZone, DateFormat, BrewReturn, BrewTimer, Count };
inline constexpr const char* hmiFields[]={"home.clock.txt","home.status.txt","home.profile.txt","home.pressure.txt","home.temp.txt","home.weight.txt","home.volume.txt","home.time.txt",
    "profiles.row0.txt","profiles.row1.txt","profiles.row2.txt","profiles.pg.txt","profiles.token.txt","display.zone.txt","display.format.txt","display.bright.txt","display.sleep.txt","display.units.txt","display.ret.txt","summary.elapsed.txt","summary.water.txt","summary.yield.txt","summary.reason.txt",
    "networks.row0.txt","networks.row1.txt","networks.row2.txt","networks.info0.txt","networks.info1.txt","networks.info2.txt","networks.pg.txt","networks.token.txt","networks.status.txt","stopedit.title.txt","stopedit.target.txt","extraction.elapsed.txt","extraction.pressure.txt","extraction.temp.txt","extraction.flow.txt","extraction.yield.txt","extraction.phase.txt","rinse.status.txt","rinse.pressure.txt","rinse.temp.txt","wifikey.ssid.txt","wifikey.mask.txt","wifikey.status.txt","thermal.steam.txt","thermal.delta.txt","thermal.status.txt","brewing.prefill.txt","brewing.startup.txt","brewing.status.txt","profiles.status.txt","display.timer.txt","networks.machine.txt","datetime.zone.txt","datetime.format.txt","brewing.ret.txt","brewing.timer.txt"};
static_assert(sizeof hmiFields/sizeof *hmiFields==size_t(HmiField::Count));
struct HmiPageWire {
    std::array<uint8_t,512> bytes{}; size_t size=0; bool ok=true;
    // Internal fixed commands only; never pass untrusted user strings here.
    bool command(std::string_view value){
        if(!ok||value.empty()||value.size()+3>bytes.size()-size){ok=false;size=0;return false;}
        for(unsigned char c:value)if(c<32||c>126){ok=false;size=0;return false;}
        for(unsigned char c:value)bytes[size++]=c;
        for(int j=0;j<3;++j)bytes[size++]=0xff;
        return true;
    }
    bool text(HmiField field,std::string_view value){
        const auto i=size_t(field);if(!ok||i>=size_t(HmiField::Count)||value.size()>40){ok=false;size=0;return false;}
        // Conservative printable ASCII; never allow delimiters or escapes.
        for(unsigned char c:value)if(c<32||c>126||c=='"'||c=='\\'){ok=false;size=0;return false;}
        const size_t n=std::strlen(hmiFields[i]);if(n+value.size()+6>bytes.size()-size){ok=false;size=0;return false;}
        auto add=[&](std::string_view s){for(unsigned char c:s)bytes[size++]=c;};
        add(hmiFields[i]);add("=\"");add(value);add("\"");for(int j=0;j<3;++j)bytes[size++]=0xff;
        return true;
    }
    void integer(HmiField field,uint64_t n,const char* suffix=""){
        char buf[41]{};int k=std::snprintf(buf,sizeof buf,"%llu%s",static_cast<unsigned long long>(n),suffix);
        if(k<0||size_t(k)>=sizeof buf){ok=false;size=0;return;}text(field,buf);
    }
    void decimal(HmiField field,float v,const char* suffix){
        if(!std::isfinite(v)||v< -10000||v>10000){text(field,"");return;}
        char buf[41]{};int k=std::snprintf(buf,sizeof buf,"%.1f%s",double(v),suffix);if(k<0||size_t(k)>=sizeof buf){ok=false;size=0;return;}text(field,buf);
    }
};
inline const char* homeStatus(uint64_t now,const LiveTelemetry& s,float target,float tolerance){
    if(s.view.mode==MachineMode::Critical||s.view.mode==MachineMode::Recover)return "Fault";
    if(!s.committed||!displayFresh(now,s))return "Unavailable";
    switch(s.view.mode){case MachineMode::WaitBrewRelease:case MachineMode::WaitRelease:return "Reset switch";case MachineMode::Brew:return "Brewing";case MachineMode::Steam:return "Steam";case MachineMode::HotWater:return "Hot water";case MachineMode::ShotComplete:return "Shot complete";case MachineMode::Storage:return "Saving";case MachineMode::Rinse:return "Rinse";case MachineMode::PumpMaintenance:return "Pump calibration";case MachineMode::Startup:return "Not ready";default:break;}
    const auto& g=s.view.grant;
    if(!g.allowed||g.issued>now||g.expires<=now)return "Unavailable";
    using namespace gaggia::lcd_preview;
    switch(readiness({displaySample(now,s.temperature,s.tempAge),false,false,g.demand.heat,displayedTemperature(s),target},tolerance)){
        case Readiness::Warming:return "Warming up";case Readiness::Ready:return "Ready";case Readiness::Cooling:return "Cooling";case Readiness::NotReady:return "Not ready";default:return "Unavailable";
    }
}
inline HmiPageWire homeWire(uint64_t now,const LiveTelemetry& s,float target,float tolerance,std::string_view name,
                            bool displayReadable,DisplayPrefsValues display,webbench::ClockReading reading,bool stopReadable,StopTargetValues stop,bool showSavedStops=true){
    HmiPageWire b;const bool prefs=displayReadable&&DisplayPreferenceJournal::valid(display);
    auto clock=prefs?deviceClockText(reading,display):std::array<char,10>{};b.text(HmiField::Clock,clock.data());b.text(HmiField::Status,homeStatus(now,s,target,tolerance));
    auto alias=control::displayAlias(name);b.text(HmiField::Profile,alias.data());
    const bool live=s.committed&&displayFresh(now,s);
    if(live&&displaySample(now,s.pressure,s.pressureAge))b.decimal(HmiField::Pressure,std::fmax(0.f,s.pressure.value)," bar");else b.text(HmiField::Pressure,"");
    if(live&&prefs&&displaySample(now,s.temperature,s.tempAge))b.decimal(HmiField::Temperature,display.fahrenheit?displayedTemperature(s)*1.8f+32:displayedTemperature(s),display.fahrenheit?" F":" C");else b.text(HmiField::Temperature,"");
    if(!showSavedStops)return b;
    if(stopReadable){b.integer(HmiField::WeightTarget,stop.weightG," g");b.integer(HmiField::VolumeTarget,stop.volumeMl," mL");b.integer(HmiField::TimeTarget,stop.seconds," s");}
    else{b.text(HmiField::WeightTarget,"");b.text(HmiField::VolumeTarget,"");b.text(HmiField::TimeTarget,"");}return b;
}
inline HmiPageWire localWire(const LocalProfilePage& p){
    HmiPageWire b;const bool valid=p.token&&p.count<=3&&p.offset<=p.total&&p.count<=p.total-p.offset&&p.offset%3==0&&p.total<=ProfileLibrary::CatalogCapacity;
    for(size_t i=0;i<3;++i){auto field=static_cast<HmiField>(size_t(HmiField::LocalRow0)+i);if(valid&&i<p.count){const auto& row=p.rows[i];size_t n=0;while(n<row.label.size()&&row.label[n])++n;b.text(field,{row.label.data(),n});}else b.text(field,"");}
    char page[24]{};if(valid&&p.total)std::snprintf(page,sizeof page,"%u / %u",unsigned(p.offset/3+1),unsigned((p.total+2)/3));b.text(HmiField::LocalPage,page);
    // Token as decimal text, preserving full uint32_t (Nextion numeric signed range is narrower).
    b.integer(HmiField::LocalToken,valid?p.token:0);return b;
}
inline HmiPageWire displayWire(bool readable,DisplayPrefsValues p){
    HmiPageWire b;constexpr const char* zones[]={"UTC","Pacific","Mountain","Central","Eastern","London","Paris","Tokyo","Sydney"};
    if(!readable||!DisplayPreferenceJournal::valid(p)){for(size_t i=size_t(HmiField::Zone);i<=size_t(HmiField::ReturnHome);++i)b.text(static_cast<HmiField>(i),"");b.text(HmiField::ShotTimer,"");return b;}
    b.text(HmiField::Zone,zones[p.zone]);b.text(HmiField::Format,p.hour12?"12-hour":"24-hour");b.integer(HmiField::Brightness,p.brightness,"%");
    if(p.sleepMinutes)b.integer(HmiField::Sleep,p.sleepMinutes," min");else b.text(HmiField::Sleep,"Off");b.text(HmiField::Units,p.fahrenheit?"F":"C");b.text(HmiField::ReturnHome,p.returnHome?"On":"Off");b.text(HmiField::ShotTimer,p.shotTimer?"On":"Off");return b;
}
inline HmiPageWire summaryWire(const TraceSummary* s){
    HmiPageWire b;bool complete=s&&s->id&&s->end!=ShotEnd::None&&s->end!=ShotEnd::Running;
    if(!complete){for(size_t i=size_t(HmiField::ShotTime);i<=size_t(HmiField::ShotEnd);++i)b.text(static_cast<HmiField>(i),"");return b;}
    if(s->elapsedUs/1000000<=UINT32_MAX)b.integer(HmiField::ShotTime,uint32_t(s->elapsedUs/1000000)," s");else b.text(HmiField::ShotTime,"");
    if(s->finalEstimateAvailable&&s->finalWater>=0){b.decimal(HmiField::ShotWater,s->finalWater," mL");b.decimal(HmiField::ShotWeight,s->finalWeight," g");}else{b.text(HmiField::ShotWater,"");b.text(HmiField::ShotWeight,"");}
    const char* end="Stopped";switch(s->end){case ShotEnd::ProfileComplete:end="Complete";break;case ShotEnd::SwitchReleased:end="Brew switch";break;case ShotEnd::Fault:end="Fault";break;default:break;}b.text(HmiField::ShotEnd,end);return b;
}
inline HmiPageWire extractionWire(uint64_t now,const LiveTelemetry& s,bool prefsReadable,DisplayPrefsValues prefs){
    HmiPageWire b;const bool valid=s.shotRunning&&s.shotId&&s.committed&&displayFresh(now,s);
    if(!valid){for(size_t i=size_t(HmiField::LiveTime);i<=size_t(HmiField::LivePhase);++i)b.text(static_cast<HmiField>(i),"");return b;}
    if(!prefsReadable||prefs.shotTimer)b.integer(HmiField::LiveTime,s.shotUs/1000000," s");else b.text(HmiField::LiveTime,"");
    if(displaySample(now,s.pressure,s.pressureAge))b.decimal(HmiField::LivePressure,s.pressure.value," bar");else b.text(HmiField::LivePressure,"");
    if(prefsReadable&&DisplayPreferenceJournal::valid(prefs)&&displaySample(now,s.temperature,s.tempAge))b.decimal(HmiField::LiveTemp,prefs.fahrenheit?displayedTemperature(s)*1.8f+32:displayedTemperature(s),prefs.fahrenheit?" F":" C");else b.text(HmiField::LiveTemp,"");
    if(s.shotAvailable&&s.shot.valid&&s.shot.flow>=0)b.decimal(HmiField::LiveFlow,s.shot.flow," mL/s");else b.text(HmiField::LiveFlow,"");
    if(s.shotAvailable&&s.shot.valid&&s.shot.weight>=0)b.decimal(HmiField::LiveYield,s.shot.weight," g est.");else b.text(HmiField::LiveYield,"");
    if(s.manual)b.text(HmiField::LivePhase,"Manual brew");else if(s.phase<Program::Capacity)b.integer(HmiField::LivePhase,uint64_t(s.phase)+1);else b.text(HmiField::LivePhase,"");return b;
}
inline HmiPageWire rinseWire(uint64_t now,const LiveTelemetry* live,bool prefsReadable,DisplayPrefsValues prefs){
    HmiPageWire b;const bool fresh=live&&live->committed&&displayFresh(now,*live);
    const bool fault=fresh&&(live->view.mode==MachineMode::Critical||live->view.mode==MachineMode::Recover);
    const auto state=fresh?live->view.rinse:RinseState::Disarmed;
    const char* status=!fresh?"Unavailable":fault?"Fault":state==RinseState::Active?"Flushing":state==RinseState::Prepared?"Use brew switch":state==RinseState::ReleaseRequired?"Release brew switch":"Rinse ended";
    b.text(HmiField::RinseStatus,status);
    if(fresh&&displaySample(now,live->pressure,live->pressureAge))b.decimal(HmiField::RinsePressure,live->pressure.value," bar");else b.text(HmiField::RinsePressure,"");
    if(fresh&&prefsReadable&&DisplayPreferenceJournal::valid(prefs)&&displaySample(now,live->temperature,live->tempAge))b.decimal(HmiField::RinseTemp,prefs.fahrenheit?live->temperature.value*1.8f+32:live->temperature.value,prefs.fahrenheit?" F":" C");else b.text(HmiField::RinseTemp,"");
    // HMI usability only: controller independently checks actual switches.
    b.command(fresh&&!fault&&(state==RinseState::Prepared||state==RinseState::Disarmed)?"tsw 1,1":"tsw 1,0");return b;
}
inline HmiPageWire stopEditWire(unsigned field,uint32_t value){
    HmiPageWire b;constexpr const char* labels[]={"Stop on weight","Stop on volume","Stop on time"};constexpr const char* suffix[]={" g"," mL"," s"};
    if(field>2||!value){b.text(HmiField::StopTitle,"");b.text(HmiField::StopDraft,"");return b;}
    b.text(HmiField::StopTitle,labels[field]);b.integer(HmiField::StopDraft,value,suffix[field]);return b;
}
inline HmiPageWire wifiWire(const webbench::ScanSession& scan,size_t offset,std::string_view statusOverride={}){
    HmiPageWire b;using S=webbench::ScanState;const auto state=scan.state();
    const bool valid=state==S::Ready&&offset%3==0&&(offset<scan.count()||(!offset&&!scan.count()));
    const char* status=state==S::Running?"Scanning":state==S::Failed?"Scan failed":state==S::Ready?(valid?(scan.count()?"":"No networks"):"Invalid page"):"";
    for(size_t i=0;i<3;++i){const auto* row=valid?scan.row(scan.token(),offset+i):nullptr;
        auto name=static_cast<HmiField>(size_t(HmiField::WifiRow0)+i),info=static_cast<HmiField>(size_t(HmiField::WifiInfo0)+i);
        if(!row){b.text(name,"");b.text(info,"");continue;}
        b.text(name,{row->label.data(),row->size});char signal[24]{};if(row->supported)std::snprintf(signal,sizeof signal,"%d dBm",int(row->rssi));else std::snprintf(signal,sizeof signal,"Unsupported");b.text(info,signal);
    }
    char page[24]{};if(valid&&scan.count())std::snprintf(page,sizeof page,"%u / %u",unsigned(offset/3+1),unsigned((scan.count()+2)/3));b.text(HmiField::WifiPage,page);
    b.integer(HmiField::WifiToken,valid?scan.token():0);b.text(HmiField::WifiState,statusOverride.empty()?std::string_view(status):statusOverride);return b;
}

}
