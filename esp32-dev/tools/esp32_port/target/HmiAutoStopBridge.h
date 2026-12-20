#pragma once
// Local display producer / shadow controller consumer. No UART, network,
// persistence or start authority. Only submit on an explicit Done or Off.
#include "HmiSelectionBridge.h"
namespace gaggia::target {
struct HmiStopIntent {uint32_t context=0;AutoStopMode mode=AutoStopMode::None;uint32_t value=0;uint64_t created=0;};
enum class HmiStopOutcome:uint8_t {Applied,Rejected,Expired};
struct HmiStopReceipt {uint32_t ticket=0,context=0;HmiStopOutcome outcome=HmiStopOutcome::Rejected;};
class HmiAutoStopBridge {
public:
    bool submit(const HmiStopIntent& intent,uint32_t& ticket){
        ticket=0;
        if(pending_||!intent.context||next_==UINT32_MAX)return false;
        if(!requests_.put({next_+1,intent}))return false;
        pending_=true;ticket=++next_;return true;
    }
    // Called before the controller tick with current raw inputs. Expired
    // intents are never applied; exactly one receipt per admitted request.
    void consume(uint64_t now,MachineShadow& machine,const MachineInput& in){
        Request r{};if(!requests_.take(r))return;
        const auto& i=r.intent;
        auto outcome=HmiStopOutcome::Rejected;
        if(now<i.created||now-i.created>500000)outcome=HmiStopOutcome::Expired;
        else if(machine.armAutomaticStop(i.mode,i.value,in))outcome=HmiStopOutcome::Applied;
        // One outstanding request including its receipt, so slot is empty.
        (void)receipts_.put({r.ticket,i.context,outcome});
    }
    bool take(HmiStopReceipt& receipt){if(!receipts_.take(receipt))return false;pending_=false;return true;}
private:
    struct Request {uint32_t ticket=0;HmiStopIntent intent{};};
    HmiSlot<Request> requests_;HmiSlot<HmiStopReceipt> receipts_;uint32_t next_=0;bool pending_=false;
};
}
