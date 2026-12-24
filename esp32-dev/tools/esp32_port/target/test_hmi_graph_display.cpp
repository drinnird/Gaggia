#include "HmiGraphWire.h"
#include "HmiDisplayEdit.h"
#include "HmiManualSelection.h"
#include "../isolated_web/src/TestPreferenceNvs.h"
#include "../isolated_web/src/SyntheticWebInputs.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using R=BenchTouchResult;
static void graph(){
    SharedTrace<64> trace;LiveTelemetry latest{};assert(gaggia::webbench::seedTrace(0,trace,latest));TraceSummary s{};assert(trace.summary(s)&&s.id==1&&s.count==30);
    for(uint64_t i=0;i<=s.count;++i){TracePage p{};assert(trace.page(1,i?i-1:0,p)==TraceRead::Ok);for(unsigned mask=1;mask<128;++mask){auto b=graphWire(p,1,i,0,uint8_t(mask));assert(b.wire.ok&&b.next==std::min<uint64_t>(i+1,s.count)&&b.done==(i+1>=s.count));if(i==0||i==s.count)assert(!b.wire.size);else {size_t frames=0;for(size_t j=0;j<b.wire.size;){size_t k=j;while(k<b.wire.size&&b.wire.bytes[k]!=255)++k;assert(k+2<b.wire.size&&b.wire.bytes[k+1]==255&&b.wire.bytes[k+2]==255);std::string cmd(reinterpret_cast<const char*>(b.wire.bytes.data()+j),k-j);int x,y,X,Y;unsigned color;assert(sscanf(cmd.c_str(),"line %d,%d,%d,%d,%u",&x,&y,&X,&Y,&color)==5&&x>=23&&X<=294&&X>=x&&y>=39&&y<=158&&Y>=39&&Y<=158&&color<=65535);++frames;j=k+3;}assert(frames>0);}}}
    TracePage p{};assert(trace.page(1,0,p)==TraceRead::Ok);assert(!graphWire(p,2,1,0,1).wire.ok);assert(!graphWire(p,1,1,1,1).wire.ok);assert(!graphWire(p,1,1,0,128).wire.ok);p.points[1].flags|=TraceGap;assert(!graphWire(p,1,1,0,127).wire.size);p.points[1].flags=0;assert(!graphWire(p,1,1,0,127).wire.size);p.points[1].flags=TracePressure;p.points[1].pressure=NAN;assert(!graphWire(p,1,1,0,1).wire.size);p.points[1].pressure=8;p.points[1].elapsedUs=30000000;assert(!graphWire(p,1,1,0,127).wire.size);p.first=2;assert(!graphWire(p,1,1,0,127).wire.ok);
    HmiGraphRequest q{};assert(parseGraphRequest("18446744073709551615 0 30000000 127",q)&&q.id==UINT64_MAX);for(auto t:{"0 0 0 1","1 0 1 1","1 0 0 0","1 0 0 128","1 00 0 1","18446744073709551616 0 0 1","1 0 0 1 ","1 0 0"})assert(!parseGraphRequest(t,q));
    latest.shotRunning=true;latest.shotEnd=ShotEnd::Running;auto wire=extractionWire(latest.captured,latest,true,{});assert(wire.ok);std::string text(reinterpret_cast<const char*>(wire.bytes.data()),wire.size);assert(text.find("extraction.pressure.txt=\"8.5 bar\"")!=text.npos&&text.find("extraction.flow.txt=\"2.5 mL/s\"")!=text.npos&&text.find("extraction.elapsed.txt=\"6 s\"")!=text.npos);
    wire=extractionWire(latest.captured+500001,latest,true,{});text.assign(reinterpret_cast<const char*>(wire.bytes.data()),wire.size);assert(text.find("extraction.pressure.txt=\"\"")!=text.npos&&text.find("8.5")==text.npos);
    std::cout<<"Graph transport: 3937 trace/mask combinations; bounded line coordinates, gap and invalid samples, cursor and window validation passed.\n";
}
static void settings(){
    gaggia::webbench::TestDisplayNvs io;DisplayPreferenceService<decltype(io)> s(io);assert(s.boot({true,true,true})==JournalResult::Empty);MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;HmiDisplayEdit h;uint64_t now=1;
    auto tap=[&](uint8_t c){auto ctx=h.context();assert(h.touch(++now,{ctx,26,c,1},true,s,p).result==R::Ignored);return h.touch(++now,{ctx,26,c,0},true,s,p).result;};
    assert(h.open(now,s));auto stale=h.context();for(uint8_t c=1;c<=6;++c)assert(tap(c)==R::Adjusted);assert(s.revision()==0&&s.value()==DisplayPrefsValues{});assert(tap(7)==R::Closed&&s.revision()==0);
    assert(h.open(now,s));assert(h.touch(++now,{stale,26,8,1},true,s,p).result==R::Rejected);for(uint8_t c=1;c<=6;++c)assert(tap(c)==R::Adjusted);auto expected=h.draft();assert(tap(8)==R::Saved&&s.value()==expected&&s.revision()==1);
    DisplayPreferenceService<decltype(io)> reload(io);assert(reload.boot({true,true,true})==JournalResult::Ok&&reload.value()==expected);
    assert(h.open(now,s));assert(tap(3)==R::Adjusted);char out[256]{};VerifiedAccess full{true,true,true,true,true};assert(s.handle({ApiMethod::Put,"/api/v1/display-preferences","application/octet-stream","1 1 0 50 10 1 1"},full,p,out,sizeof out).status==200);assert(tap(8)==R::Rejected&&s.value().brightness==50);
    assert(h.open(now,s));assert(h.touch(++now,{h.context(),26,8,1},true,s,p).result==R::Ignored);now+=HmiBenchSession::PressLifetime+1;assert(h.touch(now,{h.context(),26,8,0},true,s,p).result==R::Rejected);assert(h.touch(++now,{h.context(),26,8,1},false,s,p).result==R::Rejected&&!h.context());
    assert(h.open(now,s));for(int i=0;i<70;++i){assert(tap(1)==R::Adjusted&&tap(3)==R::Adjusted&&tap(4)==R::Adjusted&&DisplayPreferenceJournal::valid(h.draft()));}assert(tap(7)==R::Closed&&s.revision()==2);
    std::cout<<"Display edit: all six fields, Done/Back, reboot, concurrent web update, stale touch, expiry, denied admission and cycling bounds passed.\n";
}
static void manual(){
    auto limits=gaggia::webbench::limits;ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{20,1000000});MachineShadow machine(gaggia::webbench::config());assert(gaggia::webbench::enterIdle(machine));
    HmiManualSelection m{};uint32_t ticket=0;SelectionReceipt receipt{};
    for(auto t:{"2 60 20","1 0 20","0 20 0","1 60 20 ","1 060 20","1 60","1 60 20 1"})assert(!parseManualSelection(t,m));
    assert(parseManualSelection("1 60 20",m)&&m.pressure);assert(submitHmiManual(api,m,limits,ticket)==ProfileResult::Ok&&ticket);assert(!machine.manualSelected());assert(submitHmiManual(api,m,limits,ticket)==ProfileResult::Busy&&!ticket);assert(sel.consume(machine,{})&&api.takeLocalReceipt(receipt)&&receipt.result==SelectionResult::Applied&&receipt.manual&&machine.manualSelected());
    assert(parseManualSelection("0 20 90",m)&&!m.pressure);assert(submitHmiManual(api,m,limits,ticket)==ProfileResult::Ok);MachineInput held{};held.brew=true;held.selection=Selection::Brew;assert(sel.consume(machine,held)&&api.takeLocalReceipt(receipt)&&receipt.result==SelectionResult::Busy);
    assert(submitHmiManual(api,m,limits,ticket)==ProfileResult::Ok&&sel.consume(machine,{})&&api.takeLocalReceipt(receipt)&&receipt.result==SelectionResult::Applied);
    assert(parseManualSelection("1 4294967295 20",m)&&submitHmiManual(api,m,limits,ticket)==ProfileResult::Invalid&&!ticket);
    assert(parseManualSelection("0 20 4294967295",m)&&submitHmiManual(api,m,limits,ticket)==ProfileResult::Invalid&&!ticket);
    std::cout<<"Manual selection: pressure and flow through real profile mailbox, busy physical switch, controller receipt, malformed and out-of-policy requests passed. No pull started.\n";
}
int main(){graph();settings();manual();}
