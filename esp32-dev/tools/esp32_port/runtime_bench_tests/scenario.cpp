#include "BenchScenario.h"
#include <cassert>
#include <iostream>
using namespace gaggia::bench;
int main(){
    uint64_t releases=0,frames=0,bytes=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        for(unsigned repeat=0;repeat<3;++repeat){
            Scenario plain(rate,true),loaded(rate,true),conventional(rate,false);Service service;gaggia::target::LiveTelemetry a,b,c;
            for(unsigned step=0;step<stepsPerEpoch;++step){assert(plain.step(false,a)&&loaded.step(true,b)&&conventional.step(false,c));
                // Vary service consumption, including coalesced snapshots.
                if(step%(repeat+1)==0){auto s=service.consume(b);assert(s.errors==0&&s.frames==1);frames+=s.frames;bytes+=s.bytes;}
                assert(plain.result().digest==loaded.result().digest&&plain.result().digest==conventional.result().digest);releases+=3;
            }
            auto r=plain.result();assert(r.steps==stepsPerEpoch&&r.failures==0&&r.modes==318&&r.activations>0);assert(!plain.step(false,a));
            if(repeat==0)std::cout<<"rate="<<rate<<" digest="<<r.digest<<" activations="<<r.activations<<" modes="<<r.modes<<"\n";
        }
    }
    std::cout<<releases<<" controller releases, "<<frames<<" synthetic service frames, "<<bytes<<" output bytes discarded, paired and conventional digest equality passed\n";
}
