#pragma once
// Single radio owner; no SDK, credentials, physical I/O, or display authority.
#include "../../host/lcd_preview/WifiScanCatalog.h"
namespace gaggia::webbench {
using lcd_preview::ScanInput;
using lcd_preview::ScanRow;
using lcd_preview::WifiScanCatalog;
enum class ScanState { Empty, Running, Ready, Failed };
class ScanSession {
public:
    static constexpr uint64_t TimeoutUs=30000000;
    bool begin(uint64_t now){
        if(state_==ScanState::Running||token_==UINT64_MAX||now>UINT64_MAX-TimeoutUs)return false;
        if(!catalog_.begin(++token_))return false;
        start_=now;state_=ScanState::Running;return true;
    }
    bool expired(uint64_t now)const{return state_==ScanState::Running&&(now<start_||now-start_>=TimeoutUs);}
    bool publish(uint64_t token,const ScanInput* rows,size_t count){
        if(state_!=ScanState::Running||token!=token_||!catalog_.publish(token,rows,count))return false;
        state_=ScanState::Ready;return true;
    }
    void fail(){catalog_.invalidate();state_=ScanState::Failed;}
    void clear(){catalog_.invalidate();state_=ScanState::Empty;}
    ScanState state()const{return state_;}
    uint64_t token()const{return token_;}
    size_t count()const{return catalog_.count();}
    const ScanRow* row(uint64_t token,size_t index)const{return catalog_.row(token,index);}
private:
    WifiScanCatalog catalog_{};uint64_t token_=0,start_=0;ScanState state_=ScanState::Empty;
};
inline bool unsignedDecimal(std::string_view s,uint64_t& out){
    if(s.empty()||s.size()>20)return false;
    uint64_t n=0;for(char c:s){if(c<'0'||c>'9'||n>(UINT64_MAX-unsigned(c-'0'))/10)return false;n=n*10+unsigned(c-'0');}out=n;return true;
}
struct ScanSelection {uint64_t token=0;size_t index=0;std::string_view passwordHex;};
// Token and row are bounded; password decoding/validation belongs to radio owner.
inline bool scanSelection(std::string_view line,ScanSelection& out){
    auto a=line.find(' ');if(a==line.npos)return false;auto b=line.find(' ',a+1);if(b==line.npos)return false;
    uint64_t token=0,index=0;auto pass=line.substr(b+1);
    if(!unsignedDecimal(line.substr(0,a),token)||!token||!unsignedDecimal(line.substr(a+1,b-a-1),index)||index>=WifiScanCatalog::capacity||pass.size()<16||pass.size()>126||pass.size()%2)return false;
    for(char c:pass)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    out={token,size_t(index),pass};return true;
}
}
