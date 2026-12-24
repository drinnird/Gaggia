#pragma once
// Acquisition-only USB import. No actuator task, HTTP route or secrets in logs.
#if defined(ARDUINO_ARCH_ESP32)
#include <LittleFS.h>
#include "../../target/LocalEnrollmentJournal.h"
#include "../../target/ProfileSlotIo.h"
#include "../../target/DeliveryEvidenceImport.h"
namespace gaggia::target {
JournalResult restoreLocalEnrollment(const StoredEnrollmentInput*,const BootStoragePermit&,EnrollmentPlaintext&);
class LocalUsbImport {
public:
    bool active()const{return kind_!=Kind::None;}
    // Factory-interface USB only: replace Wi-Fi fields, retain identity and verifier.
    bool updateWifi(std::string_view fields,JournalResult(*restore)(const StoredEnrollmentInput*,const BootStoragePermit&,EnrollmentPlaintext&)=restoreLocalEnrollment){
        if(active())return false;
        const auto sep=fields.find(' ');if(sep==std::string_view::npos)return false;
        const auto sh=fields.substr(0,sep),ph=fields.substr(sep+1);
        if(sh.empty()||sh.size()>64||sh.size()%2||ph.size()<16||ph.size()>126||ph.size()%2)return false;
        std::array<char,32> ssid{};std::array<char,63> pass{};
        const auto decode=[](std::string_view hex,char* out){for(size_t i=0;i<hex.size();i+=2){const int a=digit(hex[i]),b=digit(hex[i+1]);if(a<0||b<0)return false;out[i/2]=char(a*16+b);}return true;};
        bool ok=false;
        if(decode(sh,ssid.data())&&decode(ph,pass.data())){
            const BootStoragePermit permit{true,true,true};
            auto plain=std::unique_ptr<EnrollmentPlaintext>(new(std::nothrow) EnrollmentPlaintext);
            auto record=std::unique_ptr<StoredEnrollmentPayload>(new(std::nothrow) StoredEnrollmentPayload);StoredEnrollmentInput in{};
            if(plain&&record&&restore(nullptr,permit,*plain)==JournalResult::Ok&&record->decodeAuthenticated(plain->data(),plain->Size,true,in,
#if defined(GAGGIA_OPERATIONAL_HTTP)
                true
#else
                false
#endif
            )){
                in.offline=false;in.ssid={ssid.data(),sh.size()/2};in.wifiPassword={pass.data(),ph.size()/2};
                ok=restore(&in,permit,*plain)==JournalResult::Ok;
            }
            wipePasswordBytes(in.verifier.digest);wipePasswordBytes(in.verifier.salt);
        }
        volatile char* v=pass.data();for(size_t i=0;i<pass.size();++i)v[i]=0;return ok;
    }
    void cancel(){if(bytes_){volatile uint8_t* p=bytes_.get();for(size_t i=0;i<size_;++i)p[i]=0;}bytes_.reset();used_=size_=0;kind_=Kind::None;}
    ~LocalUsbImport(){cancel();}
    // Explicitly separate local data import from machine review/approval.
    // All calls require the acquisition-only image and released switches.
    bool handle(std::string_view line,bool allowed,bool allowNetworkIdentity=false){
        if(line.substr(0,6)!="LOCAL ")return false;
        if(line=="LOCAL CANCEL"){cancel();reply("cancelled");return true;}
        if(!allowed){cancel();reply("denied");return true;}
        // Never format automatically during boot or identity import. An explicit local
        // request is accepted only on an unmountable filesystem; this may erase
        // corrupt data, so the workstation requires an explicit destructive confirmation.
        if(line=="LOCAL FS STATUS"){if(active()){reply("busy");return true;}reply(LittleFS.begin(false)?"filesystem_ready":"filesystem_unavailable");return true;}
        if(line=="LOCAL FS INIT ERASE"){
            if(active()){reply("busy");return true;}
            if(LittleFS.begin(false)){reply("filesystem_ready");return true;}
            reply(LittleFS.begin(true)?"filesystem_initialized":"filesystem_unavailable");return true;
        }
        if(line=="LOCAL IDENTITY"){begin(Kind::Identity,StoredEnrollmentPayload::Size);return true;}
        if(line.substr(0,15)=="LOCAL DELIVERY "){
            size_t n=0;const auto v=line.substr(15);if(v.empty()||v.size()>6){reply("invalid_size");return true;}
            for(char c:v){if(c<'0'||c>'9'){reply("invalid_size");return true;}n=n*10+size_t(c-'0');}
            if(n<8||n>DeliveryEvidenceImport::MaxSize){reply("invalid_size");return true;}begin(Kind::Delivery,n);return true;
        }
        if(line.substr(0,11)=="LOCAL DATA "){
            const auto hex=line.substr(11);if(!active()||hex.empty()||hex.size()%2||hex.size()/2>size_-used_){cancel();reply("invalid_chunk");return true;}
            for(size_t i=0;i<hex.size();i+=2){int a=digit(hex[i]),b=digit(hex[i+1]);if(a<0||b<0){cancel();reply("invalid_chunk");return true;}bytes_[used_++]=uint8_t(a*16+b);}reply("chunk");return true;
        }
        if(line=="LOCAL COMMIT"){
            if(!active()||used_!=size_){cancel();reply("incomplete");return true;}
            bool ok=false;
            if(kind_==Kind::Identity){
                auto decoded=std::unique_ptr<StoredEnrollmentPayload>(new(std::nothrow) StoredEnrollmentPayload);auto output=std::unique_ptr<EnrollmentPlaintext>(new(std::nothrow) EnrollmentPlaintext);StoredEnrollmentInput in{};
                if(decoded&&output&&decoded->decodeAuthenticated(bytes_.get(),size_,true,in)&&(in.offline||allowNetworkIdentity)){
                    // Never overwrite existing owner identity on a routine import.
                    const BootStoragePermit permit{true,true,true};
                    if(restoreLocalEnrollment(nullptr,permit,*output)==JournalResult::Empty)ok=restoreLocalEnrollment(&in,permit,*output)==JournalResult::Ok;
                }
                wipePasswordBytes(in.verifier.digest);wipePasswordBytes(in.verifier.salt);
            }else{
                DeliveryEvidenceImport decoded;ProfileSlotIo io("/littlefs/delivery-import.bin","/littlefs/delivery-import-unused.bin");
                ok=decoded.decode(bytes_.get(),size_)&&io.write(0,bytes_.get(),size_)&&io.matches(0,bytes_.get(),size_)==SlotMatch::Equal;
            }
            cancel();reply(ok?"imported_not_qualified":"import_failed");return true;
        }
        reply("unknown_command");return true;
    }
private:
    enum class Kind {None,Identity,Delivery};Kind kind_=Kind::None;
    std::unique_ptr<uint8_t[]> bytes_;size_t size_=0,used_=0;
    static int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
    static void reply(const char* s){Serial.printf("{\"local_import\":\"%s\"}\n",s);}
    void begin(Kind k,size_t n){if(active()){reply("busy");return;}if(!LittleFS.begin(false)){reply("filesystem_unavailable");return;}bytes_.reset(new(std::nothrow) uint8_t[n]);if(!bytes_){reply("memory_unavailable");return;}size_=n;used_=0;kind_=k;reply("ready");}
};
}
#endif
