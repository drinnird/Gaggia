#pragma once
// Service-side decoder for the preserved HMI's printh 23 02 50 <page>
// and 23 02 54 <trigger> messages, plus fixed-length Nextion returns.
// No action authority, no allocation, no control task access.
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include "HmiMainProfile.h"
namespace gaggia::target {
enum class HmiKind:uint8_t {None,Page,Trigger,Number,Reset,Error};
struct HmiEvent {HmiKind kind=HmiKind::None;uint32_t value=0;};
class LegacyHmiInput {
public:
    HmiEvent byte(uint64_t now,uint8_t b){
        if(active_&&(now<last_||now-last_>100000))clear();
        last_=now;
        if(!active_){active_=true;head_=b;pos_=ff_=0;discard_=false;
            switch(b){case 0x23:count_=3;break;case 0x66:count_=1;break;case 0x71:count_=4;break;case 0x65:count_=3;break;case 0x67:case 0x68:count_=5;break;case 0x00:case 0x01:case 0x02:case 0x03:case 0x04:case 0x05:case 0x11:case 0x12:case 0x1a:case 0x1b:case 0x1c:case 0x1d:case 0x1e:case 0x1f:case 0x20:case 0x24:case 0x86:case 0x87:case 0x88:count_=0;break;default:count_=0;discard_=true;break;}return {};}
        if(pos_<count_){payload_[pos_++]=b;
            if(head_==0x23&&pos_==count_){HmiEvent e{};if(payload_[0]==2){if(payload_[1]==0x50)e={HmiKind::Page,payload_[2]};else if(payload_[1]==0x54)e={HmiKind::Trigger,payload_[2]};}clear();return e;}return {};}
        if(b!=0xff){discard_=true;ff_=0;return {};}
        if(++ff_!=3)return {};
        HmiEvent e{};
        if(!discard_){if(head_==0x66)e={HmiKind::Page,payload_[0]};else if(head_==0x71){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(payload_[i])<<(8*i);e={HmiKind::Number,v};}else if(head_==0x88||head_==0x86||head_==0x87)e={HmiKind::Reset,head_};else if(head_!=0x01&&head_!=0x65&&head_!=0x67&&head_!=0x68)e={HmiKind::Error,head_};}
        clear();return e;
    }
private:
    void clear(){active_=false;discard_=false;pos_=ff_=count_=0;}
    std::array<uint8_t,5> payload_{};uint64_t last_=0;uint8_t head_=0,pos_=0,ff_=0,count_=0;bool active_=false,discard_=false;
};
enum class HmiAction:uint8_t {SelectFavorite,ProfileTemperature,ReadMain,EditMain,ReadTemperature,ReadPhase,EditPhase,SaveStatus};
struct FavoriteIntent {uint32_t generation=0,slot=0;uint64_t created=0;HmiAction action=HmiAction::SelectFavorite;uint16_t deciC=0;HmiMainFields main{};uint32_t context=0;HmiPhaseFields phase{};int page=-1;};
// All preserved trigger IDs receive an explicit disposition. Exact legacy
// phase projections and read-only save status are supported; no flash writes,
// scale or reset authority is granted.
// Never interpret a missing backend as a successful save or actuation.
enum class HmiTriggerRoute:uint8_t {Ignore,Select,Temperature,ReadMain,EditMain,ReadPhase,EditPhase,SaveStatus,Unsupported};
inline HmiTriggerRoute hmiTriggerRoute(uint32_t trigger,int page){
    if(trigger==8&&page>=0&&page<=15)return HmiTriggerRoute::SaveStatus;
    if(trigger==7&&page==0)return HmiTriggerRoute::Select;
    if(trigger==1&&page==7)return HmiTriggerRoute::Temperature;
    if(trigger==1&&page==3)return HmiTriggerRoute::EditMain;
    if(trigger==6&&page==3)return HmiTriggerRoute::ReadMain;
    if(trigger==1&&hmiPhaseFieldCount(page))return HmiTriggerRoute::EditPhase;
    if(trigger==6&&(page==1||page==12))return HmiTriggerRoute::ReadPhase;
    switch(trigger){case 1:case 2:case 3:case 4:case 6:case 7:case 8:case 9:case 10:return HmiTriggerRoute::Unsupported;default:return HmiTriggerRoute::Ignore;}
}
// Defense in depth: the query itself enforces the action/page contract,
// even when a caller bypasses the legacy trigger router. Unknown enum values
// are not permitted to start a numeric exchange.
inline bool hmiQueryPage(HmiAction action,int page){
    switch(action){
    case HmiAction::SelectFavorite:return page==0;
    case HmiAction::ReadMain:case HmiAction::EditMain:return page==3;
    case HmiAction::ProfileTemperature:case HmiAction::ReadTemperature:return page==7;
    case HmiAction::ReadPhase:case HmiAction::EditPhase:return hmiPhaseFieldCount(page)!=0;
    default:return false;
    }
}
// One outstanding numeric query. Never infer a slot from trigger alone.
// A timeout or malformed reply disarms numeric requests until a fresh
// display startup is observed, preventing a late response from selecting
// a different recipe. Service must validate the captured catalog generation.
class HmiFavoriteQuery {
public:
    static constexpr uint64_t Timeout=250000,MaxPageAge=1500000;
    bool trigger(uint64_t now,uint32_t generation,int page,uint64_t pageAt,HmiAction action=HmiAction::SelectFavorite){
        if(state_!=State::Idle||!hmiQueryPage(action,page)||generation==UINT32_MAX||now<pageAt||now-pageAt>MaxPageAge)return false;
        generation_=generation;page_=page;start_=now;offset_=0;action_=action;temperature_=false;slot_=0;mainIndex_=-1;main_={};phase_={};state_=State::Sending;return true;
    }
    template<class Write> bool send(uint64_t now,Write&& write){
        if(state_!=State::Sending)return false;
        if(now<start_||now-start_>Timeout)invalid_=true;
        if(invalid_&&!offset_){state_=State::Disarmed;return false;}
        static constexpr uint8_t favorite[]={'g','e','t',' ','p','I','d',255,255,255};
        static constexpr uint8_t temp[]={'g','e','t',' ','s','T','.','s','e','t','P','o','i','n','t','.','v','a','l',255,255,255};
        const uint8_t* bytes=temperature_?temp:favorite;size_t size=temperature_?sizeof temp:sizeof favorite;
        std::array<uint8_t,48> command{};
        if(mainIndex_>=0){const int len=std::snprintf(reinterpret_cast<char*>(command.data()),command.size(),"get %s",action_==HmiAction::EditPhase?hmiPhaseField(page_,size_t(mainIndex_)):HmiMainNames[mainIndex_]);if(len<=0||size_t(len)+3>command.size()){invalidate();return false;}size=size_t(len)+3;command[size-3]=command[size-2]=command[size-1]=255;bytes=command.data();}
        const size_t n=size-offset_,sent=write(bytes+offset_,n);if(sent>n){invalid_=true;return false;}
        offset_+=sent;if(offset_==size){state_=invalid_?State::Disarmed:State::Waiting;start_=now;}return true;
    }
    void tick(uint64_t now){if(state_==State::Waiting&&(now<start_||now-start_>Timeout))state_=State::Disarmed;}
    void reset(){state_=State::Idle;offset_=0;invalid_=false;}
    void invalidate(){if(state_==State::Sending)invalid_=true;else if(state_==State::Waiting)state_=State::Disarmed;}
    bool number(uint64_t now,uint32_t number,FavoriteIntent& intent){
        tick(now);if(state_!=State::Waiting)return false;
        if(mainIndex_>=0){
            if(action_==HmiAction::EditPhase)phase_.value[size_t(mainIndex_)]=number;else main_.value[size_t(mainIndex_)]=number;
            if(++mainIndex_==int(action_==HmiAction::EditPhase?hmiPhaseFieldCount(page_):7)){intent={generation_,slot_,now,action_,0,main_};intent.phase=phase_;intent.page=page_;state_=State::Idle;return true;}
            offset_=0;start_=now;state_=State::Sending;return false;
        }
        if(temperature_){
            if(number<85||number>98){state_=State::Disarmed;return false;}
            intent={generation_,slot_,now,action_,uint16_t(number*10)};intent.page=page_;state_=State::Idle;return true;
        }
        if(number<1||number>5){state_=State::Disarmed;return false;}
        if(action_==HmiAction::ProfileTemperature){slot_=number-1;temperature_=true;offset_=0;start_=now;state_=State::Sending;return false;}
        if(action_==HmiAction::EditMain||action_==HmiAction::EditPhase){slot_=number-1;mainIndex_=0;offset_=0;start_=now;state_=State::Sending;return false;}
        intent={generation_,number-1,now,action_};intent.page=page_;state_=State::Idle;return true;
    }
    bool sending()const{return state_==State::Sending;}
    bool outstanding()const{return state_==State::Sending||state_==State::Waiting;}
    void generationChanged(uint32_t generation){if(outstanding()&&generation!=generation_)invalidate();}
    void pageChanged(int page){if(outstanding()&&page!=page_)invalidate();}
private:
    enum class State:uint8_t{Idle,Sending,Waiting,Disarmed};State state_=State::Idle;
    uint64_t start_=0;uint32_t generation_=0;size_t offset_=0;int page_=-1;bool invalid_=false,temperature_=false;HmiAction action_=HmiAction::SelectFavorite;uint32_t slot_=0;int mainIndex_=-1;HmiMainFields main_{};HmiPhaseFields phase_{};
};
}
