#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <string_view>
namespace gaggia::control {
// Startup pattern observed in legacy lcdInit. Bounded processing, no serial
// access, no authority to start machine. Not a general EasyNextion parser.
enum class DisplayStatus { Waiting, SeenStartup, TimedOut };
class DisplayStartup {
public:
    bool begin(uint64_t now,uint64_t timeout){matched_=0;last_=now; status_=DisplayStatus::TimedOut;if(!timeout||now>UINT64_MAX-timeout)return false;end_=now+timeout;status_=DisplayStatus::Waiting;return true;}
    void tick(uint64_t now){if(status_==DisplayStatus::Waiting&&(now<last_||now>=end_))status_=DisplayStatus::TimedOut;last_=now;}
    void byte(uint64_t now,uint8_t b){tick(now);if(status_!=DisplayStatus::Waiting)return;constexpr uint8_t pattern[]={0x88,0xff,0xff,0xff};if(b==pattern[matched_])++matched_;else matched_=b==0x88?1:0;if(matched_==4)status_=DisplayStatus::SeenStartup;}
    DisplayStatus status()const{return status_;}
private: DisplayStatus status_=DisplayStatus::TimedOut;unsigned matched_=0;uint64_t end_=0,last_=0;
};
// A restricted display alias, not a command or file path. Native profile names
// remain unchanged in storage. Fixed trusted component IDs and frame encoding
// must be provided by the actual Nextion adapter, never by imported data.
inline std::array<char,33> displayAlias(std::string_view source){
    std::array<char,33> out{}; const auto n=source.size()<32?source.size():32;
    for(size_t i=0;i<n;++i){unsigned char c=source[i];bool safe=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='-'||c=='_'||c=='.';out[i]=safe?static_cast<char>(c):'_';}
    return out;
}
}
