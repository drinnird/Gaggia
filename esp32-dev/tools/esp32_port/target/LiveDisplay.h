#pragma once
#include "LiveTelemetry.h"
#include "DisplayOutput.h"
#include <climits>
namespace gaggia::target {
// Nextion standard return frames (sendme -> 66 page FF FF FF). Read-only.
// Other packets, including touch/legacy custom messages, never issue commands.
class PageReports {
public:
    void byte(uint64_t now,uint8_t b){
        if(in_&&(now<last_||now-last_>100000)){in_=false;discard_=false;ff_=0;}
        last_=now;
        if(!in_){in_=true;kind_=b;pos_=0;ff_=0;discard_=false;
            switch(b){case 0x65:payload_=3;break;case 0x66:payload_=1;break;case 0x67:case 0x68:payload_=5;break;case 0x71:payload_=4;break;case 0x00:payload_=0;break;default:payload_=0;discard_=true;break;}return;}
        if(pos_<payload_){if(pos_==0)first_=b;++pos_;return;}
        if(b!=0xff){discard_=true;ff_=0;return;}
        if(++ff_!=3)return;
        if(!discard_&&kind_==0x66){page_=first_;seen_=now;known_=true;}
        // Standard ready/reset/sleep and unknown startup packet invalidate page.
        if(kind_==0x88||kind_==0x00||kind_==0x86||kind_==0x87)known_=false;
        in_=false;ff_=0;
    }
    void reset(){*this=PageReports{};}
    int page(uint64_t now)const{return known_&&now>=seen_&&now-seen_<=1500000?page_:-1;}
private:
    uint64_t last_=0,seen_=0;uint8_t kind_=0,first_=0,page_=0,pos_=0,payload_=0,ff_=0;bool known_=false,in_=false,discard_=false;
};
struct DisplayBatch {
    std::array<uint8_t,256> bytes{};size_t size=0;
    bool append(const char* s){const size_t n=std::strlen(s);if(n+3>bytes.size()-size)return false;std::memcpy(bytes.data()+size,s,n);size+=n;for(unsigned i=0;i<3;++i)bytes[size++]=0xff;return true;}
    bool number(const char* field,int value){char buf[64];int n=std::snprintf(buf,sizeof buf,"%s=%d",field,value);return n>0&&size_t(n)<sizeof buf&&append(buf);}
    void popup(const PopupFrame& p){if(p.size<=bytes.size()){std::memcpy(bytes.data(),p.bytes.data(),p.size);size=p.size;}}
};
inline int displayTenths(float value){return int(value*10.f);}
inline DisplayBatch liveBatch(uint64_t now,const LiveTelemetry& s,int page){
    DisplayBatch b;
    if(!displayFresh(now,s)||page<0)return b;
    const bool home=page==0,graph=page==9||page==4;
    // Legacy global variables; local fields only on known matching pages.
    // Temperature is the measured sensor value, NOT legacy synthetic brew
    // temperature projection. No calibration offset or water-temp claim here.
    if(displaySample(now,s.temperature,s.tempAge)&&s.temperature.value>=0&&s.temperature.value<=1000){
        const int tenth=displayTenths(displayedTemperature(s));b.number("currentTemp",tenth/10);if(home||graph)b.number("dE.val",tenth%10);
    }
    if((home||graph)&&displaySample(now,s.pressure,s.pressureAge)&&s.pressure.value<=1000)b.number("pressure.val",displayTenths(std::fmax(0.f,s.pressure.value)));
    b.number("targetState",(s.view.mode==MachineMode::Steam||s.view.mode==MachineMode::HotWater)?1:0);
    b.number("timerState",s.shotRunning?1:0);
    if(s.shotRunning||s.shotAvailable)b.number("activeBrewTime",int(std::min<uint64_t>(s.shotUs/1000000,INT_MAX)));
    if(graph){
        if(s.shotAvailable&&std::isfinite(s.shot.flow)&&s.shot.flow>=0&&s.shot.flow<=1000)b.number("flow.val",displayTenths(s.shot.flow));
        if(s.shotAvailable&&std::isfinite(s.shot.weight)&&s.shot.weight>=-999&&s.shot.weight<=9999){char w[40];const float g=std::fmax(-.9f,s.shot.weight);int n=std::snprintf(w,sizeof w,"weight.txt=\"%.1fg\"",double(g));if(n>0&&size_t(n)<sizeof w)b.append(w);}
        else b.append("weight.txt=\"--\""); // missing estimate is not a zero or previous-shot weight
    }
    return b;
}
// One UART writer, one bounded batch, no unbounded queue. A partially sent
// batch completes before another begins; entirely blocked batches are replaced.
// RX is bounded by caller. Page reports only influence telemetry presentation.
class LiveDisplay {
public:
    void byte(uint64_t now,uint8_t b){pages_.byte(now,b);}
    int page(uint64_t now)const{return pages_.page(now);}
    template<class Write> void step(uint64_t now,const LiveTelemetry* s,Write&& write){
        if(haveClock_&&now<last_){pages_.reset();havePopup_=haveQuery_=haveLive_=false;}
        haveClock_=true;last_=now;
        if(!offset_){pending_.size=0;kind_=Kind::None;
            const auto popup=s&&due(now,havePopup_,popupAt_,s->view.relief.countdown>0?900000:1150000)&&displayFresh(now,*s)?popupFrame(s->view):PopupFrame{};
            if(popup.size){pending_.popup(popup);kind_=Kind::Popup;}
            else if(due(now,haveQuery_,queryAt_,500000)){pending_.append("sendme");kind_=Kind::Query;}
            else if(s&&due(now,haveLive_,liveAt_,150000)){pending_=liveBatch(now,*s,pages_.page(now));kind_=Kind::Live;}
        }
        if(!pending_.size)return;
        const size_t n=pending_.size-offset_,sent=write(pending_.bytes.data()+offset_,n);
        if(sent>n)return;
        offset_+=sent;
        if(offset_==pending_.size){
            if(kind_==Kind::Popup){havePopup_=true;popupAt_=now;}
            if(kind_==Kind::Query){haveQuery_=true;queryAt_=now;}
            if(kind_==Kind::Live){haveLive_=true;liveAt_=now;}
            pending_.size=0;offset_=0;kind_=Kind::None;
        }
    }
private:
    enum class Kind {None,Popup,Query,Live};
    static bool due(uint64_t now,bool have,uint64_t last,uint64_t period){return !have||(now>=last&&now-last>=period);}
    PageReports pages_;DisplayBatch pending_{};size_t offset_=0;Kind kind_=Kind::None;
    uint64_t last_=0,popupAt_=0,queryAt_=0,liveAt_=0;bool haveClock_=false,havePopup_=false,haveQuery_=false,haveLive_=false;
};
}
