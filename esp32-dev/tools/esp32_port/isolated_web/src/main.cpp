// GAGGIA WP60 RC10-integrated WEB USB CANDIDATE - MACHINE DISCONNECTED
// Standalone original ESP32 powered only by USB; no physical machine I/O.
// Test-only synthetic data; no machine authority.
#define GAGGIA_USB_PASSWORDLESS 1
#include <Arduino.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_event.h>
#include <esp_heap_caps.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include "StationJoin.h"
#include "ScanSession.h"
#include <esp_sntp.h>
#include <time.h>
#include "NetworkClock.h"
#include "TestPreferenceNvs.h"
#include "../../target/StopPreferenceService.h"
#include "../../target/ThermalPreferenceApi.h"
#include "../../target/DisplayPreferenceService.h"
#include "../../target/DeviceTimeZone.h"
#include "../../target/LocalCatalogCommand.h"
#include "../../target/HmiPageWire.h"
#include "../../target/HmiBenchSession.h"
#include "../../target/HmiGraphWire.h"
#include "../../target/HmiDisplayEdit.h"
#include "../../target/HmiManualSelection.h"
#include <DNSServer.h>
#include <mbedtls/oid.h>
#include <mbedtls/sha256.h>
#include <atomic>
#include <optional>
#include <nvs.h>
#include <esp_partition.h>
#include "../../target/PersistenceOwner.h"
#include "../../target/FactoryProfiles.h"
#include "SyntheticBrewRuntime.h"
#include "SyntheticPumpWizard.h"
#include "IsolatedApEndpoint.h"
#include "IsolatedHmac.h"
static_assert(ESP_ARDUINO_VERSION==ESP_ARDUINO_VERSION_VAL(2,0,17),"Pinned SDK");
static_assert(ESP_IDF_VERSION==ESP_IDF_VERSION_VAL(4,4,7),"Pinned IDF");
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Original ESP32 only
#endif
namespace {
using namespace gaggia::target;
using namespace gaggia::webbench;
constexpr char identity[]="GAGGIA WP60 RC10-integrated WEB USB CANDIDATE - MACHINE DISCONNECTED";
char authority[16]="192.168.4.1",origin[24]="https://192.168.4.1";
std::atomic<uint32_t> linkEpoch{0};
DNSServer dns;bool dnsRunning=false;
bool apMode(){return WiFi.getMode()==WIFI_AP||WiFi.getMode()==WIFI_AP_STA;}
uint64_t clockUs(){return uint64_t(esp_timer_get_time())+10000000;}
void linkChanged(void*,esp_event_base_t,int32_t,void*){linkEpoch.fetch_add(1,std::memory_order_release);}
NetworkClock wallClock;bool ntpRunning=false;
bool stationReady(){return WiFi.getMode()==WIFI_STA&&WiFi.status()==WL_CONNECTED&&uint32_t(WiFi.localIP())!=0;}
void stopNetworkClock(){wallClock.networkLost();if(ntpRunning){esp_sntp_stop();ntpRunning=false;}}
void pollNetworkClock(uint64_t now){
    static uint64_t nextPoll=0; if(now<nextPoll)return; nextPoll=now+1000000;
    if(!stationReady()){stopNetworkClock();return;}
    if(!ntpRunning){esp_sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);esp_sntp_setservername(0,"pool.ntp.org");esp_sntp_setservername(1,"time.cloudflare.com");esp_sntp_set_sync_interval(3600000);esp_sntp_init();ntpRunning=true;}
    if(esp_sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED){
        const int64_t utc=static_cast<int64_t>(time(nullptr));
        if(wallClock.observe(now,utc))Serial.println("WEB_USB_TIME_SYNCED");
    }
}
bool entropy(void*,uint8_t* out,size_t count){if((!apMode()&&WiFi.getMode()!=WIFI_STA)||!out||!count)return false;esp_fill_random(out,count);return true;}
int certRng(void*,unsigned char* out,size_t size){return entropy(nullptr,out,size)?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;}
void hex(const uint8_t* data,size_t n,char* out){constexpr char digits[]="0123456789abcdef";for(size_t i=0;i<n;++i){out[2*i]=digits[data[i]>>4];out[2*i+1]=digits[data[i]&15];}out[n*2]=0;}
ProfileLibrary bank(limits,NativeFactoryProfiles,NativeFactoryCount);ProfileSelection selection;ProfileApi profile(bank,selection,limits,{20,1000000});
TemporaryProfileApi temporaryProfiles(bank,limits,&profile);
TestPreferenceNvs stopIo;StopPreferenceService<TestPreferenceNvs> stopPrefs(stopIo);
TestDisplayNvs displayIo;DisplayPreferenceService<TestDisplayNvs> displayPrefs(displayIo);
HmiLocalCatalog localCatalog;
HmiBenchSession hmiBench;
HmiDisplayEdit hmiDisplay;
ScanSession scanSession;
// Synthetic isolated owner only; never manufacture this permit on the machine.
MaintenanceStoragePermit testPreferencePermit();
bool usbHmiPage(std::string_view line);
bool usbBrewRuntime(std::string_view line);
bool usbLocalService(std::string_view line){
    if(usbBrewRuntime(line)||usbHmiPage(line))return true;
    if(line=="GAGGIA_DISPLAY_CLOCK"){auto text=displayPrefs.readable()?deviceClockText(wallClock.read(clockUs(),stationReady()),displayPrefs.value()):std::array<char,10>{};Serial.printf("WEB_USB_DISPLAY_CLOCK %s\r\n",text.data());return true;}
    if(line=="GAGGIA_DISPLAY_GET"||line.substr(0,19)=="GAGGIA_DISPLAY_SET "){
        if(line!="GAGGIA_DISPLAY_GET"){DisplayPreferenceEdit edit{};if(!parseDisplayPreference(line.substr(19),edit)){Serial.println("WEB_USB_DISPLAY_INVALID");return true;}auto r=displayPrefs.edit(edit,testPreferencePermit());if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged){Serial.printf("WEB_USB_DISPLAY_REJECTED %u\r\n",unsigned(r));return true;}}
        if(!displayPrefs.readable()){Serial.println("WEB_USB_DISPLAY_UNAVAILABLE");return true;}auto v=displayPrefs.value();Serial.printf("WEB_USB_DISPLAY_PREFS %u %u %u %u %u %u %u\r\n",unsigned(displayPrefs.revision()),unsigned(v.zone),unsigned(v.hour12),unsigned(v.brightness),unsigned(v.sleepMinutes),unsigned(v.fahrenheit),unsigned(v.returnHome));return true;
    }
    if(line=="GAGGIA_STOP_GET"||line.substr(0,16)=="GAGGIA_STOP_SET "){
        if(line!="GAGGIA_STOP_GET"){StopPreferenceEdit edit{};if(!parseStopPreference(line.substr(16),edit)){Serial.println("WEB_USB_STOP_INVALID");return true;}auto r=stopPrefs.edit(edit,testPreferencePermit());if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged){Serial.printf("WEB_USB_STOP_REJECTED %u\r\n",unsigned(r));return true;}}
        if(!stopPrefs.readable()){Serial.println("WEB_USB_STOP_UNAVAILABLE");return true;}auto v=stopPrefs.value();Serial.printf("WEB_USB_STOP_PREFS %u %u %u %u\r\n",unsigned(stopPrefs.revision()),unsigned(v.weightG),unsigned(v.volumeMl),unsigned(v.seconds));return true;
    }
    if(line.substr(0,15)!="GAGGIA_CATALOG ")return false;LocalCatalogCommand c{};if(!parseLocalCatalogCommand(line.substr(15),c)){Serial.println("WEB_USB_CATALOG_INVALID");return true;}
    if(c.kind==LocalCatalogCommand::List){LocalProfilePage p{};auto r=localCatalog.open(profile,c.index,p);Serial.printf("WEB_USB_CATALOG_PAGE %u %u %u %u %u\r\n",unsigned(r),unsigned(p.token),unsigned(p.offset),unsigned(p.count),unsigned(p.total));for(size_t i=0;i<p.count;++i)Serial.printf("WEB_USB_CATALOG_ROW %u %u %u %s\r\n",unsigned(i),unsigned(p.rows[i].id),unsigned(p.rows[i].revision),p.rows[i].label.data());}
    else if(c.kind==LocalCatalogCommand::Select){uint32_t ticket=0;auto r=localCatalog.select(profile,c.token,c.index,ticket);Serial.printf("WEB_USB_CATALOG_SELECT %u %u\r\n",unsigned(r),unsigned(ticket));}
    else{SelectionReceipt receipt{};if(profile.takeLocalReceipt(receipt))Serial.printf("WEB_USB_CATALOG_RECEIPT %u %u\r\n",unsigned(receipt.ticket),unsigned(receipt.result));else Serial.println("WEB_USB_CATALOG_NO_RECEIPT");}return true;
}
MachineSettings testConfig(){auto c=config();c.thermal.brewOffset=8;return c;}
ThermalPreferenceMailbox thermalMailbox;ThermalPreferenceJournal thermalJournal;ThermalPreferenceApi thermalApi(thermalMailbox,thermalJournal);
MachineShadow machine(testConfig());BrewSettingsMailbox mailbox;MachineSettingsApi settings(mailbox);
SharedTrace<192> trace;LiveTelemetry latest{};OperationalStatus runtime{};SyntheticBrewRuntime brewRuntime;
MaintenanceStoragePermit testPreferencePermit(){MaintenanceStoragePermit p{};if(brewRuntime.editable(machine)){p={true,true,true,{}};p.view.mode=MachineMode::Storage;}return p;}
bool usbBrewRuntime(std::string_view line){
    if(line=="GAGGIA_BENCH_SWITCH 0"||line=="GAGGIA_BENCH_SWITCH 1"){Serial.println(brewRuntime.setSwitch(line.back()=='1',machine)?"WEB_USB_BENCH_SWITCH_OK":"WEB_USB_BENCH_SWITCH_REJECTED");return true;}
    if(line=="GAGGIA_BENCH_RINSE"){TraceSummary s{};Serial.println(trace.summary(s)&&brewRuntime.rinsePrepare(machine,s)?"WEB_USB_BENCH_RINSE_PREPARED":"WEB_USB_BENCH_RINSE_REJECTED");return true;}
    if(line=="GAGGIA_BENCH_RINSE_HOME"){Serial.println(brewRuntime.rinseHome()?"WEB_USB_BENCH_RINSE_HOME":"WEB_USB_BENCH_RINSE_REJECTED");return true;}
    if(line=="GAGGIA_BENCH_STATE"){Serial.printf("WEB_USB_BENCH_STATE %u %u %u\r\n",unsigned(machine.view().mode),unsigned(brewRuntime.rinseState()),unsigned(brewRuntime.failed()));return true;}
    return false;
}
// Read-only test frames, hex-encoded on USB; never send to the legacy panel.
void printHmiWire(const HmiPageWire& b){
    if(!b.ok||!b.size){Serial.println("WEB_USB_HMI_UNAVAILABLE");return;}
    char encoded[1025]{};hex(b.bytes.data(),b.size,encoded);Serial.printf("WEB_USB_HMI_FRAME %u %s\r\n",unsigned(b.size),encoded);
}
bool usbHmiPage(std::string_view line){
    constexpr std::string_view displayTouch="GAGGIA_HMI_DISPLAY_TOUCH ",graphPrefix="GAGGIA_HMI_GRAPH ";
    if(line.substr(0,displayTouch.size())==displayTouch){
        BenchTouchInput input{};if(!parseBenchTouch(line.substr(displayTouch.size()),input)){hmiDisplay.close();Serial.println("WEB_USB_HMI_INVALID");return true;}
        auto r=hmiDisplay.touch(clockUs(),input,true,displayPrefs,testPreferencePermit());
        Serial.printf("WEB_USB_HMI_DISPLAY_TOUCH %u %u\r\n",unsigned(r.result),unsigned(r.value));
        if(r.result==BenchTouchResult::Adjusted)printHmiWire(displayWire(true,hmiDisplay.draft()));return true;
    }
    if(line=="GAGGIA_HMI_DISPLAY_EDIT"){
        hmiBench.close();localCatalog.invalidate();if(!hmiDisplay.open(clockUs(),displayPrefs)){Serial.println("WEB_USB_HMI_UNAVAILABLE");return true;}
        Serial.printf("WEB_USB_HMI_DISPLAY_CONTEXT %u\r\n",unsigned(hmiDisplay.context()));printHmiWire(displayWire(true,hmiDisplay.draft()));return true;
    }
    if(line.substr(0,11)=="GAGGIA_HMI_")hmiDisplay.close();
    constexpr std::string_view manualPrefix="GAGGIA_HMI_MANUAL ";
    if(line.substr(0,manualPrefix.size())==manualPrefix){
        hmiBench.close();localCatalog.invalidate();HmiManualSelection m{};uint32_t ticket=0;
        const auto r=parseManualSelection(line.substr(manualPrefix.size()),m)?submitHmiManual(profile,m,limits,ticket):ProfileResult::Invalid;
        Serial.printf("WEB_USB_HMI_MANUAL %u %u\r\n",unsigned(r),unsigned(ticket));return true;
    }
    if(line.substr(0,graphPrefix.size())==graphPrefix){
        hmiBench.close();HmiGraphRequest req{};TraceSummary s{};TracePage p{};
        if(!parseGraphRequest(line.substr(graphPrefix.size()),req)||!trace.summary(s)||s.id!=req.id||req.ordinal<s.discarded){Serial.println("WEB_USB_HMI_GRAPH_REJECTED");return true;}
        const auto first=req.ordinal==s.discarded?req.ordinal:req.ordinal-1;
        if(trace.page(req.id,first,p)!=TraceRead::Ok){Serial.println("WEB_USB_HMI_GRAPH_REJECTED");return true;}
        const auto b=graphWire(p,req.id,req.ordinal,req.start,req.curves);
        if(!b.wire.ok){Serial.println("WEB_USB_HMI_GRAPH_REJECTED");return true;}
        Serial.printf("WEB_USB_HMI_GRAPH %llu %u %u\r\n",static_cast<unsigned long long>(b.next),unsigned(b.done),unsigned(b.wire.size));if(b.wire.size)printHmiWire(b.wire);return true;
    }
    constexpr std::string_view touchPrefix="GAGGIA_HMI_TOUCH ",editPrefix="GAGGIA_HMI_STOP_EDIT ",rowsPrefix="GAGGIA_HMI_TOUCH_LOCAL ";
    if(line.substr(0,touchPrefix.size())==touchPrefix){
        BenchTouchInput input{};if(!parseBenchTouch(line.substr(touchPrefix.size()),input)){hmiBench.close();Serial.println("WEB_USB_HMI_INVALID");return true;}
        int armResult=-1;
        auto r=brewRuntime.touch(clockUs(),input,machine,hmiBench,localCatalog,profile,stopPrefs,testPreferencePermit(),armResult);
        if(armResult>=0)Serial.println(armResult==1?"WEB_USB_BENCH_STOP_ARMED":armResult==0?"WEB_USB_BENCH_STOP_OFF":"WEB_USB_BENCH_STOP_NOT_ARMED");
        Serial.printf("WEB_USB_HMI_TOUCH %u %u\r\n",unsigned(r.result),unsigned(r.value));
        if(r.result==BenchTouchResult::Adjusted){printHmiWire(stopEditWire(unsigned(hmiBench.field()),hmiBench.draft()));}return true;
    }
    if(line.substr(0,editPrefix.size())==editPrefix){
        hmiBench.close();uint32_t field=0;if(!decimalPreference(line.substr(editPrefix.size()),field)||field>2||!hmiBench.openStop(clockUs(),static_cast<StopPreferenceEdit::Field>(field),stopPrefs,{200,200,120})){Serial.println("WEB_USB_HMI_INVALID");return true;}
        Serial.printf("WEB_USB_HMI_CONTEXT %u\r\n",unsigned(hmiBench.context()));printHmiWire(stopEditWire(field,hmiBench.draft()));return true;
    }
    if(line.substr(0,rowsPrefix.size())==rowsPrefix){
        hmiBench.close();uint32_t offset=0;LocalProfilePage p{};if(!decimalPreference(line.substr(rowsPrefix.size()),offset)||localCatalog.open(profile,offset,p)!=ProfileResult::Ok||!hmiBench.openLocal(clockUs(),p)){Serial.println("WEB_USB_HMI_INVALID");return true;}
        auto frame=localWire(p);if(!frame.ok){hmiBench.close();localCatalog.invalidate();Serial.println("WEB_USB_HMI_INVALID");return true;}
        Serial.printf("WEB_USB_HMI_CONTEXT %u\r\n",unsigned(hmiBench.context()));printHmiWire(frame);return true;
    }
    if(line=="GAGGIA_HMI_TOUCH_CLOSE"){hmiBench.close();localCatalog.invalidate();Serial.println("WEB_USB_HMI_CLOSED");return true;}
    if(line=="GAGGIA_HMI_HOME"){
        hmiBench.close();
        const auto now=clockUs();auto id=selection.selected();const auto* rec=bank.find(id.id);std::string_view label="";
        if(rec&&rec->revision==id.revision)label={rec->name.bytes.data(),rec->name.size};
        else if(machine.manualSelected())label="Manual brew";
        else if(!id.id&&id.revision)label=machine.temporaryConsumed()?"Select profile":"Temporary profile";
        printHmiWire(homeWire(now,latest,machine.idleTemperature(),0.5f,label,displayPrefs.readable(),displayPrefs.value(),wallClock.read(now,stationReady()),stopPrefs.readable(),stopPrefs.value()));return true;
    }
    if(line=="GAGGIA_HMI_DISPLAY"){hmiBench.close();printHmiWire(displayWire(displayPrefs.readable(),displayPrefs.value()));return true;}
    if(line=="GAGGIA_HMI_EXTRACTION"){hmiBench.close();printHmiWire(extractionWire(clockUs(),latest,displayPrefs.readable(),displayPrefs.value()));return true;}
    if(line=="GAGGIA_HMI_SUMMARY"){hmiBench.close();TraceSummary s{};printHmiWire(summaryWire(trace.summary(s)?&s:nullptr));return true;}
    constexpr std::string_view wifiPrefix="GAGGIA_HMI_WIFI ";
    if(line.substr(0,wifiPrefix.size())==wifiPrefix){hmiBench.close();uint32_t offset=0;if(!decimalPreference(line.substr(wifiPrefix.size()),offset)){Serial.println("WEB_USB_HMI_INVALID");return true;}printHmiWire(wifiWire(scanSession,offset));return true;}
    constexpr std::string_view prefix="GAGGIA_HMI_LOCAL ";
    if(line.substr(0,prefix.size())!=prefix)return false;
    hmiBench.close();uint32_t offset=0;LocalProfilePage p{};
    if(!decimalPreference(line.substr(prefix.size()),offset)){localCatalog.invalidate();Serial.println("WEB_USB_HMI_INVALID");return true;}
    if(localCatalog.open(profile,offset,p)!=ProfileResult::Ok){Serial.println("WEB_USB_HMI_UNAVAILABLE");return true;}
    const auto frame=localWire(p);if(!frame.ok)localCatalog.invalidate();printHmiWire(frame);return true;
}
bool live(LiveTelemetry& out){out=latest;return true;}
bool summary(TraceSummary& out){return trace.summary(out);}
TraceRead tracePage(uint64_t id,uint64_t ordinal,TracePage& out){return trace.page(id,ordinal,out);}
bool status(OperationalStatus& out){out=runtime;return true;}
MonitorApi monitor({live,summary,tracePage,nullptr,status},&bank);
CommunityPreviewApi community({80000,100000,12000,8000,180000,200000,100000,30000,5000});
wizard::WizardUiApi calibration;
TestPumpNvs pumpCalibrationIo;SyntheticPumpWizard pumpWizard(calibration);
struct WebRuntime {
    WebSessions sessions{{authority,origin,900000000,28800000000ULL,1000000,10,true}};
    AuthenticatedProfileApi auth{sessions,profile,&monitor,&community,&settings,&calibration,&temporaryProfiles};
    HeaderAuthenticatedProfileApi headers{auth};
    OwnerLogin<EspHmac> login{sessions,{authority,origin,60000000,30000000,5}};
    WebConnection<EspHmac> conn{login,sessions,headers,{3000000,30000000,8000000},entropy,nullptr};
    IsolatedApEndpoint endpoint{entropy,nullptr};
    WebTransportPump<WebConnection<EspHmac>,IsolatedApEndpoint,2> pump{conn,endpoint};
    HttpsLifecycle<decltype(pump),IsolatedApEndpoint,true> https{pump,endpoint,{10000000,1000000,10000}};
};
std::optional<WebRuntime> web;
// Ephemeral certificate generated locally; the browser must validate its
// fingerprint via the independently connected USB serial console.
bool certificate(char (&fingerprint)[65]){
    mbedtls_pk_context key;mbedtls_pk_init(&key);mbedtls_x509write_cert w;mbedtls_x509write_crt_init(&w);mbedtls_mpi serial;mbedtls_mpi_init(&serial);
    uint8_t bytes[16]{},der[1024]{},privateDer[512]{},hash[32]{};
    bool ok=entropy(nullptr,bytes,sizeof bytes)&&mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))==0&&mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key),certRng,nullptr)==0;
    bytes[0]=(bytes[0]&0x7f)|1;
    if(ok){mbedtls_x509write_crt_set_subject_key(&w,&key);mbedtls_x509write_crt_set_issuer_key(&w,&key);mbedtls_x509write_crt_set_md_alg(&w,MBEDTLS_MD_SHA256);mbedtls_x509write_crt_set_version(&w,MBEDTLS_X509_CRT_VERSION_3);
        const auto ip=WiFi.getMode()==WIFI_STA?WiFi.localIP():WiFi.softAPIP();
        const unsigned char san[]={0x30,0x06,0x87,0x04,ip[0],ip[1],ip[2],ip[3]};
        char dn[64]{};std::snprintf(dn,sizeof dn,"CN=%s,O=Gaggia USB Web Test",authority);
        ok=mbedtls_mpi_read_binary(&serial,bytes,sizeof bytes)==0&&mbedtls_x509write_crt_set_serial(&w,&serial)==0&&mbedtls_x509write_crt_set_subject_name(&w,dn)==0&&mbedtls_x509write_crt_set_issuer_name(&w,dn)==0&&mbedtls_x509write_crt_set_validity(&w,"20250101000000","20350101000000")==0&&mbedtls_x509write_crt_set_basic_constraints(&w,0,-1)==0&&mbedtls_x509write_crt_set_key_usage(&w,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)==0&&mbedtls_x509write_crt_set_extension(&w,MBEDTLS_OID_SUBJECT_ALT_NAME,MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),0,san,sizeof san)==0;
    }
    int n=ok?mbedtls_x509write_crt_der(&w,der,sizeof der,certRng,nullptr):-1,k=ok?mbedtls_pk_write_key_der(&key,privateDer,sizeof privateDer):-1;
    ok=n>0&&k>0&&web->endpoint.configure(der+sizeof der-n,size_t(n),privateDer+sizeof privateDer-k,size_t(k))&&mbedtls_sha256_ret(der+sizeof der-n,size_t(n),hash,0)==0;
    if(ok)hex(hash,sizeof hash,fingerprint);else Serial.printf("WEB_USB_CERT_FAILED der=%d key=%d\r\n",n,k);
    eraseWebMemory(reinterpret_cast<char*>(privateDer),sizeof privateDer);mbedtls_mpi_free(&serial);mbedtls_x509write_crt_free(&w);mbedtls_pk_free(&key);return ok;
}
// Fixed, versioned test-network record. This build has no flash encryption;
// never store production/home credentials here. The owner explicitly opts in.
struct WifiRecord{uint32_t magic=0x31465747;char ssid[33]{},pass[64]{};};
bool validWifi(const WifiRecord& r){
    if(r.magic!=0x31465747||r.ssid[32]||r.pass[63])return false;
    const size_t a=strlen(r.ssid),b=strlen(r.pass);if(!a||a>32||b<8||b>63)return false;
    for(size_t i=0;i<a;++i)if(uint8_t(r.ssid[i])<32||uint8_t(r.ssid[i])==127)return false;
    for(size_t i=0;i<b;++i)if(uint8_t(r.pass[i])<32||uint8_t(r.pass[i])>126)return false;
    return true;
}
void wipeWifi(WifiRecord& r){eraseWebMemory(reinterpret_cast<char*>(&r),sizeof r);}
bool loadWifi(WifiRecord& r){nvs_handle_t h;if(nvs_open("gaggia-test",NVS_READONLY,&h)!=ESP_OK)return false;size_t n=sizeof r;const auto e=nvs_get_blob(h,"wifi-v1",&r,&n);nvs_close(h);return e==ESP_OK&&n==sizeof r&&validWifi(r);}
bool saveWifi(const WifiRecord* r){nvs_handle_t h;if(nvs_open("gaggia-test",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=r?nvs_set_blob(h,"wifi-v1",r,sizeof *r):nvs_erase_key(h,"wifi-v1");if(!r&&e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);if(e!=ESP_OK)return false;WifiRecord check{};bool ok=false;if(r)ok=loadWifi(check)&&memcmp(&check,r,sizeof check)==0;else{nvs_handle_t verify;if(nvs_open("gaggia-test",NVS_READONLY,&verify)==ESP_OK){size_t size=0;ok=nvs_get_blob(verify,"wifi-v1",nullptr,&size)==ESP_ERR_NVS_NOT_FOUND;nvs_close(verify);}}wipeWifi(check);return ok;}
// Serial configuration is local USB only. Never echo SSID/password bytes.
char serialLine[224]{};size_t serialUsed=0;bool serialOverflow=false;
int nibble(char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
bool decodeHex(std::string_view h,char* out,size_t cap){if(h.empty()||h.size()%2||h.size()/2>=cap)return false;for(size_t i=0;i<h.size()/2;++i){int a=nibble(h[i*2]),b=nibble(h[i*2+1]);if(a<0||b<0||(!a&&!b))return false;out[i]=char(a*16+b);}return true;}
// 0 none, 1 join, 2 forget, 3 scan, 4 list. At most 256 bytes serviced per worker slice.
int usbConfig(WifiRecord& r,bool& remember){for(unsigned i=0;i<256&&Serial.available();++i){int c=Serial.read();if(c=='\r')continue;if(c!='\n'){if(serialUsed<sizeof serialLine-1)serialLine[serialUsed++]=char(c);else serialOverflow=true;continue;}int result=0;std::string_view line(serialLine,serialUsed);if(!serialOverflow){if(usbLocalService(line)){eraseWebMemory(serialLine,sizeof serialLine);serialUsed=0;serialOverflow=false;return 0;}if(line=="GAGGIA_WIFI_FORGET")result=2;else if(line=="GAGGIA_WIFI_SCAN")result=3;else if(line=="GAGGIA_WIFI_LIST")result=4;else if(line.substr(0,19)=="GAGGIA_WIFI_SELECT "){ScanSelection sel{};if(scanSelection(line.substr(19),sel)){const auto* row=scanSession.row(sel.token,sel.index);if(row&&row->supported&&decodeHex(sel.passwordHex,r.pass,sizeof r.pass)){memcpy(r.ssid,row->ssid.data(),row->size);if(validWifi(r)){remember=true;result=1;}}}}else if(line.substr(0,12)=="GAGGIA_WIFI "&&line.size()>15&&(line[12]=='0'||line[12]=='1')&&line[13]==' '){auto split=line.find(' ',14);if(split!=line.npos&&decodeHex(line.substr(14,split-14),r.ssid,sizeof r.ssid)&&decodeHex(line.substr(split+1),r.pass,sizeof r.pass)&&validWifi(r)){remember=line[12]=='1';result=1;}}}eraseWebMemory(serialLine,sizeof serialLine);serialUsed=0;serialOverflow=false;if(result)return result;wipeWifi(r);r=WifiRecord{};Serial.println("WEB_USB_WIFI_INVALID");}return 0;}
// Network provisioning is separate from production machine authority. Both
// protocols are enabled only on the synthetic test composition. HTTP is plaintext.
struct WifiPending {WifiRecord record{};bool remember=false;int action=0;uint32_t completed=0,failed=0;};
WifiPending pendingWifi;bool scanActive=false;uint64_t nextScanPoll=0;
bool startScan(uint64_t now){if(scanActive||!scanSession.begin(now))return false;WiFi.scanDelete();int16_t r=WiFi.scanNetworks(true,false);if(r==WIFI_SCAN_FAILED){scanSession.fail();return false;}scanActive=true;nextScanPoll=now;return true;}
void pollScan(uint64_t now){
    if(!scanActive||now<nextScanPoll)return;nextScanPoll=now+50000;const int16_t count=WiFi.scanComplete();
    if(scanSession.expired(now)){scanSession.fail();if(count==WIFI_SCAN_RUNNING){esp_wifi_scan_stop();return;}}
    // Keep radio admission closed until the SDK reports that the scan ended.
    if(count==WIFI_SCAN_RUNNING)return;scanActive=false;
    if(scanSession.state()==ScanState::Failed){WiFi.scanDelete();return;}
    if(count<0){scanSession.fail();WiFi.scanDelete();return;}
    std::array<String,WifiScanCatalog::maxInput> names{};std::array<ScanInput,WifiScanCatalog::maxInput> rows{};size_t n=0;
    for(int i=0;i<count&&i<int(rows.size());++i){const auto channel=WiFi.channel(i);if(!stationChannel24(channel))continue;names[n]=WiFi.SSID(i);const auto auth=WiFi.encryptionType(i);rows[n]={{names[n].c_str(),names[n].length()},uint16_t(channel==14?2484:2407+5*channel),int16_t(WiFi.RSSI(i)),auth==WIFI_AUTH_WPA2_PSK?gaggia::lcd_preview::ScanAuth::Wpa2Psk:auth==WIFI_AUTH_WPA_WPA2_PSK?gaggia::lcd_preview::ScanAuth::MixedWpaWpa2Psk:gaggia::lcd_preview::ScanAuth::Unsupported};++n;}
    if(!scanSession.publish(scanSession.token(),rows.data(),n))scanSession.fail();WiFi.scanDelete();
}
void usbScanList(){
    Serial.printf("WEB_USB_WIFI_SCAN_STATE %u %llu %u\r\n",unsigned(scanSession.state()),static_cast<unsigned long long>(scanSession.token()),unsigned(scanSession.count()));
    for(size_t i=0;i<scanSession.count();++i){const auto* row=scanSession.row(scanSession.token(),i);if(!row)break;char labelHex[65]{};hex(reinterpret_cast<const uint8_t*>(row->label.data()),row->size,labelHex);Serial.printf("WEB_USB_WIFI_SCAN_ROW %u %s %d %u\r\n",unsigned(i),labelHex,int(row->rssi),unsigned(row->supported));}
    Serial.println("WEB_USB_WIFI_SCAN_END");
}
void clearPending(){wipeWifi(pendingWifi.record);pendingWifi=WifiPending{};}
ProfileApiReply networkReply(char* out,size_t cap,const char* text,unsigned status=200){size_t n=strlen(text);if(n>=cap)return {500,0};memcpy(out,text,n);return {status,n};}
ProfileApiReply networkRoute(const FramedRequest& req,bool tls,WebSessions& sessions,uint64_t now,char* out,size_t cap){
    if(req.path.substr(0,sizeof("/api/v1/thermal-preferences")-1)!="/api/v1/thermal-preferences"&&!SyntheticPumpWizard::handles(req.path)&&req.path!="/api/v1/display-preferences"&&req.path!="/api/v1/stop-preferences"&&req.path!="/api/v1/clock"&&req.path!="/api/v1/wifi/status"&&req.path!="/api/v1/wifi/scan"&&req.path!="/api/v1/wifi/connect"&&req.path!="/api/v1/wifi/forget")return {0,0};
    WebRequestSecurity sec{};std::string_view type{};auto code=WebHeaders::extract(tls,req.headers.data(),req.count,sec,type,!tls);if(code)return {code,0};
    VerifiedAccess access{};code=sessions.authorize(sec,req.method,now,access);if(code)return {code,0};
    if(req.path.substr(0,sizeof("/api/v1/thermal-preferences")-1)=="/api/v1/thermal-preferences")return thermalApi.handle({req.method,req.path,type,req.body},access,out,cap);
    if(SyntheticPumpWizard::handles(req.path))return pumpWizard.handle({req.method,req.path,type,req.body},access,now,brewRuntime.editable(machine),pumpCalibrationIo,out,cap);
    if(req.path=="/api/v1/display-preferences")return displayPrefs.handle({req.method,req.path,type,req.body},access,testPreferencePermit(),out,cap);
    if(req.path=="/api/v1/stop-preferences")return stopPrefs.handle({req.method,req.path,type,req.body},access,testPreferencePermit(),out,cap);
    if(req.path=="/api/v1/clock"){
        if(req.method!=ApiMethod::Get)return {405,0};
        const auto reading=wallClock.read(now,stationReady());
        const auto prefs=displayPrefs.value();const bool valid=displayPrefs.readable();
        int n=snprintf(out,cap,"{\"state\":\"%s\",\"utc_seconds\":%lld,\"sync_age_seconds\":%llu,\"display_zone\":%d,\"hour12\":%d}",NetworkClock::label(reading.state),static_cast<long long>(reading.utc),static_cast<unsigned long long>(reading.ageSeconds),valid?int(prefs.zone):-1,valid?int(prefs.hour12):-1);
        return n>0&&size_t(n)<cap?ProfileApiReply{200,size_t(n)}:ProfileApiReply{500,0};
    }
    if(req.path=="/api/v1/wifi/status"){
        if(req.method!=ApiMethod::Get)return {405,0};
        WifiRecord stored{};bool remembered=loadWifi(stored);wipeWifi(stored);
        char encoded[65]{};auto ssid=WiFi.SSID();if(!apMode()&&ssid.length()<=32)hex(reinterpret_cast<const uint8_t*>(ssid.c_str()),ssid.length(),encoded);
        const bool ap=apMode();
        int n=ap?snprintf(out,cap,"{\"mode\":\"ap\",\"ip\":\"%s\",\"ssid_hex\":\"%s\",\"remembered\":%s}",authority,encoded,remembered?"true":"false"):
            snprintf(out,cap,"{\"mode\":\"station\",\"ip\":\"%s\",\"ssid_hex\":\"%s\",\"remembered\":%s,\"rssi\":%ld}",authority,encoded,remembered?"true":"false",long(WiFi.RSSI()));return n>0&&size_t(n)<cap?ProfileApiReply{200,size_t(n)}:ProfileApiReply{500,0};
    }
    if(req.path=="/api/v1/wifi/scan"){
        if(req.method==ApiMethod::Post){if(!req.body.empty())return {400,0};if(pendingWifi.action||scanActive)return {409,0};if(!startScan(now))return {503,0};return networkReply(out,cap,"{\"scanning\":true}",202);}
        if(req.method!=ApiMethod::Get)return {405,0};
        if(scanActive)return networkReply(out,cap,"{\"scanning\":true}");
        size_t used=0;auto append=[&](const char* text){size_t n=strlen(text);if(n>=cap-used)return false;memcpy(out+used,text,n);used+=n;return true;};
        if(!append("{\"scanning\":false,\"networks\":["))return {500,0};unsigned added=0;
        for(size_t i=0;i<scanSession.count();++i){const auto* entry=scanSession.row(scanSession.token(),i);if(!entry)break;char encoded[65]{},row[160]{};hex(reinterpret_cast<const uint8_t*>(entry->ssid.data()),entry->size,encoded);int n=snprintf(row,sizeof row,"%s{\"ssid_hex\":\"%s\",\"rssi\":%ld,\"supported\":%s}",added?",":"",encoded,long(entry->rssi),entry->supported?"true":"false");if(n<=0||size_t(n)>=sizeof row||!append(row))return {500,0};++added;}
        if(!append("]}"))return {500,0};return {200,used};
    }
    if(req.method!=ApiMethod::Post)return {405,0};
    if(pendingWifi.action||scanActive)return {409,0};
    if(req.path=="/api/v1/wifi/forget"){if(!req.body.empty())return {400,0};pendingWifi.action=2;}
    else {if(type!="application/octet-stream"||req.body.size()>195||req.body.size()<5||(req.body[0]!='0'&&req.body[0]!='1')||req.body[1]!=' ')return {400,0};auto split=req.body.find(' ',2);if(split==req.body.npos||!decodeHex(req.body.substr(2,split-2),pendingWifi.record.ssid,sizeof pendingWifi.record.ssid)||!decodeHex(req.body.substr(split+1),pendingWifi.record.pass,sizeof pendingWifi.record.pass)||!validWifi(pendingWifi.record)){clearPending();return {400,0};}pendingWifi.remember=req.body[0]=='1';pendingWifi.action=1;}
    auto stats=web->https.stats();pendingWifi.completed=stats.completed;pendingWifi.failed=stats.failed;
    return networkReply(out,cap,"{\"accepted\":true}",202);
}
// Raw A/B journal slots inside the existing *unused* web-only data partition.
// No mount, whole-partition format, or writes outside the four fixed slots.
class TestSlotIo {
public:
    explicit TestSlotIo(uint32_t base):base_(base){}
    SlotRead read(int slot,uint8_t* out,size_t cap,size_t& n)const{n=0;const auto* p=partition();if(!p||slot<0||slot>1)return SlotRead::IoError;uint32_t at=base_+uint32_t(slot)*Span;uint32_t hdr[2]{};if(esp_partition_read(p,at,hdr,sizeof hdr)!=ESP_OK)return SlotRead::IoError;if(hdr[0]==UINT32_MAX&&hdr[1]==UINT32_MAX){uint8_t chunk[128];for(uint32_t i=0;i<Span;i+=sizeof chunk){if(esp_partition_read(p,at+i,chunk,sizeof chunk)!=ESP_OK)return SlotRead::IoError;for(auto c:chunk)if(c!=255)return SlotRead::Invalid;}return SlotRead::Missing;}if(hdr[0]!=Magic||!hdr[1]||hdr[1]>cap||hdr[1]>Span-sizeof hdr)return SlotRead::Invalid;n=hdr[1];return esp_partition_read(p,at+sizeof hdr,out,n)==ESP_OK?SlotRead::Ok:SlotRead::IoError;}
    SlotMatch matches(int slot,const uint8_t* bytes,size_t n)const{const auto* p=partition();if(!p||slot<0||slot>1||!n||n>Span-8)return SlotMatch::IoError;uint32_t at=base_+uint32_t(slot)*Span,hdr[2]{};if(esp_partition_read(p,at,hdr,sizeof hdr)!=ESP_OK)return SlotMatch::IoError;if(hdr[0]!=Magic||hdr[1]!=n)return SlotMatch::Different;uint8_t chunk[128];for(size_t i=0;i<n;i+=sizeof chunk){size_t count=std::min(n-i,sizeof chunk);if(esp_partition_read(p,at+8+i,chunk,count)!=ESP_OK)return SlotMatch::IoError;if(memcmp(chunk,bytes+i,count))return SlotMatch::Different;}return SlotMatch::Equal;}
    bool write(int slot,const uint8_t* bytes,size_t n)const{const auto* p=partition();if(!p||slot<0||slot>1||!n||n>Span-8)return false;uint32_t at=base_+uint32_t(slot)*Span;uint32_t hdr[2]{Magic,uint32_t(n)};return esp_partition_erase_range(p,at,Span)==ESP_OK&&esp_partition_write(p,at+8,bytes,n)==ESP_OK&&esp_partition_write(p,at,hdr,sizeof hdr)==ESP_OK;}
private:
    static constexpr uint32_t Span=0x4000,Magic=0x31534a47;
    static_assert(ProfileLibrary::MaxImage<Span-8,"profile slot budget");
    static const esp_partition_t* partition(){auto* p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");return p&&p->address==0x390000&&p->size==0x60000&&!p->encrypted?p:nullptr;}
    uint32_t base_;
};
TestSlotIo profileIo(0),settingIo(0x8000),thermalIo(0x10000);ProfileJournal profileJournal;BrewSettingsJournal settingJournal;PersistenceOwner persistence(profileJournal,settingJournal);
MachineSettings savedConfig=testConfig();
void storageBoot(){(void)thermalJournal.boot(thermalIo,savedConfig,{true,true,true});auto pump=pumpWizard.boot(pumpCalibrationIo);Serial.printf("WEB_USB_PUMP_CAL_BOOT %u\r\n",unsigned(pump));auto display=displayPrefs.boot({true,true,true});Serial.printf("WEB_USB_DISPLAY_BOOT %u\r\n",unsigned(display));auto stop=stopPrefs.boot({200,200,120},{},{true,true,true});Serial.printf("WEB_USB_STOP_BOOT %u\r\n",unsigned(stop));auto r=persistence.boot(profileIo,settingIo,bank,savedConfig,{true,true,true});Serial.printf("WEB_USB_STORAGE_BOOT profiles=%u settings=%u\r\n",unsigned(r.profiles),unsigned(r.settings));}
void storagePoll(uint64_t now){static uint32_t prevGen=0,prevRev=0;static uint64_t changed=0,nextSettingsSave=0;const auto snapshot=mailbox.snapshot();if(prevRev!=snapshot.revision)nextSettingsSave=0;if(prevGen!=bank.generation()||prevRev!=snapshot.revision){prevGen=bank.generation();prevRev=snapshot.revision;changed=now;}runtime.storage=persistence.status(bank,snapshot);if(!snapshot.revision)return;const bool saveProfiles=changed&&now-changed>=2000000;if(saveProfiles)changed=0;
    // This is an isolated synthetic owner, with no physical controller or outputs.
    // Never reuse this manufactured maintenance view in operational firmware.
    MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;
    if(thermalMailbox.snapshot().revision&&(thermalMailbox.snapshot().revision>1||thermalJournal.needsMigration())&&!thermalApi.durable()&&thermalJournal.ready()){(void)thermalJournal.commit(thermalIo,thermalMailbox.snapshot(),savedConfig,permit);}
    if(saveProfiles&&(runtime.storage.profiles==DurabilityState::Changed||(runtime.storage.profiles==DurabilityState::NoRecord&&bank.generation()))){auto r=profileJournal.commit(profileIo,bank,permit.view,true);Serial.printf("WEB_USB_PROFILE_SAVE %u\r\n",unsigned(r));}
    if(now>=nextSettingsSave&&(runtime.storage.settings==DurabilityState::Changed||runtime.storage.settings==DurabilityState::NoRecord)){nextSettingsSave=now+2000000;auto r=settingJournal.commit(settingIo,snapshot,savedConfig,permit);Serial.printf("WEB_USB_SETTINGS_SAVE %u\r\n",unsigned(r));}runtime.storage=persistence.status(bank,snapshot);
}
void stopWeb(){hmiDisplay.close();hmiBench.close();localCatalog.invalidate();stopNetworkClock();if(dnsRunning){dns.stop();dnsRunning=false;}if(scanActive)esp_wifi_scan_stop();WiFi.scanDelete();scanActive=false;scanSession.clear();clearPending();if(web){web->https.stop();web->sessions.revokeAll();web.reset();}WiFi.mode(WIFI_OFF);runtime.network={};}
// Single-owner station transition. Never wait for association or DHCP in a loop.
StationJoin stationJoin;uint64_t nextJoinPoll=0;WifiRecord joiningRecord{};bool joiningRemember=false,joiningUserRequest=false;
void clearJoin(){stationJoin.cancel();wipeWifi(joiningRecord);joiningRecord=WifiRecord{};joiningRemember=false;joiningUserRequest=false;}
void configureRadio(){WiFi.persistent(false);WiFi.setAutoReconnect(false);}
bool startListener(bool station,char (&fingerprint)[65]){
    auto ip=station?WiFi.localIP():WiFi.softAPIP();snprintf(authority,sizeof authority,"%u.%u.%u.%u",unsigned(ip[0]),unsigned(ip[1]),unsigned(ip[2]),unsigned(ip[3]));snprintf(origin,sizeof origin,"https://%s",authority);web.emplace();web->conn.setTestRoute(networkRoute);web->conn.setCaptivePortal(!station);Serial.println("WEB_USB_STAGE certificate");if(!certificate(fingerprint)){Serial.println("WEB_USB_FAILED certificate");stopWeb();return false;}Serial.println("WEB_USB_STAGE listener");if(!web->https.start(clockUs(),web->endpoint.linkReady())){Serial.println("WEB_USB_FAILED HTTP/HTTPS listener");stopWeb();return false;}if(!station){dnsRunning=dns.start(53,"*",WiFi.softAPIP());Serial.println(dnsRunning?"WEB_USB_CAPTIVE_DNS_READY":"WEB_USB_CAPTIVE_DNS_FAILED");}return true;
}
void announceListener(bool station,const char* fingerprint){
    Serial.printf("URL=http://%s\r\nHTTPS_URL=%s\r\nCERT_SHA256=%s\r\nWEB_USB_READY %s NO LOGIN PASSWORD - SYNTHETIC ONLY\r\n",authority,origin,fingerprint,station?"STATION":"AP");
    runtime.network={EnrollmentState::Configured,EnrollmentFailure::None,true,true};
}
bool startAp(){
    clearJoin();stopWeb();configureRadio();Serial.println("WEB_USB_STAGE open AP");
    if(!WiFi.mode(WIFI_AP_STA)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK||
       !WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))||
       !WiFi.softAP("Gaggia-RC844-Web-USB",nullptr,6,false,1)){
        Serial.println("WEB_USB_FAILED AP start");stopWeb();return false;
    }
    Serial.println("SSID=Gaggia-RC844-Web-USB (OPEN TEST NETWORK)");char fingerprint[65]{};if(!startListener(false,fingerprint))return false;announceListener(false,fingerprint);return true;
}
bool beginStation(const WifiRecord* wanted,bool remember,bool userRequest){
    if(stationJoin.active()||!wanted||!validWifi(*wanted))return false;
    stopWeb();configureRadio();
    if(!WiFi.mode(WIFI_STA)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK||!stationJoin.begin(clockUs()))return false;
    joiningRecord=*wanted;joiningRemember=remember;joiningUserRequest=userRequest;nextJoinPoll=0;
    // Mains/USB powered test appliance: avoid modem-sleep receive latency.
    // Failure is non-fatal; retain SDK defaults and report the result once.
    Serial.println(esp_wifi_set_ps(WIFI_PS_NONE)==ESP_OK?"WEB_USB_WIFI_PS_DISABLED":"WEB_USB_WIFI_PS_UNCHANGED");
    Serial.println("WEB_USB_WIFI_CONNECTING");WiFi.begin(wanted->ssid,wanted->pass);return true;
}
StationEvidence stationEvidence(){
    StationEvidence e{};e.associated=WiFi.getMode()==WIFI_STA&&WiFi.status()==WL_CONNECTED;
    if(!e.associated)return e;
    wifi_ap_record_t ap{};e.infoAvailable=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
    if(!e.infoAvailable)return e;
    const size_t n=strnlen(reinterpret_cast<const char*>(ap.ssid),sizeof ap.ssid);
    e.exactSsid=n==strlen(joiningRecord.ssid)&&memcmp(ap.ssid,joiningRecord.ssid,n)==0;
    e.supportedAuth=ap.authmode==WIFI_AUTH_WPA2_PSK||ap.authmode==WIFI_AUTH_WPA_WPA2_PSK;
    e.channel=ap.primary;e.hasAddress=uint32_t(WiFi.localIP())!=0;return e;
}
void pollStation(uint64_t now){
    if(!stationJoin.active()||now<nextJoinPoll)return;nextJoinPoll=now+50000;
    const auto result=stationJoin.poll(now,stationEvidence());
    if(result==JoinResult::Pending)return;
    // Only save once the selected association, address and test listener are ready.
    char fingerprint[65]{};
    if(result==JoinResult::Connected&&startListener(true,fingerprint)){
        const auto verified=stationEvidence();
        if(verified.associated&&verified.infoAvailable&&verified.exactSsid&&verified.supportedAuth&&stationChannel24(verified.channel)&&verified.hasAddress){
            if(joiningUserRequest){if(joiningRemember)Serial.println(saveWifi(&joiningRecord)?"WEB_USB_WIFI_SAVED":"WEB_USB_WIFI_SAVE_FAILED");else Serial.println("WEB_USB_WIFI_VOLATILE");}
            announceListener(true,fingerprint);clearJoin();return;
        }
    }
    Serial.println("WEB_USB_WIFI_FALLBACK");if(joiningUserRequest)Serial.println("WEB_USB_WIFI_NOT_CONNECTED");startAp();
}
void webWorker(void*){storageBoot();if(!brewRuntime.boot(machine)){Serial.println("WEB_USB_FAILED synthetic idle");vTaskDelete(nullptr);return;}if(settingJournal.activeSlot()>=0&&!machine.applyDefaultBrewTemperature(savedConfig.thermal.brewTemp,{}))Serial.println("WEB_USB_SETTINGS_RESTORE_FAILED");if(thermalJournal.ready()){const auto t=thermalJournal.value();(void)machine.applyThermalPreferences(float(t.steamC),t.delta!=0,{},false,t.offsetHalf*.5f);}thermalMailbox.consume(machine,{});mailbox.consume(machine,{});runtime.launch=LaunchState::Running;
    WifiRecord wanted{};bool have=loadWifi(wanted);if(!have||!beginStation(&wanted,false,false))startAp();wipeWifi(wanted);uint64_t lastReport=clockUs(),nextControl=0;uint32_t epoch=linkEpoch.load();
    // Aggregate timing only; no per-request logging or secrets. Reset maxima
    // with the existing 10-second serial health report.
    uint64_t prevLoop=clockUs(),maxGap=0,maxWeb=0,maxStorage=0,maxSynthetic=0;
    esp_event_handler_instance_t connected=nullptr,disconnected=nullptr;
    esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STACONNECTED,linkChanged,nullptr,&connected);
    esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,linkChanged,nullptr,&disconnected);
    for(;;){uint64_t now=clockUs();maxGap=std::max(maxGap,now-prevLoop);prevLoop=now;if(dnsRunning)dns.processNextRequest();pollScan(now);
        WifiRecord request{};bool remember=false;int action=usbConfig(request,remember);
        // The accepted HTTP response owns its queued action. USB must not replace it.
        if(action==4){usbScanList();action=0;}
        if(action&&(stationJoin.active()||scanActive||pendingWifi.action)){Serial.println("WEB_USB_WIFI_BUSY");wipeWifi(request);request=WifiRecord{};action=0;remember=false;}
        if(pendingWifi.action&&web){const auto stats=web->https.stats();if(stats.completed!=pendingWifi.completed){request=pendingWifi.record;remember=pendingWifi.remember;action=pendingWifi.action;clearPending();}else if(stats.failed!=pendingWifi.failed)clearPending();}
        if(action&&(stationJoin.active()||scanActive)){Serial.println("WEB_USB_WIFI_BUSY");}
        else if(action==3){Serial.println(web&&startScan(now)?"WEB_USB_WIFI_SCAN_STARTED":"WEB_USB_WIFI_SCAN_FAILED");}
        else if(action==2){Serial.println(saveWifi(nullptr)?"WEB_USB_WIFI_FORGOTTEN":"WEB_USB_WIFI_FORGET_FAILED");startAp();}
        else if(action==1&&!beginStation(&request,remember,true)){Serial.println("WEB_USB_WIFI_NOT_CONNECTED");startAp();}wipeWifi(request);
        pollStation(clockUs());
        if(web){const auto webStart=clockUs();if(apMode()){uint32_t next=linkEpoch.load();if(next!=epoch){web->sessions.revokeAll();epoch=next;}}if(!web->https.step(clockUs(),web->endpoint.linkReady())){Serial.println("WEB_USB_FAILED network/listener; returning to AP");startAp();}maxWeb=std::max(maxWeb,clockUs()-webStart);}
        now=clockUs();pumpWizard.poll(now,brewRuntime.editable(machine));if(!stationJoin.active())pollNetworkClock(now);if(selection.consume(machine,brewRuntime.serviceInput(),now)&&(selection.selected().id||selection.selected().revision||machine.manualSelected()))brewRuntime.selected();profile.pollSelection();mailbox.consume(machine,brewRuntime.serviceInput());thermalMailbox.consume(machine,brewRuntime.serviceInput());thermalApi.poll();if(brewRuntime.editable(machine)){const auto t=clockUs();storagePoll(now);maxStorage=std::max(maxStorage,clockUs()-t);}settings.poll();if(now>=nextControl){nextControl=now+5000;const auto t=clockUs();if(!brewRuntime.failed()&&!brewRuntime.step(now,machine,selection.selected(),trace,latest))Serial.println("WEB_USB_BENCH_STEP_FAILED");maxSynthetic=std::max(maxSynthetic,clockUs()-t);}
        if(now-lastReport>=10000000){lastReport=now;Serial.printf("WEB_USB_HEALTH heap=%lu stack=%lu\r\n",static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)));
            const auto stats=web?web->https.stats():HttpsStats{};
            Serial.printf("WEB_USB_PERF loop_gap_us=%lu web_step_us=%lu storage_us=%lu synthetic_us=%lu accepted=%lu completed=%lu failed=%lu timeouts=%lu\r\n",
                static_cast<unsigned long>(std::min<uint64_t>(maxGap,UINT32_MAX)),static_cast<unsigned long>(std::min<uint64_t>(maxWeb,UINT32_MAX)),static_cast<unsigned long>(std::min<uint64_t>(maxStorage,UINT32_MAX)),static_cast<unsigned long>(std::min<uint64_t>(maxSynthetic,UINT32_MAX)),static_cast<unsigned long>(stats.accepted),static_cast<unsigned long>(stats.completed),static_cast<unsigned long>(stats.failed),static_cast<unsigned long>(stats.timeouts));
            maxGap=maxWeb=maxStorage=maxSynthetic=0;}vTaskDelay(1);
    }
}
}
void setup(){Serial.begin(115200);Serial.println(identity);if(xTaskCreatePinnedToCore(webWorker,"web_usb",32768,nullptr,2,nullptr,0)!=pdPASS)Serial.println("WEB_USB_FAILED task allocation");}
void loop(){delay(1000);}
