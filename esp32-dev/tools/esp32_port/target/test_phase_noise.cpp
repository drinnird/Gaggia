#include "ShadowPump.h"
#include "LocalInputs.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string_view>
using namespace gaggia::target;
using namespace gaggia::simulation;
int main(){
    unsigned cases=0,events=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));
        for(int drift:{-1,0,1}){
            ShadowPump p; assert(p.reset(0));uint64_t now=0;
            for(unsigned i=0;i<33;++i){now+=t.nominalUs;p.edge(now,[](uint64_t){return true;});}
            assert(p.stats().rate==rate);
            std::mt19937 rng(12345+rate+drift);std::uniform_int_distribution<int> jitter(-150,150);
            const uint64_t base=now;
            uint64_t last=now;
            for(unsigned i=1;i<=3000;++i){
                const uint64_t actual=base+(uint64_t(i)*t.nominalUs*(100+drift))/100+jitter(rng);
                const uint64_t fake=last+t.nominalUs*85/100;
                assert(fake<actual);
                const auto before=p.stats();
                assert(p.command(fake-1,100,30000));
                p.edge(fake,[](uint64_t){assert(false);return false;});
                assert(p.stats().arms==before.arms&&p.stats().activations==before.activations);
                assert(p.stats().fault==ShadowFault::None);
                p.edge(actual,[&](uint64_t width){assert(width==t.gateUs);return true;});
                if(!p.stats().pending||p.stats().fault!=ShadowFault::None){std::cerr<<rate<<" "<<drift<<" "<<i<<" delta "<<actual-last<<" fault "<<int(p.stats().fault)<<"\n";return 1;}
                p.expired(actual+t.gateUs);assert(p.stats().fault==ShadowFault::None);
                last=actual;++events;
            }
            assert(p.stats().arms==3000&&p.stats().callbacks==3000);
            assert(p.takeCount()==3000/t.divider);assert(p.takeCount()==0);
            // Late/missing edge latches a fault and cannot restart the pump.
            p.poll(last+t.nominalUs*110/100);assert(p.stats().fault==ShadowFault::PhaseLost);
            p.edge(last+t.nominalUs*111/100,[](uint64_t){assert(false);return false;});
            assert(!p.command(last+t.nominalUs*112/100,100,30000));++cases;
        }
    }
    unsigned varied=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));ShadowPump p;assert(p.reset(0));uint64_t now=0;
        for(unsigned i=0;i<33;++i){now+=t.nominalUs;p.edge(now,[](uint64_t){return true;});}
        PumpTimingModel ref;assert(ref.configure(rate,now));std::mt19937 rng(77+rate);
        for(unsigned i=0;i<5000;++i){
            const auto commandTime=now+t.nominalUs-100;const unsigned demand=rng()%101;
            assert(p.command(commandTime,demand,demand?30000:0));
            if(demand){assert(ref.authorize(commandTime,30000));assert(ref.command(commandTime,demand));}else ref.stop(commandTime);
            now+=t.nominalUs;auto expected=ref.edge(now);
            p.edge(now,[](uint64_t){return true;});auto stats=p.stats();
            assert(stats.pending==expected.gate&&stats.activations==ref.totalCount()&&stats.fault==ShadowFault::None);
            if(expected.gate){p.expired(now+t.gateUs);ref.timerExpired(now+t.gateUs,expected.generation);}
            if(i%17==0){assert(p.takeCount()==ref.takeCount());assert(p.takeCount()==0);}
            ++varied;
        }
        assert(p.takeCount()==ref.takeCount());
    }
    LinePhase phase;assert(!phase.begin(UINT64_MAX-1,10000));
    assert(phase.begin(100,10000));assert(!phase.accepts(8600));assert(phase.accepts(10100));assert(phase.commit(10100));assert(!phase.accepts(10100));
    LocalInputs local(20);assert(local.sample(0,false,false,true)==Selection::None);
    assert(local.sample(20,false,false,true)==Selection::None);
    assert(local.sample(21,true,false,true)==Selection::None);
    assert(local.sample(41,true,false,true)==Selection::Brew);
    assert(local.sample(42,false,false,true)==Selection::None);
    for(unsigned w=0;w<2;++w){
        assert(releaseNotice(switchMask(SwitchLayout::BrewSteam,false,false,w),false)==ReleaseNotice::None);
        assert(releaseNotice(switchMask(SwitchLayout::BrewSteam,true,false,w),false)==ReleaseNotice::Brew);
        assert(releaseNotice(switchMask(SwitchLayout::BrewSteam,false,true,w),false)==ReleaseNotice::Steam);
        assert(releaseNotice(switchMask(SwitchLayout::BrewSteam,true,true,w),false)==ReleaseNotice::Both);
        assert(releaseNotice(switchMask(SwitchLayout::BrewSteam,true,false,w),true)==ReleaseNotice::ShotComplete);
    }
    assert(std::string_view(noticeText(ReleaseNotice::Both))=="Turn both switches OFF");
    std::cout<<"PASS: "<<events<<" valid edges with paired 85% false edges, jitter and +/-1% period drift; "<<cases<<" missing-edge faults; "<<varied<<" changing-demand decisions; two-switch notices and optional GPIO4 isolation\n";
}
