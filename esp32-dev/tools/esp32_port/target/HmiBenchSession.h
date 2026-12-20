#pragma once
// Isolated service-owner bench protocol. Context is supplied by the bench
// transport, not inferred from an untagged physical panel event. No arming.
#include "HmiPageWire.h"
#include "StopPreferenceService.h"
namespace gaggia::target {
enum class BenchTouchResult:uint8_t {Ignored,Adjusted,Closed,Saved,Submitted,Rejected};
struct BenchTouchReply {BenchTouchResult result=BenchTouchResult::Ignored;uint32_t value=0;};
class HmiBenchSession {
public:
    static constexpr uint64_t Lifetime=30000000,PressLifetime=2000000;
    void close(){context_=0;pressed_=false;page_=0;}
    uint32_t context()const{return context_;}
    uint32_t draft()const{return draft_;}
    StopPreferenceEdit::Field field()const{return field_;}
    bool stopOpen()const{return context_&&page_==22;}
    bool openLocal(uint64_t now,const LocalProfilePage& p){close();if(!p.token||!p.count||p.count>3||!begin(now,21))return false;token_=p.token;rows_=p.count;return true;}
    template<class Service> bool openStop(uint64_t now,StopPreferenceEdit::Field f,const Service& s,StopPreferenceLimits l){
        close();if(!s.readable()||!StopTargetJournal::valid(s.value(),l)||f>StopPreferenceEdit::Time||!begin(now,22))return false;
        field_=f;revision_=s.revision();auto v=s.value();draft_=f==StopPreferenceEdit::Weight?v.weightG:f==StopPreferenceEdit::Volume?v.volumeMl:v.seconds;max_=f==StopPreferenceEdit::Weight?l.weightG:f==StopPreferenceEdit::Volume?l.volumeMl:l.seconds;return true;
    }
    template<class Service> BenchTouchReply touch(uint64_t now,uint32_t context,uint8_t page,uint8_t component,uint8_t edge,bool allowed,HmiLocalCatalog& catalog,ProfileApi& api,Service& prefs,const MaintenanceStoragePermit& permit){
        if(!allowed||now<last_||!context_||now-opened_>=Lifetime){close();return {BenchTouchResult::Rejected};}last_=now;
        if(context!=context_||page!=page_||edge>1){pressed_=false;return {BenchTouchResult::Rejected};}
        const bool valid=page==21?(component>=5&&component<5+rows_):component>=1&&component<=6;
        if(!valid){pressed_=false;return {BenchTouchResult::Rejected};}
        if(edge==1){pressed_=true;component_=component;pressAt_=now;return {};}
        bool match=pressed_&&component==component_&&now-pressAt_<=PressLifetime;pressed_=false;if(!match)return {BenchTouchResult::Rejected};
        if(page==21){uint32_t ticket=0;auto r=catalog.select(api,token_,component-5,ticket);close();return {r==ProfileResult::Ok?BenchTouchResult::Submitted:BenchTouchResult::Rejected,r==ProfileResult::Ok?ticket:uint32_t(r)};}
        if(component==5){close();return {BenchTouchResult::Closed};} // discard draft; never arm
        if(component==6){auto r=prefs.edit({revision_,draft_,field_},permit);close();return {r==JournalResult::Ok||r==JournalResult::Unchanged?BenchTouchResult::Saved:BenchTouchResult::Rejected,uint32_t(r)};}
        int delta=component==1?-5:component==2?-1:component==3?1:5;
        int64_t next=int64_t(draft_)+delta;draft_=uint32_t(std::max<int64_t>(1,std::min<int64_t>(max_,next)));return {BenchTouchResult::Adjusted,draft_};
    }
private:
    bool begin(uint64_t now,uint8_t page){if(serial_==UINT32_MAX||now<last_)return false;opened_=last_=now;page_=page;context_=++serial_;return true;}
    uint64_t opened_=0,last_=0,pressAt_=0;uint32_t serial_=0,context_=0,token_=0,revision_=0,draft_=0,max_=0;size_t rows_=0;uint8_t page_=0,component_=0;bool pressed_=false;StopPreferenceEdit::Field field_=StopPreferenceEdit::Weight;
};
struct BenchTouchInput {uint32_t context=0;uint8_t page=0,component=0,edge=0;};
inline bool parseBenchTouch(std::string_view s,BenchTouchInput& out){out={};uint32_t v[4]{};for(size_t i=0;i<4;++i){auto p=s.find(' ');if((i==3)!=(p==s.npos)||!decimalPreference(s.substr(0,p),v[i]))return false;if(i<3)s.remove_prefix(p+1);}if(!v[0]||v[1]>255||v[2]>255||v[3]>1)return false;out={v[0],uint8_t(v[1]),uint8_t(v[2]),uint8_t(v[3])};return true;}
}
