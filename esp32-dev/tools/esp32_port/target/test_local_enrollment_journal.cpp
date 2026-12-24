#include "LocalEnrollmentJournal.h"
#include <cassert>
#include <vector>
#include <iostream>
using namespace gaggia::target;
struct Io {
    std::vector<uint8_t> slots[2];bool fail=false;
    SlotRead read(int i,uint8_t* out,size_t cap,size_t& n){n=slots[i].size();if(!n)return SlotRead::Missing;if(n>cap)return SlotRead::Invalid;std::memcpy(out,slots[i].data(),n);return SlotRead::Ok;}
    bool write(int i,const uint8_t* p,size_t n){slots[i].assign(p,p+(fail?n/2:n));return !fail;}
    SlotMatch matches(int i,const uint8_t* p,size_t n){return slots[i].size()==n&&!std::memcmp(slots[i].data(),p,n)?SlotMatch::Equal:SlotMatch::Different;}
};
int main(){
    Io io;BootStoragePermit permit{true,true,true};EnrollmentPlaintext out;StoredEnrollmentPayload decoded;StoredEnrollmentInput restored{};
    assert(LocalEnrollmentJournal::access(io,permit,nullptr,out)==JournalResult::Empty);
    uint8_t cert[]={1,2},key[]={3,4};PasswordRecord verifier{1,600000,{},{}};verifier.salt[0]=1;verifier.digest[0]=2;
    StoredEnrollmentInput record{{},{},cert,sizeof cert,key,sizeof key,verifier,true};
    assert(LocalEnrollmentJournal::access(io,permit,&record,out)==JournalResult::Ok);
    record.ssid="Example";record.wifiPassword="local-test-pass";record.offline=false;
    assert(LocalEnrollmentJournal::access(io,permit,&record,out)==JournalResult::Ok);
    assert(LocalEnrollmentJournal::access(io,permit,nullptr,out)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored)&&!restored.offline&&restored.ssid=="Example");
    record.offline=true;record.ssid={};record.wifiPassword={};io.fail=true;
    assert(LocalEnrollmentJournal::access(io,permit,&record,out)==JournalResult::IoError);
    assert(LocalEnrollmentJournal::access(io,permit,nullptr,out)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored)&&!restored.offline);
    io.fail=false;assert(LocalEnrollmentJournal::access(io,permit,&record,out)==JournalResult::Ok);
    assert(LocalEnrollmentJournal::access(io,permit,nullptr,out)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored)&&restored.offline&&restored.ssid.empty()&&restored.verifier.valid());
    assert(LocalEnrollmentJournal::access(io,BootStoragePermit{},&record,out)==JournalResult::Busy);
    Io native;StoredEnrollmentInput http{};http.httpOnly=true;http.offline=true;
    assert(!validStoredEnrollment(http)&&validStoredEnrollment(http,true));
    assert(LocalEnrollmentJournal::access(native,permit,&http,out)==JournalResult::Corrupt);
    assert(LocalEnrollmentJournal::access(native,permit,nullptr,out,true)==JournalResult::Empty);
    assert(LocalEnrollmentJournal::access(native,permit,&http,out,true)==JournalResult::Ok);
    assert(!decoded.decodeAuthenticated(out.data(),out.Size,true,restored));
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored,true)&&restored.offline&&restored.httpOnly&&!restored.cert&&!restored.key&&!restored.verifier.valid());
    http.offline=false;http.ssid="Native HTTP";http.wifiPassword="local-test-pass";
    assert(LocalEnrollmentJournal::access(native,permit,&http,out,true)==JournalResult::Ok);
    assert(LocalEnrollmentJournal::access(native,permit,nullptr,out,true)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored,true)&&restored.httpOnly&&!restored.offline&&restored.ssid=="Native HTTP");
    assert(!decoded.decodeAuthenticated(out.data(),out.Size,false,restored,true));
    std::array<uint8_t,StoredEnrollmentPayload::Size> malformed{};
    std::memcpy(malformed.data(),out.data(),malformed.size());malformed[5227]=1;
    assert(!decoded.decodeAuthenticated(malformed.data(),malformed.size(),true,restored,true));
    http.offline=true;http.ssid={};http.wifiPassword={};native.fail=true;
    assert(LocalEnrollmentJournal::access(native,permit,&http,out,true)==JournalResult::IoError);
    assert(LocalEnrollmentJournal::access(native,permit,nullptr,out,true)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored,true)&&!restored.offline);
    native.fail=false;assert(LocalEnrollmentJournal::access(native,permit,&http,out,true)==JournalResult::Ok);
    assert(LocalEnrollmentJournal::access(native,permit,nullptr,out,true)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored,true)&&restored.offline);
    assert(LocalEnrollmentJournal::access(native,BootStoragePermit{},&http,out,true)==JournalResult::Busy);
    // Existing TLS identity records remain readable in native mode without migration.
    const auto prior=io.slots[0];assert(LocalEnrollmentJournal::access(io,permit,nullptr,out,true)==JournalResult::Ok);
    assert(decoded.decodeAuthenticated(out.data(),out.Size,true,restored,true)&&!restored.httpOnly&&restored.verifier.valid());assert(io.slots[0]==prior);
    std::cout<<"PASS: legacy and native HTTP journal, offline first boot, save/restore/forget, strict format and failed write rollback\n";
}
