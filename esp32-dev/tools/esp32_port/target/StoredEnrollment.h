#pragma once
// Plaintext IN-MEMORY payload only. Not a disk format or authentication layer.
// A future independently qualified protected store must authenticate, decrypt,
// bind to this device and reject rollback before exposing a decoded record.
// No plaintext file, automatic provisioning, or flash authority is provided.
#include "LocalEnrollment.h"
namespace gaggia::target {
struct StoredEnrollmentInput {
    std::string_view ssid{},wifiPassword{};
    const uint8_t* cert=nullptr;size_t certLen=0;
    const uint8_t* key=nullptr;size_t keyLen=0;
    PasswordRecord verifier{};
    bool offline=false; // version 2: identity retained, no Wi-Fi credentials
    bool httpOnly=false; // versions 3/4: native local HTTP, no DER/verifier
};
inline bool validStoredEnrollment(const StoredEnrollmentInput& in,bool allowHttpOnly=false){
    if(in.httpOnly)return allowHttpOnly&&!in.cert&&!in.certLen&&!in.key&&!in.keyLen&&!in.verifier.version&&!in.verifier.rounds&&passwordZero(in.verifier.salt)&&passwordZero(in.verifier.digest)&&
        (in.offline?(in.ssid.empty()&&in.wifiPassword.empty()):validStationCredentials(in.ssid,in.wifiPassword));
    const bool identity=in.cert&&in.certLen&&in.certLen<=4096&&in.key&&in.keyLen&&in.keyLen<=1024&&in.verifier.valid();
    return identity&&(in.offline?(in.ssid.empty()&&in.wifiPassword.empty()):validEnrollmentNetwork(in.ssid,in.wifiPassword,in.cert,in.certLen,in.key,in.keyLen));
}
// Fixed canonical layout, explicit sizes and byte order, no owner passphrase.
// Noncopyable so plaintext buffers cannot be accidentally duplicated by value.
class StoredEnrollmentPayload {
public:
    static constexpr size_t Size=12+32+63+4096+1024+72;
    StoredEnrollmentPayload()=default;
    StoredEnrollmentPayload(const StoredEnrollmentPayload&)=delete;
    StoredEnrollmentPayload& operator=(const StoredEnrollmentPayload&)=delete;
    ~StoredEnrollmentPayload(){wipe();}
    const uint8_t* data()const{return bytes_.data();}
    bool encode(const StoredEnrollmentInput& in,bool allowHttpOnly=false){
        // Inputs must not alias this payload. Failure always clears it.
        wipe();if(!validStoredEnrollment(in,allowHttpOnly))return false;
        bytes_[0]='G';bytes_[1]='C';bytes_[2]='F';bytes_[3]=in.httpOnly?(in.offline?4:3):(in.offline?2:1);
        bytes_[4]=uint8_t(in.ssid.size());bytes_[5]=uint8_t(in.wifiPassword.size());
        bytes_[6]=uint8_t(in.certLen);bytes_[7]=uint8_t(in.certLen>>8);
        bytes_[8]=uint8_t(in.keyLen);bytes_[9]=uint8_t(in.keyLen>>8);
        if(!in.ssid.empty())std::memcpy(bytes_.data()+12,in.ssid.data(),in.ssid.size());
        if(!in.wifiPassword.empty())std::memcpy(bytes_.data()+44,in.wifiPassword.data(),in.wifiPassword.size());
        if(in.httpOnly)return true; // canonical zero DER and verifier fields
        std::memcpy(bytes_.data()+107,in.cert,in.certLen);
        std::memcpy(bytes_.data()+4203,in.key,in.keyLen);
        PasswordImage image{};if(!encodePasswordRecord(in.verifier,image)){wipe();return false;}
        std::memcpy(bytes_.data()+5227,image.data(),image.size());
        volatile uint8_t* p=image.data();for(size_t i=0;i<image.size();++i)p[i]=0;
        return true;
    }
    // Only a separate authenticated storage boundary can establish trust.
    // Output views borrow this object; they expire at wipe/destruction.
    bool decodeAuthenticated(const uint8_t* src,size_t n,bool authenticated,StoredEnrollmentInput& out,bool allowHttpOnly=false){
        wipePasswordBytes(out.verifier.digest);wipePasswordBytes(out.verifier.salt);out={};
        wipe();if(!authenticated||!src||n!=Size)return false;
        // src must not alias this payload.
        std::memcpy(bytes_.data(),src,n);
        const auto& b=bytes_;const size_t s=b[4],w=b[5],c=size_t(b[6])|(size_t(b[7])<<8),k=size_t(b[8])|(size_t(b[9])<<8);
        const bool http=b[3]==3||b[3]==4;
        if(b[0]!='G'||b[1]!='C'||b[2]!='F'||(b[3]!=1&&b[3]!=2&&!(allowHttpOnly&&http))||b[10]||b[11]||s>32||w>63||c>4096||k>1024||
           !zero(12+s,44)||!zero(44+w,107)||!zero(107+c,4203)||!zero(4203+k,5227)||
           (http?(c||k||!zero(5227,Size)):!decodePasswordRecord(b.data()+5227,72,out.verifier))){wipe();return false;}
        out.ssid={reinterpret_cast<const char*>(b.data()+12),s};out.wifiPassword={reinterpret_cast<const char*>(b.data()+44),w};
        out.offline=b[3]==2||b[3]==4;out.httpOnly=http;
        if(!http){out.cert=b.data()+107;out.certLen=c;out.key=b.data()+4203;out.keyLen=k;}
        if(!validStoredEnrollment(out,allowHttpOnly)){wipePasswordBytes(out.verifier.digest);wipePasswordBytes(out.verifier.salt);out={};wipe();return false;}
        return true;
    }
    void wipe(){volatile uint8_t* p=bytes_.data();for(size_t i=0;i<bytes_.size();++i)p[i]=0;}
private:
    bool zero(size_t from,size_t to)const{for(;from<to;++from)if(bytes_[from])return false;return true;}
    std::array<uint8_t,Size> bytes_{};
};
}
