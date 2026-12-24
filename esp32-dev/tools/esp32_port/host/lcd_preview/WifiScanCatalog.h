#pragma once
// Host-only bridge from a bounded radio scan snapshot to LCD selection IDs.
// Frequency is explicit: channel numbers alone do not identify a radio band.
// Regional/channel legality and actual association band/security must still be
// enforced by the future radio adapter; this is not a radio implementation.
#include "WifiProvisioningGate.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace gaggia::lcd_preview {
inline bool is24GHz(uint16_t mhz) {
    return mhz==2484 || (mhz>=2412 && mhz<=2472 && (mhz-2412)%5==0);
}
enum class ScanAuth { Wpa2Psk, MixedWpaWpa2Psk, Unsupported };
struct ScanInput { std::string_view ssid; uint16_t mhz; int16_t rssi; ScanAuth auth; };
struct ScanRow {
    std::array<char,33> ssid{}, label{};
    uint8_t size=0; uint16_t mhz=0; int16_t rssi=0; bool supported=false;
    std::string_view exactName() const {return {ssid.data(),size};}
};
class WifiScanCatalog {
public:
    static constexpr size_t capacity=20, maxInput=40;
    // Invalidate all previously displayed row IDs immediately on a new scan.
    bool begin(uint64_t token) {
        if(token==0||token<=token_)return false;
        token_=token; count_=0; ready_=false; accepting_=true; rows_={}; return true;
    }
    bool publish(uint64_t token,const ScanInput* data,size_t n) {
        if(token!=token_||token==0||!accepting_||ready_||n>maxInput||(!data&&n))return false;
        for(size_t i=0;i<n&&count_<capacity;++i){
            const auto& a=data[i];
            if(!is24GHz(a.mhz)||!validWifiSsid(a.ssid))continue;
            auto& row=rows_[count_++];row.size=static_cast<uint8_t>(a.ssid.size());
            row.mhz=a.mhz;row.rssi=a.rssi;
            row.supported=a.auth==ScanAuth::Wpa2Psk||a.auth==ScanAuth::MixedWpaWpa2Psk;
            for(size_t j=0;j<a.ssid.size();++j){
                unsigned char c=a.ssid[j];row.ssid[j]=static_cast<char>(c);
                // Conservative display alias, never use raw bytes in HMI commands.
                bool safe=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='-'||c=='_'||c=='.';
                row.label[j]=safe?static_cast<char>(c):'?';
            }
        }
        ready_=true;accepting_=false;return true;
    }
    void invalidate(){accepting_=false;ready_=false;count_=0;rows_={};}
    size_t count()const{return ready_?count_:0;}
    const ScanRow* row(uint64_t token,size_t index)const{
        return ready_&&token==token_&&index<count_?&rows_[index]:nullptr;
    }
    // Credentials are not stored here. Selection uses the exact SSID, never
    // the display alias. The future adapter must independently verify the
    // observed association frequency and security before saving credentials.
    template<class Submit>
    bool join(WifiProvisioningGate& gate,uint64_t scanToken,size_t index,
              bool idleAndSwitchOff,uint64_t now,std::string_view password,Submit submit)const{
        const auto* r=row(scanToken,index);
        return r&&r->supported&&gate.begin(WifiAction::Join,idleAndSwitchOff,now,r->exactName(),password,submit);
    }
private:
    uint64_t token_=0; size_t count_=0; bool ready_=false, accepting_=false;
    std::array<ScanRow,capacity> rows_{};
};
}
