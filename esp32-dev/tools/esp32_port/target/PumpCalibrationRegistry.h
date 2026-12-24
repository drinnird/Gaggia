#pragma once
// Service-owned OBSERVATION model registry. Never used for pump authority,
// sensor protection or predictive-weight stops. Only a completed independent
// new-candidate review is stageable. No network/flash calls from controller.
#include "WizardCaptureService.h"
#include "PersistenceOwner.h"
namespace gaggia::target::wizard {
enum class CalibrationChange:uint8_t {Approve,Rollback,Factory};
struct ReviewPermit {
    bool localApproval=false,controllerIdle=false,switchesReleased=false,outputsInhibited=false,exclusiveOwner=false;
    bool allowed()const{return localApproval&&controllerIdle&&switchesReleased&&outputsInhibited&&exclusiveOwner;}
};
inline bool sameBaseline(const PumpCalibration& a,const PumpCalibration& b){return a.mainsHz==b.mainsHz&&a.zeroFlowPerClick==b.zeroFlowPerClick&&a.minPressure==b.minPressure&&a.maxPressure==b.maxPressure;}
class PumpCalibrationRegistry {
public:
    // Format GPC1: 16 byte header, two fixed 140-byte records, CRC32.
    // All integers little-endian; binary64 coefficients, no padding.
    static constexpr size_t RecordBytes=140,ImageSize=16+2*RecordBytes+4;
    using Image=std::array<uint8_t,ImageSize>;
    PumpCalibrationRegistry(PumpCalibration factory,uint32_t factoryRevision,unsigned edgeRate,const Policy& policy):factory_(factory),policy_(policy),factoryRevision_(factoryRevision),edgeRate_(edgeRate),high_(factoryRevision){}
    bool acceptsRate(unsigned rate)const{return (rate==factory_.mainsHz||rate==2*factory_.mainsHz)&&(!edgeRate_||rate==edgeRate_);}
    bool configured()const{return factoryRevision_&&policy_.valid(factory_)&&(!edgeRate_||acceptsRate(edgeRate_));}
    bool matchesConfiguration(const PumpCalibration& factory,uint32_t factoryRevision,unsigned edgeRate)const{return configured()&&factoryRevision_==factoryRevision&&acceptsRate(edgeRate)&&sameBaseline(factory_,factory)&&(!observationModel()||observationModel()->edgeRate==edgeRate);}
    uint32_t generation()const{return generation_;}
    bool canRollback()const{return !uncertain_&&generation_&&generation_!=UINT32_MAX&&!pending_.revision&&(active_.revision||previous_.revision);}
    uint32_t observationRevision()const{return !uncertain_&&active_.revision?active_.revision:factoryRevision_;}
    bool recoveryRequired()const{return uncertain_;}
    uint32_t highestRevision()const{return high_;}
    uint32_t pendingRevision()const{return pending_.revision;}
    const Model* observationModel()const{return !uncertain_&&active_.revision?&active_:nullptr;}
    // Exclusive local maintenance owner: publish only after journal readback.
    // Ambiguous I/O latches factory observation fallback until boot recovery.
    template<class Journal,class Io> JournalResult changeDurably(Journal& journal,Io& io,CalibrationChange change,uint32_t expected,uint32_t revision,const ReviewPermit& review,const MaintenanceStoragePermit& storage){
        if(!review.allowed()||!storage.allowed())return JournalResult::Busy;
        if(uncertain_)return JournalResult::Conflict;
        PumpCalibrationRegistry next(*this);bool ok=false;
        switch(change){case CalibrationChange::Approve:ok=next.approve(expected,revision,review);break;case CalibrationChange::Rollback:ok=!revision&&next.rollback(expected,review);break;case CalibrationChange::Factory:ok=!revision&&next.factory(expected,review);break;}
        if(!ok)return JournalResult::Conflict;
        const auto result=journal.commit(io,next,storage);
        if(result==JournalResult::Ok||result==JournalResult::Unchanged){active_=next.active_;previous_=next.previous_;pending_=next.pending_;high_=next.high_;generation_=next.generation_;}
        else if(result==JournalResult::IoError||result==JournalResult::VerifyFailed||result==JournalResult::Conflict)uncertain_=true;
        return result;
    }
    bool stage(uint32_t expected,const WizardCaptureService& service,const ReviewPermit& permit){
        if(uncertain_||!configured()||!permit.allowed()||expected!=generation_||pending_.revision)return false;
        const auto* candidate=service.reviewedCandidate(policy_);
        if(!candidate||!service.comparisonMatches(observationRevision(),observationModel())||!compatible(*candidate)||candidate->revision<=high_)return false;
        pending_=*candidate;return true;
    }
    bool approve(uint32_t expected,uint32_t revision,const ReviewPermit& permit){
        if(uncertain_||!permit.allowed()||expected!=generation_||generation_==UINT32_MAX||!revision||pending_.revision!=revision||revision<=high_||!compatible(pending_))return false;
        previous_=active_;active_=pending_;pending_={};high_=revision;++generation_;return true;
    }
    bool discard(uint32_t expected,uint32_t revision,const ReviewPermit& permit){if(uncertain_||!permit.allowed()||expected!=generation_||!revision||revision!=pending_.revision)return false;pending_={};return true;}
    bool rollback(uint32_t expected,const ReviewPermit& permit){
        if(uncertain_||!permit.allowed()||expected!=generation_||!generation_||generation_==UINT32_MAX||pending_.revision||(!active_.revision&&!previous_.revision))return false;
        std::swap(active_,previous_);++generation_;return true;
    }
    bool factory(uint32_t expected,const ReviewPermit& permit){
        if(uncertain_||!permit.allowed()||expected!=generation_||generation_==UINT32_MAX||pending_.revision||!active_.revision)return false;
        previous_=active_;active_={};++generation_;return true;
    }
    // Immutable observation only, exact legacy fallback outside learned
    // unloaded domain. A numeric result is not permission to use it for control.
    bool observe(const Run& run,Summary& out)const{out={};return configured()&&acceptsRate(run.initial.edgeRate)&&replay(run,factory_,policy_,out,observationModel());}
    bool encode(Image& out)const{
        if(uncertain_||!configured())return false;
        out.fill(0);Writer w{out.data()};w.u32(0x31435047u);w.u32(generation_);w.u32(high_);w.u32(factoryRevision_);write(w,active_);write(w,previous_);w.u32(ProfileLibrary::checksum(out.data(),ImageSize-4));return w.pos==ImageSize;
    }
    bool inspect(const uint8_t* in,size_t n,uint32_t& generation)const{Model a{},b{};uint32_t high=0;return decode(in,n,generation,high,a,b);}
    bool restore(const uint8_t* in,size_t n){
        if(uncertain_||generation_||pending_.revision)return false; // boot only
        Model a{},b{};uint32_t gen=0,high=0;if(!decode(in,n,gen,high,a,b))return false;
        active_=a;previous_=b;generation_=gen;high_=high;return true;
    }
private:
    static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559,"Binary64 required");
    bool compatible(const Model& m)const{return m.valid(policy_)&&m.baselineRevision==factoryRevision_&&acceptsRate(m.edgeRate)&&sameBaseline(m.baseline,factory_);}
    struct Writer {uint8_t* p;size_t pos=0;void u32(uint32_t v){for(unsigned i=0;i<4;++i)p[pos++]=uint8_t(v>>(i*8));}void u64(uint64_t v){u32(uint32_t(v));u32(uint32_t(v>>32));}void f64(double v){uint64_t u;std::memcpy(&u,&v,8);u64(u);}};
    struct Reader {const uint8_t* p;size_t pos=0;uint32_t u32(){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[pos++])<<(i*8);return v;}uint64_t u64(){uint64_t v=u32();return v|(uint64_t(u32())<<32);}double f64(){auto u=u64();double v;std::memcpy(&v,&u,8);return v;}};
    static void write(Writer& w,const Model& m){
        if(!m.revision){w.pos+=RecordBytes;return;}
        w.u32(m.revision);w.u32(uint32_t(m.count));w.u32(m.edgeRate);w.u32(m.baseline.mainsHz);
        w.u64(m.lastTrainingId);w.u64(m.lastTrainingEnd);w.f64(m.lowPressure);w.f64(m.highPressure);
        for(size_t i=0;i<MaxKnots;++i){w.f64(i<m.count?m.knots[i].rate:0);w.f64(i<m.count?m.knots[i].factor:0);}
        // Bind the legacy coefficient and pressure limits exactly without
        // doubling stored model size; immutable configuration is verified.
        uint32_t bits=0;std::memcpy(&bits,&m.baseline.zeroFlowPerClick,4);w.u32(bits);
        std::memcpy(&bits,&m.baseline.minPressure,4);w.u32(bits);std::memcpy(&bits,&m.baseline.maxPressure,4);w.u32(bits);
    }
    bool read(Reader& r,Model& m)const{
        const size_t start=r.pos;const uint32_t revision=r.u32();if(!revision){for(size_t i=4;i<RecordBytes;++i)if(r.p[start+i])return false;r.pos=start+RecordBytes;m={};return true;}
        m={};m.revision=revision;m.baselineRevision=factoryRevision_;m.baseline=factory_;m.count=r.u32();m.edgeRate=r.u32();if(r.u32()!=factory_.mainsHz)return false;
        m.lastTrainingId=r.u64();m.lastTrainingEnd=r.u64();m.lowPressure=r.f64();m.highPressure=r.f64();
        for(size_t i=0;i<MaxKnots;++i){const double rate=r.f64(),factor=r.f64();if(i<m.count)m.knots[i]={rate,factor};else if(rate!=0||factor!=0)return false;}
        uint32_t bits=0;std::memcpy(&bits,&factory_.zeroFlowPerClick,4);if(r.u32()!=bits)return false;std::memcpy(&bits,&factory_.minPressure,4);if(r.u32()!=bits)return false;std::memcpy(&bits,&factory_.maxPressure,4);if(r.u32()!=bits)return false;
        return r.pos==start+RecordBytes&&compatible(m);
    }
    bool decode(const uint8_t* in,size_t n,uint32_t& gen,uint32_t& high,Model& a,Model& b)const{
        if(!configured()||!in||n!=ImageSize)return false;
        Reader crc{in+n-4};if(crc.u32()!=ProfileLibrary::checksum(in,n-4))return false;
        Reader r{in};if(r.u32()!=0x31435047u)return false;const auto g=r.u32(),h=r.u32();if(r.u32()!=factoryRevision_||h<factoryRevision_||(!g&&h!=factoryRevision_))return false;
        if(!read(r,a)||!read(r,b)||a.revision>h||b.revision>h||(a.revision&&a.revision==b.revision)||(!g&&(a.revision||b.revision)))return false;
        gen=g;high=h;return true;
    }
    const PumpCalibration factory_;const Policy policy_;const uint32_t factoryRevision_;const unsigned edgeRate_;uint32_t generation_=0,high_=0;Model active_{},previous_{},pending_{};bool uncertain_=false;
};
// A/B journal reuses the existing slot IO contract. The caller must provide
// a separate pair of slots, exclusive service ownership and a qualified
// maintenance window. No auto-save. No actual filesystem is launched.
class PumpCalibrationJournal {
public:
    template<class Io> JournalResult boot(Io& io,PumpCalibrationRegistry& registry,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_||registry.generation()||registry.pendingRevision())return JournalResult::Busy;
        auto a=inspect(io,registry,0),b=inspect(io,registry,1);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;ready_=true;return JournalResult::Empty;}
        if(a.valid&&b.valid&&a.generation==b.generation){auto m=io.matches(0,buffer_.data(),buffer_.size());if(m!=SlotMatch::Equal)return m==SlotMatch::IoError?JournalResult::IoError:JournalResult::Conflict;}
        const int chosen=a.valid&&(!b.valid||a.generation>=b.generation)?0:1;const auto expected=chosen==0?a:b;
        auto c=inspect(io,registry,chosen);if(c.status==SlotRead::IoError)return JournalResult::IoError;if(!c.valid||c.generation!=expected.generation||!registry.restore(buffer_.data(),buffer_.size()))return JournalResult::Corrupt;
        active_=chosen;generation_=c.generation;ready_=true;return JournalResult::Ok;
    }
    template<class Io> JournalResult commit(Io& io,const PumpCalibrationRegistry& registry,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready_)return JournalResult::Unavailable;
        if(registry.pendingRevision()||registry.generation()<generation_||!registry.encode(buffer_))return JournalResult::Conflict;
        if(active_>=0&&registry.generation()==generation_){auto m=io.matches(active_,buffer_.data(),buffer_.size());return m==SlotMatch::Equal?JournalResult::Unchanged:m==SlotMatch::IoError?JournalResult::IoError:JournalResult::Conflict;}
        const int dest=active_==0?1:0;if(!io.write(dest,buffer_.data(),buffer_.size()))return JournalResult::IoError;
        auto m=io.matches(dest,buffer_.data(),buffer_.size());if(m!=SlotMatch::Equal)return m==SlotMatch::IoError?JournalResult::IoError:JournalResult::VerifyFailed;
        active_=dest;generation_=registry.generation();return JournalResult::Ok;
    }
private:
    struct Entry {SlotRead status=SlotRead::Invalid;uint32_t generation=0;bool valid=false;};
    template<class Io> Entry inspect(Io& io,const PumpCalibrationRegistry& registry,int slot){Entry e;size_t n=0;e.status=io.read(slot,buffer_.data(),buffer_.size(),n);e.valid=e.status==SlotRead::Ok&&registry.inspect(buffer_.data(),n,e.generation);return e;}
    PumpCalibrationRegistry::Image buffer_{};uint32_t generation_=0;int active_=-1;bool ready_=false;
};
}
