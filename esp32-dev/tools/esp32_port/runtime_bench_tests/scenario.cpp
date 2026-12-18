#include "BenchScenario.h"
#include <cassert>
#include <iostream>
using namespace gaggia::bench;
int main(){
    // ESP32 golden evidence is distinct from native compiler traces.
    const unsigned rates[]={50,60,100,120};
    const uint64_t digests[]={11155442736583509032ull,12743603061936010727ull,14514584984600066718ull,4323730875719974505ull};
    const unsigned activations[]={158,189,156,189};
    for(unsigned fault=0;fault<5;++fault){CycleEvidence c{};
        for(unsigned i=0;i<8;++i){Result r{digests[i/2],activations[i/2],2400,318,0};
            if(i==3&&fault==1)++r.digest;
            const bool done=c.add(i+1,rates[i/2],i%2,true,r,i==3&&fault==2,0,0,979,856,i%2&&!(i==3&&fault==3),i%2&&!(i==3&&fault==4));assert(done==(i==7));}
        assert(c.passed()==(fault==0||fault==4));assert(c.loadPairs==(fault==4?3u:4u));
    }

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
