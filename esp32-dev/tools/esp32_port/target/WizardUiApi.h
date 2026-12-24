#pragma once
// Service-only UI boundary. Trusted local producer publishes snapshots and
// immutable capture spans; web can enter a measurement, never authorize a
// stage, fit, freeze, review, apply or energize an actuator. One service owner.
#include "WizardCaptureService.h"
#include "ProfileApi.h"
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include "BoundedTextWriter.h"
namespace gaggia::target::wizard {
class WizardUiBridge {
public:
    WizardUiBridge(WizardCaptureService& service,WizardServiceMailbox& mailbox,uint64_t maxAge):service_(service),mailbox_(mailbox),maxAge_(maxAge){}
    WizardUiBridge(const WizardUiBridge&)=delete;WizardUiBridge& operator=(const WizardUiBridge&)=delete;
    // The Run's window span must remain immutable and alive until a later
    // trusted publication or detachment. No capture span is accepted via HTTP.
    bool publish(const SequenceSnapshot& s,const Run* training,const MeasurementProvenance& provenance,const DeliveryPermit& permit,uint64_t now){
        if(!maxAge_||now<at_||s.session<snapshot_.session||(s.session==snapshot_.session&&s.ticket<snapshot_.ticket))return false;
        snapshot_=s;training_=training?*training:Run{};provenance_=provenance;permit_=permit;at_=now;present_=s.session!=0;return true;
    }
    void poll(){if(pending_.session&&mailbox_.submit(pending_))pending_={};}
    bool fresh(uint64_t now)const{return present_&&now>=at_&&now-at_<=maxAge_;}
    const SequenceSnapshot& snapshot()const{return snapshot_;}
    bool canMeasure(uint64_t now)const{
        if(!fresh(now)||pending_.session||(acceptedSession_==snapshot_.session&&acceptedTicket_==snapshot_.ticket)||!permit_.allowed()||!provenance_.stable||!provenance_.independent||!provenance_.tareConfirmed||snapshot_.shadowDemand||snapshot_.state!=SequenceState::AwaitMeasurement||!snapshot_.record.complete)return false;
        return snapshot_.kind==StageKind::Training?service_.state()==WizardCaptureState::Training&&training_.id==snapshot_.ticket&&stageMatchesRun(snapshot_.record,training_):snapshot_.kind==StageKind::Verification&&service_.state()==WizardCaptureState::PredictionReady;
    }
    bool measure(const MeasurementEntry& entry,uint64_t now){
        if(!canMeasure(now)||entry.session!=snapshot_.session||entry.ticket!=snapshot_.ticket)return false;
        ServiceReceipt receipt{};const bool ok=snapshot_.kind==StageKind::Training?service_.training(snapshot_,training_,entry,provenance_,permit_,receipt):service_.measure(snapshot_,entry,provenance_,now,permit_,receipt);
        if(!ok)return false;
        // Retain the exact accepted receipt if the controller slot is busy.
        // Do not call the measurement mutation again.
        acceptedSession_=entry.session;acceptedTicket_=entry.ticket;pending_=receipt;poll();return true;
    }
    const Verification* verification(size_t i)const{return service_.verification(i);}
    bool reviewAccepted()const{return service_.state()==WizardCaptureState::Complete;}
private:
    WizardCaptureService& service_;WizardServiceMailbox& mailbox_;const uint64_t maxAge_;uint64_t at_=0,acceptedSession_=0,acceptedTicket_=0;bool present_=false;
    SequenceSnapshot snapshot_{};Run training_{};MeasurementProvenance provenance_{};DeliveryPermit permit_{};ServiceReceipt pending_{};
};
class WizardUiApi {
public:
    static constexpr size_t MaxReplyBytes=4096;
    static bool handles(std::string_view path){return path=="/api/v1/calibration"||path=="/api/v1/calibration/measurement";}
    // Local service owner only. Detach before destruction, never from HTTP.
    void bind(WizardUiBridge* bridge){bridge_=bridge;}
    void poll(){if(bridge_)bridge_->poll();}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* out,size_t cap){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.path=="/api/v1/calibration"){
            if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
            if(!out||cap<MaxReplyBytes)return {507,0};
            if(!bridge_||!bridge_->fresh(now))return json(out,cap,"{\"schema\":1,\"available\":false}");
            const auto& s=bridge_->snapshot();Writer w{out,cap};w.format("{\"schema\":1,\"available\":true,\"session\":\"%llu\",\"ticket\":\"%llu\",\"state\":%u,\"kind\":%u,\"index\":%u,\"total\":%u,\"revision\":%u,\"can_measure\":%s,\"review_accepted\":%s,",static_cast<unsigned long long>(s.session),static_cast<unsigned long long>(s.ticket),unsigned(s.state),unsigned(s.kind),unsigned(s.index),unsigned(s.total),unsigned(s.revision),bridge_->canMeasure(now)?"true":"false",bridge_->reviewAccepted()?"true":"false");
            if(s.expectedMl>0)w.format("\"expected_ml\":%.9g,\"flow_level\":%u,",s.expectedMl,s.quickVolume?1u:unsigned(s.knot));
            w.append("\"verification\":[");
            bool first=true;for(size_t i=0;i<Holdouts;++i){const auto* v=bridge_->verification(i);
        if(!v){continue;}
                const auto q=v->prediction();
        if(!q.runId)continue;
        if(!first){w.append(",");}
                first=false;
                w.format("{\"ticket\":\"%llu\",\"legacy_ml\":%.17g,\"candidate_ml\":%.17g,\"legacy_g\":%.17g,\"candidate_g\":%.17g",static_cast<unsigned long long>(q.runId),v->previousMl(),q.summary.candidateMl,q.legacyGrams,q.candidateGrams);
                if(v->targetMl()>0)w.format(",\"target_ml\":%.9g,\"previous_revision\":%u",v->targetMl(),v->previousRevision());
                if(v->state()==VerifyState::Compared){const auto& a=v->review();if(v->targetMl()>0)w.format(",\"recommended\":%s,\"target_error_ml\":%.9g",a.recommended?"true":"false",std::fabs(a.measured.ml-v->targetMl()));w.format(",\"actual_ml\":%.17g,\"actual_g\":%.17g,\"legacy_error_percent\":%.17g,\"candidate_error_percent\":%.17g,\"uncertainty_ml\":%.17g,\"accepted\":%s}",a.measured.ml,a.measured.grams,100*a.legacyRelative,100*a.candidateRelative,a.measured.uncertaintyMl,a.accepted?"true":"false");}
                else w.append(",\"actual_ml\":null,\"actual_g\":null,\"legacy_error_percent\":null,\"candidate_error_percent\":null,\"uncertainty_ml\":null,\"accepted\":false}");}
            w.append("]}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
        }
        if(req.path!="/api/v1/calibration/measurement")return {404,0};
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.contentType!="application/json")return {415,0};
        if(!out||cap<256)return {507,0};
        MeasurementEntry entry{};
        if(!decode(req.body,entry))return {400,0};
        if(!bridge_||!bridge_->fresh(now))return {503,0};
        if(!bridge_->measure(entry,now))return {409,0};
        const auto r=json(out,cap,"{\"accepted\":true}");return r.status==200?ProfileApiReply{202,r.length}:r;
    }
