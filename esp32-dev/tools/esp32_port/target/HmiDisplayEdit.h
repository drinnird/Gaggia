#pragma once
// Explicit local bench context, service-owned draft. No implicit save or panel
// control. The existing display preference journal is the only durable owner.
#include "HmiBenchSession.h"
#include "DisplayPreferenceService.h"
namespace gaggia::target {
class HmiDisplayEdit {
public:
    void close(){context_=0;pressed_=false;}
    uint32_t context()const{return context_;} DisplayPrefsValues draft()const{return draft_;}
    template<class S> bool open(uint64_t now,const S& s){close();if(now<last_||next_==UINT32_MAX||!s.readable()||!DisplayPreferenceJournal::valid(s.value()))return false;
        context_=++next_;revision_=s.revision();draft_=s.value();opened_=last_=now;return true;}
    template<class S> bool refreshIfChanged(uint64_t now,const S& s){return context_&&s.revision()!=revision_&&open(now,s);}
    template<class S> BenchTouchReply touch(uint64_t now,const BenchTouchInput& in,bool admitted,S& s,const MaintenanceStoragePermit& permit,bool deferred=false){
        using R=BenchTouchResult;
        if(!admitted||!context_||now<last_||now-opened_>=HmiBenchSession::Lifetime){close();return {R::Rejected};}last_=now;
        if(in.context!=context_||in.page!=26||in.component<1||(in.component>8&&in.component!=12)||in.edge>1){pressed_=false;return {R::Rejected};}
        if(in.edge){pressed_=true;component_=in.component;pressAt_=now;return {};}
        bool paired=pressed_&&component_==in.component&&now-pressAt_<=HmiBenchSession::PressLifetime;pressed_=false;if(!paired)return {R::Rejected};
        switch(in.component){case 1:draft_.zone=(draft_.zone+1)%9;break;case 2:draft_.hour12^=1;break;case 3:draft_.brightness=draft_.brightness==100?10:std::min(100u,draft_.brightness+10);break;
        case 4:draft_.sleepMinutes=draft_.sleepMinutes==60?0:std::min(60u,draft_.sleepMinutes+5);break;case 5:draft_.fahrenheit^=1;break;case 6:draft_.returnHome^=1;break;
        case 12:draft_.shotTimer^=1;break;
        case 7:close();return {R::Closed};case 8:{auto r=deferred?s.stage({revision_,draft_}):s.edit({revision_,draft_},permit);close();return {deferred&&r==JournalResult::Ok?R::Submitted:r==JournalResult::Ok||r==JournalResult::Unchanged?R::Saved:R::Rejected,uint32_t(r)};}default:return {R::Rejected};}
        return {R::Adjusted};
    }
private:
    DisplayPrefsValues draft_{};uint32_t next_=0,context_=0,revision_=0;uint64_t opened_=0,last_=0,pressAt_=0;uint8_t component_=0;bool pressed_=false;
};
}
