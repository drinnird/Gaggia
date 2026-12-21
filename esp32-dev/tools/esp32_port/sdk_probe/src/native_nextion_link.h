#pragma once
// Physical Nextion UART/service bridge. Single UART producer and single API
// owner. Never start a shot or authorize physical outputs from panel input.
#include "../../target/HmiSelectionBridge.h"
#include "../../target/HmiPageWire.h"
namespace gaggia::target {
struct NativePanelRequest {
    uint64_t at=0;uint32_t context=0;uint8_t page=0,component=0;
    uint32_t manualMode=0,target=0,restriction=0;
};
struct NativePanelReply {uint32_t context=0;uint8_t page=0;HmiPageWire wire{};};
HmiSlot<NativePanelRequest>& nativePanelRequests();
HmiSlot<NativePanelReply>& nativePanelReplies();
// Single service producer, single controller consumer. No output demand in
// this channel; a request is only prepare or leave for a completed shot.
struct RinsePanelRequest {uint64_t at=0,shot=0;uint32_t ticket=0;bool home=false;};
struct RinsePanelReply {uint32_t ticket=0;bool accepted=false;};
HmiSlot<RinsePanelRequest>& rinsePanelRequests();
HmiSlot<RinsePanelReply>& rinsePanelReplies();
inline bool nativePanelPage(int p){return p==20||p==21||p==22||p==23||p==24||p==26||p==27||p==28||p==29||p==30||p==31||p==32||p==33||p==34;}
class NativePanelTransport {
public:
    bool active()const{return active_;}
    bool writing()const{return offset_!=0;}
    void event(uint64_t now,const HmiEvent& e){
        if(e.kind==HmiKind::Page){
            const int page=int(e.value);
            if(!nativePanelPage(page)){
                if(active_){invalidate();active_=false;page_=-1;}
                return;
            }
            active_=true;
            if(page!=page_){invalidate();page_=page;queryBlocked_=false;}
            pageAt_=now;return;
        }
        if(!active_)return;
        if(e.kind==HmiKind::Reset||e.kind==HmiKind::Error){invalidate();page_=-1;return;}
        if(query_&&e.kind==HmiKind::Number){
            if(querySent_&&fresh(now)&&now>=queryAt_&&now-queryAt_<=QueryUs){
                if(query_==1)manual_.manualMode=e.value;
                else if(query_==2)manual_.target=e.value;
                else manual_.restriction=e.value;
                querySent_=false;
                if(query_==3){query_=0;manual_.at=now;pending_=manual_;}else ++query_;
            }else {queryBlocked_=true;invalidateQuery();}
            return;
        }
        if(e.kind!=HmiKind::Touch)return;
        const uint8_t p=e.value&255,c=(e.value>>8)&255,edge=(e.value>>16)&255;
        if(!fresh(now)||p!=page_||!confirmed_||!c||edge>1||query_||pending_.component){pressed_=false;return;}
        if(edge){pressed_=true;pressedId_=c;pressedAt_=now;return;}
        const bool pair=pressed_&&pressedId_==c&&now>=pressedAt_&&now-pressedAt_<=2000000;pressed_=false;
        if(!pair)return;
        if(p==29&&c==4){if(queryBlocked_)return;manual_={now,context_,p,c};query_=1;querySent_=false;queryAt_=now;return;}
        pending_={now,context_,p,c};
    }
    template<class Write> void step(uint64_t now,Write&& write){
        // Drain any partially transmitted frame before replacing it. Never
        // interleave numeric queries, page changes and drawing commands.
        if(!fresh(now)&&page_>=0){invalidate();page_=-1;}
        if(query_&&(now<queryAt_||now-queryAt_>QueryUs)){queryBlocked_=true;invalidateQuery();}
        if(pressed_&&(now<pressedAt_||now-pressedAt_>2000000))pressed_=false;
        NativePanelReply r{};
        if(waiting_&&!wire_.size&&nativePanelReplies().take(r)){
            waiting_=false;
            if(active_&&r.context==context_&&r.page==page_&&r.wire.ok){wire_=r.wire;frameContext_=r.context;confirmed_=!wire_.size;}
        }
        if(!active_&&!wire_.size)return;
        if(wire_.size){
            auto n=wire_.size-offset_;auto sent=write(wire_.bytes.data()+offset_,n);if(sent>n)return;
            offset_+=sent;
            if(offset_==wire_.size){wire_={};offset_=0;if(frameContext_&&frameContext_==context_&&fresh(now))confirmed_=true;frameContext_=0;if(queryWriting_){queryWriting_=false;querySent_=true;queryAt_=now;}}
            return;
        }
        if(query_&&!querySent_){
            constexpr const char* commands[]={"get mode.val","get target.val","get limit.val"};
            wire_.command(commands[query_-1]);queryWriting_=true;queryAt_=now;return;
        }
        if(!query_&&fresh(now)&&!waiting_&&context_&&!pressed_){
            if(pending_.component&&(now<pending_.at||now-pending_.at>500000))pending_={};
            const uint64_t period=(page_==20||page_==28||page_==23||page_==24)?150000:500000;
            if(pending_.component||!confirmed_||now-lastRequest_>=period){
                const auto request=pending_.component?pending_:NativePanelRequest{now,context_,uint8_t(page_),0};
                if(nativePanelRequests().put(request)){waiting_=true;if(request.component||page_==21||page_==27||page_==30)confirmed_=false;pending_={};lastRequest_=now;}
            }
        }
        if(!query_&&(!lastReportRequest_||now-lastReportRequest_>=500000)){wire_.command("sendme");lastReportRequest_=now;}
    }
private:
    static constexpr uint64_t QueryUs=500000;
    bool fresh(uint64_t now)const{return page_>=0&&now>=pageAt_&&now-pageAt_<=1500000;}
    void invalidateQuery(){query_=0;querySent_=false;queryWriting_=false;manual_={};}
    void invalidate(){if(context_!=UINT32_MAX)++context_;else context_=0;confirmed_=pressed_=false;pending_={};frameContext_=0;invalidateQuery();if(!offset_)wire_={};}
    HmiPageWire wire_{};size_t offset_=0;NativePanelRequest pending_{},manual_{};
    uint32_t context_=0,frameContext_=0;int page_=-1;uint8_t pressedId_=0,query_=0;
    uint64_t pageAt_=0,pressedAt_=0,lastRequest_=0,lastReportRequest_=0,queryAt_=0;
    bool active_=false,confirmed_=false,pressed_=false,waiting_=false,querySent_=false,queryWriting_=false,queryBlocked_=false;
};
}
