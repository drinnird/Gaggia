#pragma once
// Single service-owner credential primitives. No listener, storage, actuator,
// local provisioning UI or production timing claims. Hmac must implement
// begin(key,n), sign(data,n,out32), end() (including failure cleanup).
#include "WebSession.h"
#include <algorithm>
#include <limits>
namespace gaggia::target {
using PasswordBytes = std::array<uint8_t,32>;
inline void wipePasswordBytes(PasswordBytes& b){volatile uint8_t* p=b.data();for(size_t i=0;i<b.size();++i)p[i]=0;}
inline bool passwordEqual(const PasswordBytes& a,const PasswordBytes& b){volatile unsigned diff=0;for(size_t i=0;i<a.size();++i)diff=diff|unsigned(a[i]^b[i]);return diff==0;}
inline bool passwordZero(const PasswordBytes& b){return passwordEqual(b,PasswordBytes{});}
struct PasswordRecord {
    static constexpr uint32_t Version=1,MinRounds=600000,MaxRounds=1000000;
    uint32_t version=0,rounds=0;PasswordBytes salt{},digest{};
    bool valid()const{return version==Version&&rounds>=MinRounds&&rounds<=MaxRounds&&!passwordZero(salt)&&!passwordZero(digest);}
};
// Explicit, fixed-size byte encoding; no native struct padding/endian reliance.
// This is a verifier, not authenticated storage. Never include in recipe exports.
using PasswordImage=std::array<uint8_t,72>;
inline bool encodePasswordRecord(const PasswordRecord& r,PasswordImage& out){
    out={};if(!r.valid())return false;
    for(unsigned i=0;i<4;++i){out[i]=uint8_t(r.version>>(8*i));out[4+i]=uint8_t(r.rounds>>(8*i));}
    std::copy(r.salt.begin(),r.salt.end(),out.begin()+8);std::copy(r.digest.begin(),r.digest.end(),out.begin()+40);return true;
}
inline bool decodePasswordRecord(const uint8_t* p,size_t n,PasswordRecord& out){
    out={};if(!p||n!=72)return false;PasswordRecord r{};
    for(unsigned i=0;i<4;++i){r.version|=uint32_t(p[i])<<(8*i);r.rounds|=uint32_t(p[4+i])<<(8*i);}
    std::copy_n(p+8,32,r.salt.begin());std::copy_n(p+40,32,r.digest.begin());
    if(!r.valid()){wipePasswordBytes(r.digest);return false;}out=r;wipePasswordBytes(r.digest);return true;
}
// PBKDF2-HMAC-SHA256, 32-byte output (one PBKDF2 block). Uses the supplied
// cryptographic library's HMAC, not a custom SHA or HMAC. Work is sliced so
// a future low-priority service can yield between slices. Slice cost must be
// measured on target; it is not an elapsed-time guarantee.
struct PasswordJobPolicy {uint32_t rounds=PasswordRecord::MinRounds;};
enum class PasswordWork:uint8_t {Idle,Pending,Done,Failed};
template<class Hmac> class PasswordJob {
public:
    static constexpr unsigned MaxSlice=128;
    static constexpr size_t MaxPasswordBytes=128;
    PasswordJob()=default;~PasswordJob(){cancel();}
    PasswordJob(const PasswordJob&)=delete;PasswordJob& operator=(const PasswordJob&)=delete;
    bool begin(std::string_view password,const PasswordBytes& salt,PasswordJobPolicy policy){
        if(state_!=PasswordWork::Idle)return false;
        if(password.empty()||password.size()>MaxPasswordBytes||passwordZero(salt)||policy.rounds<PasswordRecord::MinRounds||policy.rounds>PasswordRecord::MaxRounds)return false;
        if(!hmac_.begin(reinterpret_cast<const uint8_t*>(password.data()),password.size())){hmac_.end();return false;}
        salt_=salt;rounds_=policy.rounds;done_=0;state_=PasswordWork::Pending;return true;
    }
    PasswordWork step(unsigned budget){
        if(state_!=PasswordWork::Pending)return state_;
        budget=std::min(budget,MaxSlice);
        while(budget--&&done_<rounds_){
            PasswordBytes next{};bool ok=false;
            if(!done_){std::array<uint8_t,36> initial{};std::copy(salt_.begin(),salt_.end(),initial.begin());initial[35]=1;ok=hmac_.sign(initial.data(),initial.size(),next.data());}
            else ok=hmac_.sign(u_.data(),u_.size(),next.data());
            if(!ok){wipePasswordBytes(next);cancel();state_=PasswordWork::Failed;return state_;}
            u_=next;for(size_t i=0;i<u_.size();++i)digest_[i]^=next[i];wipePasswordBytes(next);++done_;
        }
        if(done_==rounds_){hmac_.end();wipePasswordBytes(u_);state_=PasswordWork::Done;}
        return state_;
    }
    bool take(PasswordBytes& out){out={};if(state_!=PasswordWork::Done)return false;out=digest_;cancel();return true;}
    void cancel(){hmac_.end();wipePasswordBytes(u_);wipePasswordBytes(digest_);wipePasswordBytes(salt_);rounds_=done_=0;state_=PasswordWork::Idle;}
    uint32_t completedRounds()const{return done_;}
private:
    Hmac hmac_{};PasswordBytes salt_{},u_{},digest_{};uint32_t rounds_=0,done_=0;PasswordWork state_=PasswordWork::Idle;
};
// Local provisioning only. Caller provides independently qualified entropy and
// authenticates local provisioning access. No password is persisted. The
// provisional minimum is 15 bytes; a production provisioning UI must enforce
// a suitable passphrase policy, including Unicode character count.
template<class Hmac> class LocalPasswordProvision {
public:
    bool begin(std::string_view password,uint32_t rounds,WebEntropy entropy,void* context){
        if(active_||password.size()<15||password.size()>PasswordJob<Hmac>::MaxPasswordBytes||!entropy||rounds<PasswordRecord::MinRounds||rounds>PasswordRecord::MaxRounds)return false;
        PasswordBytes salt{};if(!entropy(context,salt.data(),salt.size())||passwordZero(salt))return false;
        if(!job_.begin(password,salt,{rounds}))return false;
        record_={PasswordRecord::Version,rounds,salt,{}};active_=true;return true;
    }
    PasswordWork step(unsigned budget){if(!active_)return PasswordWork::Idle;const auto work=job_.step(budget);if(work==PasswordWork::Failed)cancel();return work;}
    bool take(PasswordRecord& out){out={};if(!active_||!job_.take(record_.digest))return false;if(!record_.valid()){cancel();return false;}out=record_;cancel();return true;}
    void cancel(){job_.cancel();wipePasswordBytes(record_.digest);record_={};active_=false;}
    ~LocalPasswordProvision(){cancel();}
private:PasswordJob<Hmac> job_;PasswordRecord record_{};bool active_=false;
};
struct OwnerLoginPolicy {std::string_view authority{},origin{};uint64_t attemptWindowUs=0,jobLifetimeUs=0;uint32_t attempts=0;};
struct LoginStart {unsigned status=503;uint32_t ticket=0;};
// One owner account; no request-supplied role. Only trusted local code can
// install a verifier. Only the transport owner can retain the internal
// pending ticket; never expose it as an unauthenticated polling endpoint.
template<class Hmac> class OwnerLogin {
public:
    OwnerLogin(WebSessions& sessions,OwnerLoginPolicy policy):sessions_(sessions),policy_(policy){}
    OwnerLogin(const OwnerLogin&)=delete;OwnerLogin& operator=(const OwnerLogin&)=delete;
    ~OwnerLogin(){clear();}
    bool ready()const{return record_.valid()&&policyValid()&&!clockFailed_;}
    bool installLocal(const PasswordRecord& record){if(!record.valid())return false;clear();record_=record;return true;}
    void clear(){abort();wipePasswordBytes(record_.digest);record_={};sessions_.revokeAll();}
    LoginStart start(bool tls,std::string_view authority,std::string_view origin,std::string_view password,uint64_t now){
        if(!advance(now)||!record_.valid()||!policyValid())return {503,0};
#if defined(GAGGIA_OPERATIONAL_HTTP)
        if(!tls){if(origin.empty()||!sessions_.allowsDashboard(authority,origin,true))return {403,0};}
        else
#endif
        if(!tls||authority!=policy_.authority||origin!=policy_.origin)return {403,0};
        if(ticket_||used_>=policy_.attempts)return {429,0};
        ++used_;
        if(password.empty()||password.size()>PasswordJob<Hmac>::MaxPasswordBytes)return {401,0};
        if(sequence_==std::numeric_limits<uint32_t>::max()||!job_.begin(password,record_.salt,{record_.rounds}))return {503,0};
        plaintext_=!tls;ticket_=++sequence_;started_=now;return {202,ticket_};
    }
    unsigned poll(uint32_t ticket,uint64_t now,unsigned budget,WebEntropy entropy,void* context,WebCredentials& out){
        out={};if(!advance(now))return 503;if(!ticket||ticket!=ticket_)return 404;
        const auto work=job_.step(budget);
        if(work==PasswordWork::Pending)return 202;
        PasswordBytes result{};const bool taken=work==PasswordWork::Done&&job_.take(result);const bool match=taken&&passwordEqual(result,record_.digest);wipePasswordBytes(result);abort();
        if(!taken)return 503;
        if(!match)return 401;
        // The only issuance path here follows a completed, matching KDF.
        return sessions_.issueAfterAuthentication(now,true,entropy,context,out,plaintext_)?201:503;
    }
    bool cancel(uint32_t ticket){if(!ticket||ticket!=ticket_)return false;abort();return true;}
private:
    bool policyValid()const{return !policy_.authority.empty()&&policy_.authority.size()<=128&&policy_.origin.size()==8+policy_.authority.size()&&policy_.origin.substr(0,8)=="https://"&&policy_.origin.substr(8)==policy_.authority&&policy_.attempts&&policy_.attemptWindowUs&&policy_.jobLifetimeUs;}
    bool advance(uint64_t now){
        if(clockFailed_)return false;
        if(clockStarted_&&now<last_){abort();sessions_.revokeAll();clockFailed_=true;return false;}
        if(!clockStarted_||now-window_>=policy_.attemptWindowUs){window_=now;used_=0;}
        clockStarted_=true;last_=now;if(ticket_&&now-started_>=policy_.jobLifetimeUs)abort();return true;
    }
    void abort(){job_.cancel();ticket_=0;started_=0;}
    WebSessions& sessions_;const OwnerLoginPolicy policy_;PasswordJob<Hmac> job_;PasswordRecord record_{};uint64_t last_=0,window_=0,started_=0;uint32_t used_=0,sequence_=0,ticket_=0;bool clockStarted_=false,clockFailed_=false,plaintext_=false;
};
}
