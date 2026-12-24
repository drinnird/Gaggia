#pragma once
// Single service owner. Preference values only: no arming, start, or actuator calls.
#include "StopTargetJournal.h"
#include "ProfileApi.h"
#include "BoundedTextWriter.h"
#include <string_view>
namespace gaggia::target {
inline bool decimalPreference(std::string_view s,uint32_t& v){
    v=0;if(s.empty()||s.size()>10||(s.size()>1&&s.front()=='0'))return false;
    for(char c:s){if(c<'0'||c>'9'||v>(UINT32_MAX-unsigned(c-'0'))/10)return false;v=v*10+unsigned(c-'0');}return true;
}
struct StopPreferenceEdit {uint32_t revision=0,value=0;enum Field:uint8_t{Weight,Volume,Time} field=Weight;};
// Canonical ASCII: revision field value. No arbitrary JSON or whitespace.
inline bool parseStopPreference(std::string_view s,StopPreferenceEdit& out){
    out={};auto a=s.find(' ');if(a==s.npos)return false;auto b=s.find(' ',a+1);if(b==s.npos)return false;
    auto f=s.substr(a+1,b-a-1);StopPreferenceEdit e{};
    if(f=="weight")e.field=StopPreferenceEdit::Weight;else if(f=="volume")e.field=StopPreferenceEdit::Volume;else if(f=="time")e.field=StopPreferenceEdit::Time;else return false;
    if(!decimalPreference(s.substr(0,a),e.revision)||!decimalPreference(s.substr(b+1),e.value)||!e.value)return false;
    out=e;return true;
}
template<class Io> class StopPreferenceService {
public:
    explicit StopPreferenceService(Io& io):io_(io){}
    JournalResult boot(StopPreferenceLimits l,StopTargetValues defaults,const BootStoragePermit& p){limits_=l;return journal_.boot(io_,l,defaults,p);}
    JournalResult edit(StopPreferenceEdit e,const MaintenanceStoragePermit& p){
        auto next=journal_.value();switch(e.field){case StopPreferenceEdit::Weight:next.weightG=e.value;break;case StopPreferenceEdit::Volume:next.volumeMl=e.value;break;case StopPreferenceEdit::Time:next.seconds=e.value;break;default:return JournalResult::Corrupt;}
        return journal_.commit(io_,e.revision,next,p);
    }
    // Service-owned deferred save. Never write until the controller's existing
    // storage handoff has admitted an independently held physical inhibit.
    JournalResult stage(StopPreferenceEdit e){
        if(!readable())return JournalResult::Unavailable;
        if(pending_)return JournalResult::Busy;
        if(e.revision!=revision())return JournalResult::Conflict;
        auto v=value();switch(e.field){case StopPreferenceEdit::Weight:v.weightG=e.value;break;case StopPreferenceEdit::Volume:v.volumeMl=e.value;break;case StopPreferenceEdit::Time:v.seconds=e.value;break;default:return JournalResult::Corrupt;}if(!StopTargetJournal::valid(v,limits_))return JournalResult::Corrupt;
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
    StopTargetValues value()const{return journal_.value();}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,const MaintenanceStoragePermit& p,char* out,size_t cap,bool deferred=false){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.path!="/api/v1/stop-preferences")return {404,0};
        if(req.method!=ApiMethod::Get&&req.method!=ApiMethod::Put)return {405,0};
        if(!out||cap<160)return {507,0};
        out[0]=0;
        if(req.method==ApiMethod::Get){if(!req.body.empty())return {400,0};}
        else{
            if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
            if(req.contentType!="application/octet-stream")return {415,0};
            StopPreferenceEdit e{};if(!parseStopPreference(req.body,e))return {400,0};
            auto r=deferred?stage(e):edit(e,p);if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged){
                if(r==JournalResult::Busy||r==JournalResult::Conflict)return {409,0};
                if(r==JournalResult::Corrupt)return {400,0};
                return {503,0};
            }
        }
        if(!readable())return {503,0};
        auto v=value();BoundedTextWriter w{out,cap};w.format("{\"revision\":%u,\"weight_g\":%u,\"volume_ml\":%u,\"seconds\":%u}",unsigned(revision()),unsigned(v.weightG),unsigned(v.volumeMl),unsigned(v.seconds));
        if(deferred&&w.ok&&w.pos){--w.pos;out[w.pos]=0;w.format(",\"pending\":%s,\"save_failed\":%s}",pending_?"true":"false",!pending_&&last_!=JournalResult::Ok&&last_!=JournalResult::Unchanged?"true":"false");}
        return w.ok?ProfileApiReply{deferred&&req.method==ApiMethod::Put&&pending_?202u:200u,w.pos}:ProfileApiReply{507,0};
    }
private: Io& io_;StopTargetJournal journal_;StopPreferenceEdit draft_{};bool pending_=false;JournalResult last_=JournalResult::Unchanged;StopPreferenceLimits limits_{};
};
}
