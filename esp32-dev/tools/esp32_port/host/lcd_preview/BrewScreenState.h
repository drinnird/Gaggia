#pragma once
// UI state contract only. No actuator, profile engine, UART or persistent writes.
#include <cstdint>
#include <cmath>
namespace gaggia::lcd_preview {
enum class Readiness {Unavailable, Warming, Ready, Cooling, NotReady, Fault, ResetSwitch};
struct BoilerStatus {bool fresh=false, fault=false, resetSwitch=false, heaterRequested=false;float temperature=0,target=0;};
inline Readiness readiness(const BoilerStatus& b,float tolerance){
    if(b.fault)return Readiness::Fault;
    if(b.resetSwitch)return Readiness::ResetSwitch;
    if(!b.fresh||!std::isfinite(b.temperature)||!std::isfinite(b.target)||!std::isfinite(tolerance)||tolerance<0)return Readiness::Unavailable;
    if(b.heaterRequested)return b.temperature<b.target?Readiness::Warming:Readiness::NotReady;
    if(b.temperature<b.target-tolerance)return Readiness::NotReady;
    if(b.temperature>b.target+tolerance)return Readiness::Cooling;
    return Readiness::Ready;
}
enum class StopOn {None, Weight, Volume, Time};
enum class BrewChoice {Profile, ManualPressure, ManualFlow};
enum class Screen {Home, StopEdit, Live, Summary, Rinse, RinseActive, ResetRequired, Fault};
struct StopTargets {uint32_t weightG=40, volumeMl=60, seconds=30;};
struct StopLimits {uint32_t weightMax=0, volumeMax=0, secondsMax=0;};
struct ShotChoice {BrewChoice brew=BrewChoice::Profile;StopOn stop=StopOn::None;uint32_t target=0;float manualTarget=0;};
// Called with reviewed limits from the future controller; no implied machine limits.
class BrewScreenState {
public:
    explicit BrewScreenState(StopLimits limits,StopTargets saved={}):limits_(limits),saved_(saved){}
    Screen screen()const{return screen_;} StopOn armed()const{return armed_;} StopTargets saved()const{return saved_;}
    uint32_t draft()const{return draft_;} ShotChoice shot()const{return shot_;}
    uint64_t retainedShot()const{return retainedShot_;}
    bool edit(StopOn mode,bool idleSwitchOff){if(screen_!=Screen::Home||!idleSwitchOff||!limit(mode))return false;editing_=mode;draft_=value(mode);screen_=Screen::StopEdit;return true;}
    bool adjust(uint32_t n){if(screen_!=Screen::StopEdit||!n||n>limit(editing_))return false;draft_=n;return true;}
    // Storage result is supplied by the future owner. No save timer, no automatic commit.
    template<class Save> bool done(bool idleSwitchOff,bool scaleReady,Save save){
        if(screen_!=Screen::StopEdit||!idleSwitchOff||!draft_||draft_>limit(editing_))return false;
        auto candidate=saved_;if(editing_==StopOn::Weight)candidate.weightG=draft_;else if(editing_==StopOn::Volume)candidate.volumeMl=draft_;else if(editing_==StopOn::Time)candidate.seconds=draft_;else return false;
        if(!save(candidate))return false;
        saved_=candidate;armed_=editing_==StopOn::Weight&&!scaleReady?StopOn::None:editing_;screen_=Screen::Home;editing_=StopOn::None;return true;
    }
    bool off(bool idleSwitchOff){if(screen_!=Screen::StopEdit||!idleSwitchOff)return false;editing_=armed_=StopOn::None;screen_=Screen::Home;return true;}
    bool select(BrewChoice choice,float target,float reviewedMax,bool idleSwitchOff){
        if(screen_!=Screen::Home||!idleSwitchOff)return false;
        if(choice!=BrewChoice::Profile&&choice!=BrewChoice::ManualPressure&&choice!=BrewChoice::ManualFlow)return false;
        if(choice!=BrewChoice::Profile&&(!std::isfinite(target)||!std::isfinite(reviewedMax)||target<=0||target>reviewedMax))return false;
        choice_=choice;manual_=choice==BrewChoice::Profile?0:target;return true;
    }
    // Read-only UI notifications from controller, never start/stop requests.
    bool observedShotStart(uint64_t id,bool scaleReady){
        if((screen_!=Screen::Home&&screen_!=Screen::StopEdit)||!id||id<=retainedShot_)return false;
        // Actual start notification must still show live if a scale disappeared.
        // This is UI projection only; runtime must independently report its latched policy.
        if(armed_==StopOn::Weight&&!scaleReady)armed_=StopOn::None;
        shot_={choice_,armed_,value(armed_),manual_};retainedShot_=id;screen_=Screen::Live;armed_=editing_=StopOn::None;return true;
    }
    bool observedShotEnd(uint64_t id,bool switchOff){if(screen_!=Screen::Live||id!=retainedShot_)return false;screen_=switchOff?Screen::Summary:Screen::ResetRequired;return true;}
    bool observedRelease(){if(screen_!=Screen::ResetRequired)return false;screen_=Screen::Summary;return true;}
    bool prepareRinse(bool idleSwitchOff){if(screen_!=Screen::Summary||!idleSwitchOff)return false;screen_=Screen::Rinse;return true;}
    bool observedRinseStart(){if(screen_!=Screen::Rinse)return false;screen_=Screen::RinseActive;return true;}
    bool observedRinseEnd(){if(screen_!=Screen::RinseActive)return false;screen_=Screen::Rinse;return true;}
    bool home(bool idleSwitchOff){if(!idleSwitchOff||(screen_!=Screen::Summary&&screen_!=Screen::Rinse))return false;screen_=Screen::Home;return true;}
    void fault(){armed_=editing_=StopOn::None;screen_=Screen::Fault;}
private:
    uint32_t limit(StopOn m)const{switch(m){case StopOn::Weight:return limits_.weightMax;case StopOn::Volume:return limits_.volumeMax;case StopOn::Time:return limits_.secondsMax;default:return 0;}}
    uint32_t value(StopOn m)const{switch(m){case StopOn::Weight:return saved_.weightG;case StopOn::Volume:return saved_.volumeMl;case StopOn::Time:return saved_.seconds;default:return 0;}}
    StopLimits limits_;StopTargets saved_;Screen screen_=Screen::Home;StopOn editing_=StopOn::None,armed_=StopOn::None;uint32_t draft_=0;BrewChoice choice_=BrewChoice::Profile;float manual_=0;ShotChoice shot_{};uint64_t retainedShot_=0;
};
}
