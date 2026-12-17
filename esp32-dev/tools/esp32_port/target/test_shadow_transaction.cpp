#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
struct Stub {
    ShadowStats st{};uint64_t last=0,lease=0;unsigned demand=0;bool reject=false;
    Stub(){st.rate=60;}
    void poll(uint64_t now){last=now;}
    ShadowStats stats()const{return st;}
    bool command(uint64_t now,unsigned d,uint64_t l){last=now;demand=d;lease=l;return !d||!reject;}
};
int main(){
    for(unsigned k=0;k<10;++k){
        Stub p;ShadowTransaction t(100,p.stats());assert(t.command(100,80,100));
        uint64_t now=110,limit=50;
        switch(k){case 0:break;case 1:now=151;break;case 2:now=200;limit=200;break;case 3:p.st.rate=50;break;case 4:p.st.fault=ShadowFault::AlarmLate;break;case 5:p.reject=true;break;case 6:now=99;break;case 7:p.st.activations=1;break;case 8:t.poll(101);break;case 9:assert(t.command(100,0,0));break;}
        bool ok=t.commit(now,limit,p);assert(ok==(k==0||k==7||k==9));
        if(k==0||k==7){assert(p.demand==80&&p.lease==90);}else assert(p.demand==0);
        assert(!t.commit(now,limit,p)&&p.demand==0);
    }
    Stub p;p.st.activations=3;ShadowTransaction t(100,p.stats());assert(t.command(100,40,100));p.st.activations=2;assert(!t.commit(110,50,p)&&!p.demand);
    ShadowTransaction n(200,p.stats());assert(!n.commit(200,50,p));
    // Integration with real portable backend: snapshot during qualified line,
    // one accepted edge between capture and commit does not extend the lease.
    ShadowPump sh;assert(sh.reset(0));for(unsigned i=1;i<=33;++i)sh.edge(i*16667ULL,[](uint64_t){return true;});
    uint64_t now=33*16667ULL;assert(sh.stats().rate==60);ShadowTransaction live(now,sh.stats());assert(live.command(now,100,30000));assert(live.commit(now+100,1000,sh));
    sh.edge(now+16667,[](uint64_t){return true;});assert(sh.stats().pending&&sh.stats().activations==1);sh.expired(now+21667);sh.poll(now+30000);assert(sh.stats().fault!=ShadowFault::None);
    std::cout<<"PASS: shadow snapshot/commit 12 cases, one-use plan, original expiry preserved, concurrent count advance and actual shadow lease expiry\n";
}
