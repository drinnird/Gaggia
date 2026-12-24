#pragma once
// Host-only provisioning contract. No radio, UART, machine, or storage access.
// A future single-owner network service must independently enforce idle/switch
// eligibility, copy accepted credential bytes before returning, scrub its buffers,
// and report success only after association + DHCP + verified storage commit.
#include <cstdint>
#include <string_view>
namespace gaggia::lcd_preview {
enum class WifiAction { Scan, Join, Forget };
enum class WifiState { Idle, Busy, Draining, Succeeded, Failed };
inline bool validWifiSsid(std::string_view ssid) {
    if(ssid.empty() || ssid.size()>32)return false;
    for(unsigned char c:ssid)if(c<32 || c==127)return false;
    return true;
}
inline bool validWifiCredentials(std::string_view ssid, std::string_view pass) {
    if(!validWifiSsid(ssid) || pass.size()<8 || pass.size()>63)return false;
    for(unsigned char c:pass)if(c<32 || c>126)return false;
    return true;
}
class WifiProvisioningGate {
public:
    // Adapter queue must be bounded and nonblocking. No credentials retained here.
    template<class Submit>
    bool begin(WifiAction action, bool idleAndSwitchOff, uint64_t now,
               std::string_view ssid, std::string_view pass, Submit submit) {
        if(!idleAndSwitchOff || busy() || generation_==UINT64_MAX)return false;
        const uint64_t budget=action==WifiAction::Forget?5000:30000;
        if(now>UINT64_MAX-budget)return false;
        if(action==WifiAction::Join ? !validWifiCredentials(ssid,pass) : (!ssid.empty()||!pass.empty()))return false;
        ++generation_; // Never reuse a token, including rejected submissions.
        if(!submit(generation_,action,ssid,pass)){state_=WifiState::Failed;return false;}
        action_=action; started_=now; deadline_=now+budget; state_=WifiState::Busy; return true;
    }
    // A timed-out operation must be drained by the worker before another starts.
    // A late success must not be presented as a current successful connection.
    template<class Cancel>
    void tick(uint64_t now, Cancel cancel) {
        if(state_==WifiState::Busy && (now<started_||now>=deadline_)) {
            state_=WifiState::Draining;cancel(generation_);
        }
    }
    template<class Cancel>
    bool cancelScan(Cancel cancel) {
        if(state_!=WifiState::Busy||action_!=WifiAction::Scan)return false;
        state_=WifiState::Draining;cancel(generation_);return true;
    }
    // Worker confirms it has quiesced, not just that cancellation was requested.
    bool complete(uint64_t token,bool success) {
        if(token!=generation_||!busy())return false;
        state_=state_==WifiState::Busy&&success?WifiState::Succeeded:WifiState::Failed;return true;
    }
    bool busy()const{return state_==WifiState::Busy||state_==WifiState::Draining;}
    WifiState state()const{return state_;}
    uint64_t token()const{return generation_;}
private:
    WifiState state_=WifiState::Idle; WifiAction action_=WifiAction::Scan;
    uint64_t generation_=0,started_=0,deadline_=0;
};
}
