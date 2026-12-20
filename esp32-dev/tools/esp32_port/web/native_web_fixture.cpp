#include "../target/TemporaryProfileApi.h"
// HOST TEST ONLY. No device, radio, GPIO, real credentials or output authority.
// Length-prefixed stdin/stdout transport; the Python loopback TLS test owns sockets.
#include "../target/WebTestFixtures.h"
#include "../target/WebConnection.h"
#include "../target/PersistenceOwner.h"
#include "../target/ProfileSlotIo.h"
#include "../isolated_web/src/SyntheticWebInputs.h"
#include <openssl/rand.h>
#include <chrono>
#include <memory>
#include <vector>
using namespace gaggia::target;
using namespace gaggia::webbench;
namespace {
uint64_t nowUs(){return 100000000+uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
bool entropy(void*,uint8_t* b,size_t n){return n<=INT_MAX&&RAND_bytes(b,int(n))==1;}
SharedTrace<64> trace;LiveTelemetry latest{};OperationalStatus runtime{};
bool live(LiveTelemetry& out){out=latest;return true;}
bool summary(TraceSummary& out){return trace.summary(out);}
TraceRead page(uint64_t id,uint64_t ordinal,TracePage& out){return trace.page(id,ordinal,out);}
bool status(OperationalStatus& out){out=runtime;return true;}
std::string exchangeWebRequest(WebConnection<HostHmac>& conn,const std::string& request){uint64_t now=nowUs();assert(conn.begin(true,now));for(size_t i=0;i<request.size()&&conn.state()==ConnectionState::Receiving;i+=257){conn.receive(std::string_view(request).substr(i,257),nowUs());}while(conn.state()==ConnectionState::Authenticating)conn.poll(nowUs());std::string result;while(conn.state()==ConnectionState::Sending){now=nowUs();auto p=conn.outgoing(now);if(p.empty())break;result.append(p);assert(conn.acknowledge(p.size(),now));}conn.disconnect();return result;}
}
int main(int argc,char** argv){assert(argc==3);std::string authority=argv[1],origin="https://"+authority,dir=argv[2];auto a=dir+"/pa",b=dir+"/pb",c=dir+"/sa",d=dir+"/sb";ProfileSlotIo pi(a.c_str(),b.c_str()),si(c.c_str(),d.c_str());ProfileLibrary bank(limits);ProfileJournal pj;BrewSettingsJournal sj;PersistenceOwner persistence(pj,sj);auto cfg=config();auto boot=persistence.boot(pi,si,bank,cfg,{true,true,true});assert((boot.profiles==JournalResult::Empty||boot.profiles==JournalResult::Ok)&&(boot.settings==JournalResult::Empty||boot.settings==JournalResult::Ok));MachineShadow machine(cfg);assert(enterIdle(machine));ProfileSelection selection;ProfileApi profile(bank,selection,limits,{20,1000000});BrewSettingsMailbox mailbox;mailbox.consume(machine,{});MachineSettingsApi settings(mailbox);MonitorApi monitor({live,summary,page,nullptr,status});CommunityPreviewApi community({80000,100000,12000,8000,180000,200000,100000,30000,5000});wizard::WizardUiApi calibration;WebSessions sessions({authority,origin,900000000,28800000000ULL,1000000,10});TemporaryProfileApi temporary(bank,limits);AuthenticatedProfileApi auth(sessions,profile,&monitor,&community,&settings,&calibration,&temporary);HeaderAuthenticatedProfileApi headers(auth);OwnerLogin<HostHmac> login(sessions,{authority,origin,60000000,30000000,5});LocalPasswordProvision<HostHmac> provision;assert(provision.begin(password,rounds,entropy,nullptr));while(provision.step(PasswordJob<HostHmac>::MaxSlice)==PasswordWork::Pending){}PasswordRecord record{};assert(provision.take(record)&&login.installLocal(record));wipePasswordBytes(record.digest);wipePasswordBytes(record.salt);WebConnection<HostHmac> conn(login,sessions,headers,{3000000,30000000,3000000},entropy,nullptr);assert(seedTrace(nowUs()-6000000,trace,latest));runtime.launch=LaunchState::Running;runtime.network={EnrollmentState::Configured,EnrollmentFailure::None,true,true};
// Commands from the test harness ONLY, never exposed as HTTP routes. 'S'
// supplies a synthetic local maintenance permit for the POSIX journal test.
for(std::string line;std::getline(std::cin,line);){std::string result;if(line=="S"){MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;auto r=persistence.commit(pi,si,bank,mailbox.snapshot(),cfg,permit);assert((r.profiles==JournalResult::Ok||r.profiles==JournalResult::Unchanged)&&(r.settings==JournalResult::Ok||r.settings==JournalResult::Unchanged));result="saved";}else if(line=="R"){sessions.revokeAll();result="revoked";}else{assert(!line.empty()&&line.size()<=6&&std::all_of(line.begin(),line.end(),[](char v){return v>='0'&&v<='9';}));size_t n=std::stoul(line);assert(n&&n<=HttpRequestFrame::MaxWire);std::string req(n,'\0');assert(std::cin.read(req.data(),n));runtime.storage=persistence.status(bank,mailbox.snapshot());refreshSample(nowUs(),latest);result=::exchangeWebRequest(conn,req);eraseWebMemory(req.data(),req.size());selection.consume(machine,{});profile.pollSelection();mailbox.consume(machine,{});settings.poll();}std::cout<<result.size()<<'\n'<<result<<std::flush;}
}
