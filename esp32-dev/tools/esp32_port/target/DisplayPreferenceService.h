#pragma once
#include "DisplayPreferenceJournal.h"
#include "StopPreferenceService.h"
namespace gaggia::target {
struct DisplayPreferenceEdit {uint32_t revision=0;DisplayPrefsValues value{};};
// Exact seven unsigned decimal fields; all values validated before any write.
inline bool parseDisplayPreference(std::string_view s,DisplayPreferenceEdit& out){
    out={};uint32_t v[7]{};
    for(size_t i=0;i<7;++i){auto pos=s.find(' ');if((i==6)!=(pos==s.npos)||!decimalPreference(s.substr(0,pos),v[i]))return false;if(i<6)s.remove_prefix(pos+1);}
    DisplayPreferenceEdit next{v[0],{v[1],v[2],v[3],v[4],v[5],v[6]}};
    if(!DisplayPreferenceJournal::valid(next.value))return false;
    out=next;return true;
}
template<class Io> class DisplayPreferenceService {
public:
    explicit DisplayPreferenceService(Io& io):io_(io){}
    JournalResult boot(const BootStoragePermit& p){return journal_.boot(io_,{},p);}
    JournalResult edit(DisplayPreferenceEdit e,const MaintenanceStoragePermit& p){return journal_.commit(io_,e.revision,e.value,p);}
    // Service-owned deferred save. Never write until the controller's existing
    // storage handoff has admitted an independently held physical inhibit.
    JournalResult stage(DisplayPreferenceEdit e){
        if(!readable())return JournalResult::Unavailable;
        if(pending_)return JournalResult::Busy;
        if(e.revision!=revision())return JournalResult::Conflict;
        const auto v=e.value;if(!DisplayPreferenceJournal::valid(v))return JournalResult::Corrupt;
        if(journal_.activeSlot()>=0&&v==value()){last_=JournalResult::Unchanged;return last_;}
        if(revision()==UINT32_MAX)return JournalResult::Conflict;
        draft_=e;pending_=true;last_=JournalResult::Busy;return JournalResult::Ok;
    }
    bool pending()const{return pending_;}
    JournalResult lastSave()const{return last_;}
    JournalResult flush(const MaintenanceStoragePermit& p){
        if(!pending_)return JournalResult::Unchanged;
        if(!p.allowed())return JournalResult::Busy;
        last_=edit(draft_,p);pending_=false;return last_;
    }
    void cancelPending(){if(pending_){pending_=false;last_=JournalResult::Unavailable;}}
    bool readable()const{return journal_.ready()&&!journal_.uncertain();}
    uint32_t revision()const{return journal_.sequence();}
    DisplayPrefsValues value()const{return journal_.value();}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& a,const MaintenanceStoragePermit& p,char* out,size_t cap,bool deferred=false,bool extended=false){
        if(!a.authenticated)return {401,0};
        if(!a.read)return {403,0};
        if(req.path!="/api/v1/display-preferences")return {404,0};
        if(req.method!=ApiMethod::Get&&req.method!=ApiMethod::Put)return {405,0};
        if(!out||cap<192)return {507,0};
        out[0]=0;
        if(req.method==ApiMethod::Get){if(!req.body.empty())return {400,0};}
        else{
            if(!a.write||!a.sameOrigin||!a.csrf)return {403,0};
            if(req.contentType!="application/octet-stream")return {415,0};
            DisplayPreferenceEdit e{};
            auto body=req.body;uint32_t timer=value().shotTimer;
            if(extended){const auto at=body.rfind(' ');if(at==body.npos||!decimalPreference(body.substr(at+1),timer)||timer>1)return {400,0};body=body.substr(0,at);}
            if(!parseDisplayPreference(body,e))return {400,0};
            e.value.shotTimer=timer;
            auto r=deferred?stage(e):edit(e,p);if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged){
                if(r==JournalResult::Busy||r==JournalResult::Conflict)return {409,0};
                if(r==JournalResult::Corrupt)return {400,0};
                return {503,0};
            }
        }
        if(!readable())return {503,0};
        auto v=value();BoundedTextWriter w{out,cap};w.format("{\"revision\":%u,\"zone\":%u,\"hour12\":%u,\"brightness\":%u,\"sleep_minutes\":%u,\"fahrenheit\":%u,\"return_home\":%u}",unsigned(revision()),unsigned(v.zone),unsigned(v.hour12),unsigned(v.brightness),unsigned(v.sleepMinutes),unsigned(v.fahrenheit),unsigned(v.returnHome));
        if(extended&&w.ok&&w.pos){--w.pos;out[w.pos]=0;w.format(",\"shot_timer\":%u}",unsigned(v.shotTimer));}
        if(deferred&&w.ok&&w.pos){--w.pos;out[w.pos]=0;w.format(",\"pending\":%s,\"save_failed\":%s}",pending_?"true":"false",!pending_&&last_!=JournalResult::Ok&&last_!=JournalResult::Unchanged?"true":"false");}
        return w.ok?ProfileApiReply{deferred&&req.method==ApiMethod::Put&&pending_?202u:200u,w.pos}:ProfileApiReply{507,0};
    }
private: Io& io_;DisplayPreferenceJournal journal_;DisplayPreferenceEdit draft_{};bool pending_=false;JournalResult last_=JournalResult::Unchanged;
};
}
