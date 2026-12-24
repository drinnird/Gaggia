#include <Arduino.h>
#include <LittleFS.h>
#include <esp_timer.h>
#include "SensorDiagnostics.h"
#include "MachineShadow.h"
#include "TaskLaunch.h"
#include "../sdk_probe/src/local_usb_import.h"
#include <cassert>
#include <cstdarg>
#include <string>
#include <iostream>
using namespace gaggia::target;
SerialStub Serial;EspStub ESP;LittleFSStub LittleFS;
static bool fsMounted=false;static unsigned fsFormats=0;
bool LittleFSStub::begin(bool format){if(format&&!fsMounted){++fsFormats;fsMounted=true;}return fsMounted;} // host-only state, not a VFS emulator
static unsigned long flashSize=4194304;static bool launchOk=true;static unsigned launches=0,switchReads=0;
static int64_t clockValue=100000;
static std::string logText, serialIn;
static bool brewHeld=true;
int SerialStub::available(){return int(serialIn.size());}
int SerialStub::read(){if(serialIn.empty())return -1;int c=static_cast<unsigned char>(serialIn.front());serialIn.erase(0,1);return c;}
static TaskHealthSnapshot health{3,0,0};
static SensorDiagnostic p{},t{};static bool mismatch=false;
unsigned long EspStub::getFlashChipSize(){return flashSize;}
int64_t esp_timer_get_time(){return clockValue;}
int SerialStub::printf(const char* fmt,...){char buf[1024];va_list args;va_start(args,fmt);int n=vsnprintf(buf,sizeof buf,fmt,args);va_end(args);assert(n>=0&&size_t(n)<sizeof buf);logText+=buf;return n;}
namespace gaggia::target {
bool launchPeripheralAcquisition(){++launches;return launchOk;}
TaskHealthSnapshot shadowTaskHealth(){return health;}
MachineInput readRuntimeInputs(uint64_t){++switchReads;MachineInput i{};i.brew=brewHeld;return i;}
bool readPressureDiagnostic(SensorDiagnostic& out){out=p;return true;}
bool readTemperatureDiagnostic(SensorDiagnostic& out){out=t;return true;}
bool peekPressure(SamplePublication& out){out=p.publication;if(mismatch)++out.sequence;return true;}
bool peekTemperature(SamplePublication& out){out=t.publication;return true;}
bool beginPeripheralCommissioning();void pollPeripheralCommissioning();
}
static void updateSamples(){const auto now=uint64_t(clockValue);gaggia::control::Sample a{gaggia::control::pressure1015(166u<<4,true).value,now,true},b{92,now,true};p={{1,a},{RawSensorKind::Pressure1015,166u<<4,a}};t={{2,b},{RawSensorKind::Temperature31855,368u<<18,b}};}
// Test the production USB Wi-Fi parser using a memory-only enrollment store.
static StoredEnrollmentPayload wifiFixture;
static JournalResult wifiStore(const StoredEnrollmentInput* in,const BootStoragePermit& permit,EnrollmentPlaintext& out){
    assert(permit.allowed());if(in&&!wifiFixture.encode(*in))return JournalResult::Corrupt;
    std::memcpy(out.data(),wifiFixture.data(),out.Size);return JournalResult::Ok;
}
static void wifiRegression(){
    const uint8_t cert[]={1,2,3},key[]={4,5};PasswordRecord v{};v.version=PasswordRecord::Version;v.rounds=600000;v.salt.fill(1);v.digest.fill(2);
    StoredEnrollmentInput input{"old-network","old-password",cert,sizeof cert,key,sizeof key,v,false};assert(wifiFixture.encode(input));
    LocalUsbImport usb;assert(!usb.updateWifi("xx 3132333435363738",wifiStore));assert(!usb.updateWifi("6e 3132",wifiStore));
    assert(usb.updateWifi("6e6577 3132333435363738",wifiStore));StoredEnrollmentPayload copy;StoredEnrollmentInput restored{};
    assert(copy.decodeAuthenticated(wifiFixture.data(),wifiFixture.Size,true,restored));
    assert(restored.ssid=="new"&&restored.wifiPassword=="12345678"&&restored.certLen==sizeof cert&&restored.keyLen==sizeof key&&std::memcmp(restored.cert,cert,sizeof cert)==0&&std::memcmp(restored.key,key,sizeof key)==0&&restored.verifier.digest==v.digest&&restored.verifier.salt==v.salt);
    std::cout<<"PASS: USB Wi-Fi update preserves device identity and rejects malformed credentials\n";
}
int main(int argc,char** argv){
    wifiRegression();
    const std::string mode=argc>1?argv[1]:"success";
    pollPeripheralCommissioning();assert(switchReads==0);
    if(mode=="flash")flashSize=2097152;
    if(mode=="launch")launchOk=false;
    const bool ok=beginPeripheralCommissioning();assert(ok==(mode=="success"||mode=="calibration"));assert(launches==unsigned(mode!="flash"));
    assert(!beginPeripheralCommissioning());
    if(!ok){pollPeripheralCommissioning();assert(switchReads==0&&logText.empty());return 0;}
    if(mode=="calibration"){
        brewHeld=false;updateSamples();
        auto send=[](const std::string& line){serialIn=line+"\n";while(!serialIn.empty())pollPeripheralCommissioning();};
        send("LOCAL IDENTITY");assert(logText.find("filesystem_unavailable")!=std::string::npos);
        logText.clear();send("LOCAL FS STATUS");assert(logText.find("filesystem_unavailable")!=std::string::npos&&fsFormats==0);
        brewHeld=true;logText.clear();send("LOCAL FS INIT ERASE");assert(logText.find("denied")!=std::string::npos&&fsFormats==0);
        brewHeld=false;logText.clear();send("LOCAL FS INIT ERASE");assert(logText.find("filesystem_initialized")!=std::string::npos&&fsFormats==1);
        logText.clear();send("LOCAL FS INIT ERASE");assert(logText.find("filesystem_ready")!=std::string::npos&&fsFormats==1);
        send("CAL RESET P");assert(logText.find("\"calibration\":\"reset\"")!=std::string::npos);
        uint64_t seq=1;
        for(int ref:{0,3,6}){
            clockValue+=10000;
            logText.clear();send("CAL POINT "+std::to_string(ref));assert(logText.find("collecting")!=std::string::npos);
            for(int i=0;i<16;++i){clockValue+=10000;const uint32_t raw=uint32_t(166+111*ref)<<4;gaggia::control::Sample a{gaggia::control::pressure1015(raw,true).value,uint64_t(clockValue),true};p={{++seq,a},{RawSensorKind::Pressure1015,raw,a}};pollPeripheralCommissioning();pollPeripheralCommissioning();}
            assert(logText.find("\"calibration\":\"point\"")!=std::string::npos);
        }
        logText.clear();send("CAL FIT 4 .2 100 120 .1 5");assert(logText.find("\"accepted\":true")!=std::string::npos&&logText.find("\"counts_per_unit\":111")!=std::string::npos&&logText.find("\"applied\":false")!=std::string::npos);
        send("CAL RESET T");uint64_t tseq=2;
        for(int ref:{20,60,100}){
            clockValue+=70000;logText.clear();send("CAL POINT "+std::to_string(ref));assert(logText.find("collecting")!=std::string::npos);
            for(int i=0;i<16;++i){clockValue+=70000;const uint32_t raw=uint32_t((ref-1)*4)<<18;gaggia::control::Sample b{float(ref-1),uint64_t(clockValue),true};t={{++tseq,b},{RawSensorKind::Temperature31855,raw,b}};pollPeripheralCommissioning();pollPeripheralCommissioning();}
            assert(logText.find("\"calibration\":\"point\"")!=std::string::npos);
        }
        logText.clear();send("CAL FIT 60 .2 3.9 4.1 .1 2");assert(logText.find("\"accepted\":true")!=std::string::npos&&logText.find("\"temperature_offset\":1")!=std::string::npos);
        send("CAL RESET T");send("CAL POINT 92");brewHeld=true;logText.clear();pollPeripheralCommissioning();assert(logText.find("rejected")!=std::string::npos);
        brewHeld=false;logText.clear();send("CAL POINT nan");assert(logText.find("rejected")!=std::string::npos);
        logText.clear();send("CAL POINT 92");clockValue+=10000001;pollPeripheralCommissioning();assert(logText.find("rejected")!=std::string::npos);
        logText.clear();send(std::string(240,'X'));assert(logText.find("invalid_command")!=std::string::npos);
        std::cout<<"PASS: actual commissioning USB command path with host receipts, six reference points, pressure and temperature fits, no apply, switch interlock, timeout and bounded input\n";return 0;
    }
    updateSamples();pollPeripheralCommissioning();assert(switchReads==1);
    assert(logText.find("\"actuator_backend\":false")!=std::string::npos&&logText.find("\"brew_switch\":true")!=std::string::npos&&logText.find("\"code\":166")!=std::string::npos&&logText.find("\"value\":92")!=std::string::npos);
    logText.clear();clockValue+=999999;pollPeripheralCommissioning();assert(logText.empty()&&switchReads==2);
    ++clockValue;pollPeripheralCommissioning();assert(logText.find("\"pressure\":null,\"temperature\":null")!=std::string::npos);
    logText.clear();clockValue+=1000000;updateSamples();mismatch=true;pollPeripheralCommissioning();assert(logText.find("\"pressure\":null")!=std::string::npos&&logText.find("\"value\":92")!=std::string::npos);
    logText.clear();clockValue+=1000000;updateSamples();mismatch=false;health={3,2,0};pollPeripheralCommissioning();assert(logText.find("\"code\":166")!=std::string::npos&&logText.find("\"temperature\":null")!=std::string::npos);
    logText.clear();clockValue+=1000000;updateSamples();health={3,0,1};pollPeripheralCommissioning();assert(logText.find("\"pressure\":null")!=std::string::npos);
    logText.clear();--clockValue;pollPeripheralCommissioning();const auto before=switchReads;clockValue+=2000000;pollPeripheralCommissioning();assert(logText.empty()&&switchReads==before);
    std::cout<<"PASS: actual peripheral boot adapter, one-shot launch, report cadence, real receipt projection, mismatched/stale/failed/exited suppression and clock rollback\n";
}
