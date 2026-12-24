// Host-only allocation fault injection for service/boot-owned workspaces.
#include "LiveDeliveryCapture.h"
#include "OnlineProfileService.h"
#include "ProfileJournal.h"
#include "MonitorApi.h"
#include <cassert>
#include <iostream>
#include <new>

namespace { bool denyAllocation=false; int remainingAllocations=-1; size_t maxRequest=0; }
void* operator new(std::size_t n,const std::nothrow_t&) noexcept {
    if(denyAllocation||remainingAllocations==0)return nullptr;
    if(remainingAllocations>0)--remainingAllocations;
    maxRequest=std::max(maxRequest,n);
    try{return ::operator new(n);}catch(...){return nullptr;}
}
void* operator new[](std::size_t n,const std::nothrow_t&) noexcept {
    if(denyAllocation)return nullptr;
    try{return ::operator new[](n);}catch(...){return nullptr;}
}

using namespace gaggia::target;
int main(){
    static_assert(sizeof(LiveDeliveryCapture)<256,"Capture must not reserve all windows at startup");
    static_assert(sizeof(OnlineProfileService)<4096,"Catalog and reply must not be permanently resident");
    // An allocation failure does not admit a reference run or advance its token.
    LiveTelemetry l{};l.committed=true;l.shotId=1;l.shotRunning=true;l.view.mode=MachineMode::Brew;l.pressureAge=30000;
    l.captured=1000000;l.deliveryCount={1000000,10,true,100};l.pressure={3,999000,true};
    LiveDeliveryCapture capture;denyAllocation=true;
    assert(!capture.begin(l.captured,l)&&!capture.hasWorkspace()&&!capture.token()&&capture.state()==LiveDeliveryCapture::State::Empty);
    denyAllocation=false;assert(capture.begin(l.captured,l)&&capture.hasWorkspace()&&capture.token()==1);
    l.captured+=50000;l.deliveryCount.timeUs=l.captured;l.deliveryCount.total+=2;l.pressure.time=l.captured-1000;
    // No allocation during observation/finish, even with allocation fault injected.
    denyAllocation=true;assert(capture.finish(l.captured,l)&&capture.size()==1);
    assert(capture.window(0)&&capture.window(0)->count.total==12);capture.cancel();
    assert(!capture.hasWorkspace()&&capture.window(0)==nullptr&&capture.latest().total==12);
    // Allocation failure on a fresh online request stays idle at the mailbox.
    OnlineProfileService online;online.workerAvailable(true);StationLink link{1,2};online.poll(1,link,true,true);
    assert(!online.refresh(2)&&!online.busy()&&online.view()==OnlineView::Failed&&!online.catalog().count);
    denyAllocation=false;remainingAllocations=1;assert(!online.refresh(3)&&!online.busy()&&!online.catalog().count);remainingAllocations=-1;assert(online.refresh(3));OnlineProfileService::Request req{};assert(online.takeWork(req)&&req.catalog);
    auto& reply=online.workerReply();reply.catalog->count=1;assert(reply.catalog->rows[0].name.assign("a.json",6));reply.ok=true;
    const auto* catalogAddress=reply.catalog.get();online.finishWork();online.poll(4,link,true,true);
    assert(&online.catalog()==catalogAddress&&online.catalog().count==1&&!online.busy()); // zero-copy transfer
    denyAllocation=true;assert(!online.open(0,5)&&online.catalog().count==1&&!online.busy());online.backToCatalog();
    denyAllocation=false;maxRequest=0;remainingAllocations=1;assert(online.open(0,6)&&online.takeWork(req));assert(!online.workerReply().catalog&&maxRequest==sizeof(OnlineProfileService::Reply));assert(maxRequest<sizeof(OnlineCatalog));remainingAllocations=-1;online.cancel();
    // Cancellation may free the previous catalog, but not the worker's in-flight reply.
    assert(online.cancelled()&&online.busy());online.workerReply().ok=true;online.finishWork();online.poll(7,link,true,true);
    assert(!online.busy()&&!online.catalog().count&&!online.preview());
    std::cout<<"PASS: bounded workspace allocation faults, capture admission/cleanup, zero-copy catalog handoff, worker cancellation lifetime. Host only.\n";
    std::cout<<"Host ABI bytes: capture object="<<sizeof(LiveDeliveryCapture)<<", capture windows="<<sizeof(FlowEvidenceWindow)*LiveDeliveryCapture::Capacity<<", online owner="<<sizeof(OnlineProfileService)<<", reply="<<sizeof(OnlineProfileService::Reply)<<", catalog="<<sizeof(OnlineCatalog)<<", trace="<<sizeof(SharedTrace<768>)<<".\n";
}
