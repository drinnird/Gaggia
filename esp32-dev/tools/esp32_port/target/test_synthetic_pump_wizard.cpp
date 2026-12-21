#include "../isolated_web/src/SyntheticPumpWizard.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace gaggia::target;
using namespace gaggia::webbench;
struct Slots {
    std::vector<uint8_t> bytes[2];unsigned writes=0;bool fail=false;
    SlotRead read(int n,uint8_t* out,size_t cap,size_t& size){size=bytes[n].size();if(!size)return SlotRead::Missing;if(size>cap)return SlotRead::Invalid;std::memcpy(out,bytes[n].data(),size);return SlotRead::Ok;}
    SlotMatch matches(int n,const uint8_t* b,size_t size){return bytes[n].size()==size&&!std::memcmp(b,bytes[n].data(),size)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int n,const uint8_t* b,size_t size){if(fail)return false;++writes;bytes[n].assign(b,b+size);return true;}
};
struct Client {
    wz::WizardUiApi api;SyntheticPumpWizard wizard{api};Slots& slots;uint64_t now=1000;bool idle=true;char out[9600]{};
    explicit Client(Slots& s):slots(s){auto r=wizard.boot(slots);assert(r==JournalResult::Empty||r==JournalResult::Ok);}
    unsigned call(std::string_view suffix={},std::string_view body={},bool write=false,VerifiedAccess access={true,true,true,true,true}){
        std::string path="/api/v1/calibration/automated";path+=suffix;return wizard.handle({write?ApiMethod::Post:ApiMethod::Get,path,suffix=="/measurement"?"application/json":"application/octet-stream",body},access,++now,idle,slots,out,sizeof out).status;
    }
    void read(){assert(call()==200);}
    double number(const char* key){std::string k="\"";k+=key;k+="\":";auto p=std::strstr(out,k.c_str());assert(p);return std::strtod(p+k.size(),nullptr);}
    std::string id(const char* key){std::string k="\"";k+=key;k+="\":\"";auto p=std::strstr(out,k.c_str());assert(p);p+=k.size();return {p,std::strchr(p,'\"')};}
    std::string token(){return id("session")+" "+id("ticket");}
    void step(){now+=100000;wizard.poll(now,idle);read();}
    void waitState(unsigned state){for(unsigned i=0;i<600&&number("state")!=state;++i){if(!wizard.active()){std::cerr<<out<<"\n";break;}step();}if(number("state")!=state)std::cerr<<"wanted "<<state<<" "<<out<<"\n";assert(number("state")==state);}
    void verify(bool bad){
        const auto rev=wizard.revision(),writes=slots.writes;assert(call("/start","verify",true)==200);
        waitState(1);assert(number("total")==2);assert(call("/ready",token(),true)==200);waitState(1);assert(number("stage")==1);assert(call("/ready",token(),true)==200);waitState(6);step();
        char b[256];std::snprintf(b,sizeof b,"[\"%s\",\"%s\",1,0,%.8f,0,0.01,20,0.1,0.001]",id("session").c_str(),id("ticket").c_str(),number("fixture_ml")*(bad?1.6:1.0));
        assert(call("/measurement",b,true)==200);waitState(bad?10:8);assert(call("/save",token(),true)==409);assert(call("/cancel",token(),true)==200);assert(wizard.revision()==rev&&slots.writes==writes);
    }
    void run(bool advanced,bool bad,bool grams=false){
        assert(call("/start",advanced?"advanced":"quick",true,{true,true,true,true,false})==403);
        assert(call("/start",advanced?"advanced":"quick",true)==200);const unsigned stages=advanced?13:3;
        for(unsigned i=0;i<stages;++i){waitState(1);assert(number("stage")==i);const auto t=token();assert(call("/save",t,true)==409);assert(call("/ready","99 99",true)==409);assert(call("/ready",t,true)==200);assert(number("state")==2);assert(call("/ready",t,true)==409);
            if(!i){waitState(1);continue;}waitState(6);for(unsigned j=0;j<3;++j)step();assert(std::strstr(out,"\"can_measure\":true"));
            const auto v=number(grams?"fixture_g":"fixture_ml")*(bad&&i==stages-1?1.2:1.0);char b[256];std::snprintf(b,sizeof b,"[\"%s\",\"%s\",%u,0,%.8f,0,0.01,20,0.1,0.001]",id("session").c_str(),id("ticket").c_str(),grams?0:1,v);
            assert(call("/measurement",b,true,{true,true,false,false,false})==403);const auto result=call("/measurement",b,true);if(result!=200)std::cerr<<"measurement status "<<result<<" "<<out<<"\n";assert(result==200);assert(call("/measurement",b,true)==409);
        }
        waitState(bad?10:8);assert(std::strstr(out,bad?"\"review_accepted\":false":"\"review_accepted\":true"));
    }
};
int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="--serve"){
        Slots io;Client c(io);std::string method,suffix,body;
        while(std::getline(std::cin,method)&&std::getline(std::cin,suffix)&&std::getline(std::cin,body)){
            if(method=="GET"){for(unsigned i=0;i<5;++i){c.now+=100000;c.wizard.poll(c.now,c.idle);}}
            auto status=c.call(suffix,body,method=="POST");
            std::cout<<status<<"\n"<<(status==200?c.out:"{}")<<std::endl;
        }return 0;
    }

    for(bool advanced:{false,true})for(bool grams:{false,true}){
        Slots io;Client c(io);c.run(advanced,false,grams);assert(c.wizard.revision()==1&&io.writes==0);const auto t=c.token();assert(c.call("/save",t,true)==200);assert(!c.wizard.active()&&c.wizard.revision()==2&&io.writes==1&&std::strstr(c.out,"\"outcome\":\"saved\""));Client reload(io);assert(reload.wizard.revision()==2&&reload.wizard.model());
    }
    {Slots io;Client c(io);c.run(false,true);assert(c.call("/save",c.token(),true)==409&&io.writes==0);assert(c.call("/cancel",c.token(),true)==200&&!c.wizard.active());}
    {Slots io;Client c(io);c.run(false,false);io.fail=true;assert(c.call("/save",c.token(),true)==200);assert(!c.wizard.active()&&c.wizard.revision()==1&&std::strstr(c.out,"save_failed"));}
    {Slots io;Client c(io);assert(c.call("/start","quick",true)==200);assert(c.call("/ready",c.token(),true)==200);c.idle=false;c.step();assert(!c.wizard.active()&&!io.writes);c.idle=true;assert(c.call("/start","quick",true)==200);assert(c.call("/cancel",c.token(),true)==200&&!c.wizard.active());assert(c.call("/start","quick",true)==200);c.now+=121000000;c.wizard.poll(c.now,true);assert(!c.wizard.active());}
    {Slots io;Client c(io);c.read();assert(c.call("/restore","0",true)==409);c.verify(true);c.run(false,false);assert(c.call("/save",c.token(),true)==200);c.verify(false);c.verify(true);assert(c.call("/restore","0",true)==409);assert(c.call("/restore","1",true,{true,true,true,true,false})==403);assert(c.call("/restore","1",true)==200&&c.wizard.revision()==1&&io.writes==2);Client reload(io);assert(reload.wizard.revision()==1);assert(reload.call("/restore","1",true)==409);assert(reload.call("/restore","2",true)==200&&reload.wizard.revision()==2);Client again(io);assert(again.wizard.revision()==2);io.fail=true;assert(again.call("/restore","3",true)==200&&std::strstr(again.out,"save_failed"));Client recovery(io);assert(recovery.wizard.revision()==2);}
    std::cout<<"Synthetic USB API: Quick/Advanced, grams/mL, save/reload, rejection, failed storage, cancellation, switch and timeout passed.\n";
}