private:
    using Writer=BoundedTextWriter;
    static ProfileApiReply json(char* out,size_t cap,const char* text){const size_t n=std::strlen(text);
        if(n>=cap){return {507,0};}
        std::memcpy(out,text,n+1);return {200,n};}
    struct Reader {std::string_view s;size_t pos=0;
        void ws(){while(pos<s.size()&&(s[pos]==' '||s[pos]=='\t'||s[pos]=='\r'||s[pos]=='\n'))++pos;}
        bool take(char c){ws();
        if(pos==s.size()||s[pos]!=c){return false;}
        ++pos;return true;}
        static bool digit(char c){return c>='0'&&c<='9';}
        bool id(uint64_t& v){if(!take('"')||pos==s.size()||s[pos]<'1'||s[pos]>'9')return false;v=0;while(pos<s.size()&&digit(s[pos])){unsigned d=unsigned(s[pos++]-'0');
        if(v>(UINT64_MAX-d)/10){return false;}
        v=v*10+d;}if(pos==s.size()||s[pos++]!='"')return false;return true;}
        bool flag(unsigned& v){ws();
        if(pos==s.size()||(s[pos]!='0'&&s[pos]!='1')){return false;}
        v=unsigned(s[pos++]-'0');return true;}
        bool number(double& v){ws();const size_t start=pos;
        if(pos==s.size()||!digit(s[pos]))return false;
        if(s[pos]=='0')++pos;else while(pos<s.size()&&digit(s[pos]))++pos;
            if(pos<s.size()&&s[pos]=='.'){++pos;const size_t first=pos;while(pos<s.size()&&digit(s[pos]))++pos;
        if(first==pos)return false;}
            if(pos<s.size()&&(s[pos]=='e'||s[pos]=='E')){++pos;
        if(pos<s.size()&&(s[pos]=='+'||s[pos]=='-')){++pos;}
        const size_t first=pos;while(pos<s.size()&&digit(s[pos]))++pos;
        if(first==pos)return false;}
            const auto n=pos-start;
        if(!n||n>=64){return false;}
        char token[64];std::memcpy(token,s.data()+start,n);token[n]=0;char* end=nullptr;errno=0;v=std::strtod(token,&end);return !errno&&!*end&&finite(v)&&v>=0;}
    };
    static bool decode(std::string_view body,MeasurementEntry& e){
        if(body.empty()||body.size()>512)return false;
        Reader r{body};unsigned unit=0,source=0;
        if(!r.take('[')||!r.id(e.session)||!r.take(',')||!r.id(e.ticket)||!r.take(',')||!r.flag(unit)||!r.take(',')||!r.flag(source)||!r.take(',')||!r.number(e.gross)||!r.take(',')||!r.number(e.tare)||!r.take(',')||!r.number(e.resolution)||!r.take(',')||!r.number(e.collectionC)||!r.take(',')||!r.number(e.temperatureUncertaintyC)||!r.take(',')||!r.number(e.instrumentUncertainty)||!r.take(']'))return false;
        r.ws();
        if(r.pos!=body.size())return false;
        e.unit=static_cast<Unit>(unit);e.source=static_cast<TemperatureSource>(source);return true;
    }
    WizardUiBridge* bridge_=nullptr;
};
}
