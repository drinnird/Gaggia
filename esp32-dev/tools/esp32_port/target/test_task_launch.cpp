#define bit(b) (1UL << (b)) // Arduino.h compatibility canary
#include "TaskLaunch.h"
#include "OperationalBoot.h"
static_assert(bit(3)==8,"SDK bit macro must remain intact");
#include <cassert>
#include <thread>
#include <array>
#include <iostream>
using namespace gaggia::target;
int main(){
    unsigned trials=0;
    // Exercise partial creation failure after each of four possible tasks.
    for(unsigned failure=0;failure<6;++failure){
        TaskLaunch gate;assert(!gate.run());assert(!gate.finish(true));assert(gate.begin());assert(!gate.begin());
        std::atomic<unsigned> entered{0};std::array<std::thread,5> tasks;
        const unsigned created=failure;
        for(unsigned i=0;i<created;++i)tasks[i]=std::thread([&]{while(gate.state()==LaunchState::Creating)std::this_thread::yield();if(gate.run())++entered;});
        // Display (fourth task) is optional. Required tasks 0..2.
        const bool required=created>=3;
        assert(entered==0);assert(gate.finish(required)==required);
        for(unsigned i=0;i<created;++i)tasks[i].join();
        assert(entered==(required?created:0));assert(!gate.begin());assert(!gate.finish(true));++trials;
    }
    for(unsigned n=0;n<100;++n){
        TaskLaunch gate;std::atomic<unsigned> winners{0};
        std::thread a([&]{if(gate.begin())++winners;});std::thread b([&]{if(gate.begin())++winners;});a.join();b.join();assert(winners==1);assert(gate.finish(true));++trials;
    }
    for(unsigned c=0;c<2;++c)for(unsigned f=0;f<2;++f){
        unsigned feeds=0,offs=0;bool ok=watchdogAfterCommit(c,[&]{++feeds;return f;},[&]{++offs;});
        assert(ok==bool(c&&f));assert(feeds==c);assert(offs==unsigned(!ok));++trials;
    }
    for(unsigned mask=0;mask<32;++mask){TaskHealth health;for(unsigned i=0;i<5;++i){const auto role=RuntimeRole(i);health.initialized(role,mask&(1u<<i));if(mask&(1u<<i))health.exited(role);}auto snapshot=health.snapshot();assert(snapshot.initialized==mask&&snapshot.failed==(31^mask)&&snapshot.exited==mask);}
    // Optional native network storage never grants actuator authority or
    // masks profile/settings errors; protected enrollment remains unchanged.
    for(unsigned i=0;i<9;++i){
        const auto r=JournalResult(i);
        assert(networkBootDecision(r,true)==(i==0?NetworkBootDecision::Restore:NetworkBootDecision::Offline));
        assert(networkBootDecision(r,false)==(i==0?NetworkBootDecision::Restore:i==1?NetworkBootDecision::Offline:NetworkBootDecision::Reject));
    }
    for(unsigned i=0;i<9;++i){
        OperationalBoot boot;bool launched=false;
        const auto result=boot.start({true,true,true},[&](){return PersistenceResult{JournalResult(i),JournalResult::Ok};},[](){return networkBootDecision(JournalResult::Empty,true)==NetworkBootDecision::Offline;},[&](){launched=true;return true;},[](){});
        assert(launched==(i<=1));assert(result==(i<=1?OperationalBootResult::Started:OperationalBootResult::StorageFailed));
    }
    std::cout<<"27 native network boot and independent machine storage checks passed\n";
    // Boot gates: all storage dispositions, both credential and launch outcomes.
    unsigned bootTrials=0;
    for(unsigned permit=0;permit<8;++permit)for(unsigned a=0;a<9;++a)for(unsigned b=0;b<9;++b)for(bool enrollment:{false,true})for(bool launched:{false,true}){
        OperationalBoot boot;unsigned restores=0,enrolls=0,launches=0,cleanups=0;
        const BootStoragePermit p{bool(permit&1),bool(permit&2),bool(permit&4)};
        auto restore=[&](){++restores;return PersistenceResult{JournalResult(a),JournalResult(b)};};auto enroll=[&](){++enrolls;return enrollment;};auto launch=[&](){++launches;return launched;};auto cleanup=[&](){++cleanups;};
        const bool allowed=permit==7,storage=a<=1&&b<=1;
        const auto expected=!allowed?OperationalBootResult::Denied:!storage?OperationalBootResult::StorageFailed:!enrollment?OperationalBootResult::EnrollmentFailed:!launched?OperationalBootResult::LaunchFailed:OperationalBootResult::Started;
        assert(boot.start(p,restore,enroll,launch,cleanup)==expected);assert(restores==unsigned(allowed)&&enrolls==unsigned(allowed&&storage)&&launches==unsigned(allowed&&storage&&enrollment)&&cleanups==unsigned(allowed&&expected!=OperationalBootResult::Started));
        if(allowed)assert(boot.start(p,restore,enroll,launch,cleanup)==OperationalBootResult::AlreadyAttempted);
        ++bootTrials;
    }
    std::cout<<bootTrials<<" operational boot permission/storage/enrollment/launch combinations passed; no physical authority.\n";
    std::cout<<trials<<" task startup and watchdog policy scenarios passed\n";
}
