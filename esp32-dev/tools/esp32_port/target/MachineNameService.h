#pragma once
// Machine display/discovery label only. Never changes the DNS hostname,
// certificate identity, authentication, network ownership or machine control.
#include "StopPreferenceService.h"
namespace gaggia::target {
using MachineName=std::array<char,33>;
inline MachineName defaultMachineName(){MachineName n{};std::memcpy(n.data(),"Gaggia",6);return n;}
inline bool parseMachineName(std::string_view text,MachineName& n){
    if(text.empty()||text.size()>32||text.front()==' '||text.back()==' ')return false;
    for(char c:text)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='-'))return false;
    n={};std::memcpy(n.data(),text.data(),text.size());return true;
}
template<class Io> class MachineNameService {
    static constexpr size_t Size=45;
    using Image=std::array<uint8_t,Size>;
    struct Candidate{SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t revision=0;MachineName name{};};
public:
    explicit MachineNameService(Io& io):io_(io){}
    MachineName value()const{return name_;} bool readable()const{return ready_&&!uncertain_;}
    bool pending()const{return pending_;}
    JournalResult boot(const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        const auto a=read(0),b=read(1);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;ready_=true;return JournalResult::Empty;}
        if(a.valid&&b.valid&&a.revision==b.revision&&a.name!=b.name)return JournalResult::Conflict;
        slot_=a.valid&&(!b.valid||a.revision>=b.revision)?0:1;const auto& c=slot_==0?a:b;name_=c.name;revision_=c.revision;ready_=true;return JournalResult::Ok;
    }
    JournalResult stage(uint32_t expected,std::string_view value){
        if(!readable())return JournalResult::Unavailable;
        if(pending_)return JournalResult::Busy;
        if(expected!=revision_||revision_==UINT32_MAX)return JournalResult::Conflict;
        MachineName n{};if(!parseMachineName(value,n))return JournalResult::Corrupt;
        if(n==name_){last_=JournalResult::Unchanged;return last_;}
        draft_=n;pending_=true;last_=JournalResult::Busy;return JournalResult::Ok;
    }
    JournalResult flush(const MaintenanceStoragePermit& permit){
        if(!pending_)return JournalResult::Unchanged;
        if(!permit.allowed())return JournalResult::Busy;
        pending_=false;const auto image=encode(revision_+1,draft_);const int dest=slot_==0?1:0;
        if(!io_.write(dest,image.data(),image.size())){uncertain_=true;return last_=JournalResult::IoError;}
        if(io_.matches(dest,image.data(),image.size())!=SlotMatch::Equal){uncertain_=true;return last_=JournalResult::VerifyFailed;}
        name_=draft_;++revision_;slot_=dest;return last_=JournalResult::Ok;
    }
    void cancelPending(){if(pending_){pending_=false;last_=JournalResult::Unavailable;}}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& a,bool allowStage,char* out,size_t cap){
        if(!a.authenticated)return {401,0};
        if(!a.read)return {403,0};
        if(!readable())return {503,0};
        if(!out||cap<192)return {507,0};
        if(req.method==ApiMethod::Put){
            if(!a.write||!a.sameOrigin||!a.csrf)return {403,0};
            if(req.contentType!="application/octet-stream")return {415,0};
            if(!allowStage)return {503,0};
            const auto pos=req.body.find(' ');uint32_t rev=0;if(pos==req.body.npos||!decimalPreference(req.body.substr(0,pos),rev))return {400,0};
            const auto r=stage(rev,req.body.substr(pos+1));if(r==JournalResult::Busy||r==JournalResult::Conflict)return {409,0};if(r==JournalResult::Corrupt)return {400,0};if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged)return {503,0};
        }else if(req.method!=ApiMethod::Get)return {405,0};else if(!req.body.empty())return {400,0};
        BoundedTextWriter w{out,cap};w.format("{\"revision\":%u,\"name\":\"%s\",\"hostname\":\"gaggia.local\",\"pending\":%s,\"save_failed\":%s}",unsigned(revision_),name_.data(),pending_?"true":"false",!pending_&&last_!=JournalResult::Ok&&last_!=JournalResult::Unchanged?"true":"false");
        return w.ok?ProfileApiReply{req.method==ApiMethod::Put&&pending_?202u:200u,w.pos}:ProfileApiReply{507,0};
    }
private:
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static Image encode(uint32_t rev,const MachineName& n){Image b{};std::memcpy(b.data(),"GMN1",4);put(b.data()+4,rev);std::memcpy(b.data()+8,n.data(),n.size());put(b.data()+41,ProfileLibrary::checksum(b.data(),41));return b;}
    Candidate read(int slot){Candidate c;Image b{};size_t n=0;c.status=io_.read(slot,b.data(),b.size(),n);if(c.status!=SlotRead::Ok||n!=b.size()||std::memcmp(b.data(),"GMN1",4)||get(b.data()+41)!=ProfileLibrary::checksum(b.data(),41))return c;
        c.revision=get(b.data()+4);MachineName raw{};std::memcpy(raw.data(),b.data()+8,raw.size());const auto* zero=static_cast<const char*>(std::memchr(raw.data(),0,raw.size()));if(!zero||!c.revision||!parseMachineName({raw.data(),size_t(zero-raw.data())},c.name)||c.name!=raw)return c;c.valid=true;return c;}
    Io& io_;MachineName name_=defaultMachineName(),draft_{};uint32_t revision_=0;int slot_=-1;bool ready_=false,uncertain_=false,pending_=false;JournalResult last_=JournalResult::Unchanged;
};
}
