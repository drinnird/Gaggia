// GAGGIA WP60 RC8.4.3 WEB USB CANDIDATE - MACHINE DISCONNECTED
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
#include <mbedtls/oid.h>
#include <mbedtls/sha256.h>
#include <atomic>
#include <optional>
#include <nvs.h>
#include <esp_partition.h>
#include "../../target/PersistenceOwner.h"
#include "SyntheticWebInputs.h"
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
constexpr char identity[]="GAGGIA WP60 RC8.4.3 WEB USB CANDIDATE - MACHINE DISCONNECTED";
char authority[16]="192.168.4.1",origin[24]="https://192.168.4.1";
std::atomic<uint32_t> linkEpoch{0};
uint64_t clockUs(){return uint64_t(esp_timer_get_time())+10000000;}
void linkChanged(void*,esp_event_base_t,int32_t,void*){linkEpoch.fetch_add(1,std::memory_order_release);}
bool entropy(void*,uint8_t* out,size_t count){if((WiFi.getMode()!=WIFI_AP&&WiFi.getMode()!=WIFI_STA)||!out||!count)return false;esp_fill_random(out,count);return true;}
int certRng(void*,unsigned char* out,size_t size){return entropy(nullptr,out,size)?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;}
void hex(const uint8_t* data,size_t n,char* out){constexpr char digits[]="0123456789abcdef";for(size_t i=0;i<n;++i){out[2*i]=digits[data[i]>>4];out[2*i+1]=digits[data[i]&15];}out[n*2]=0;}
ProfileLibrary bank(limits);ProfileSelection selection;ProfileApi profile(bank,selection,limits,{20,1000000});
MachineShadow machine(config());BrewSettingsMailbox mailbox;MachineSettingsApi settings(mailbox);
SharedTrace<64> trace;LiveTelemetry latest{};OperationalStatus runtime{};
bool live(LiveTelemetry& out){out=latest;return true;}
bool summary(TraceSummary& out){return trace.summary(out);}
TraceRead tracePage(uint64_t id,uint64_t ordinal,TracePage& out){return trace.page(id,ordinal,out);}
bool status(OperationalStatus& out){out=runtime;return true;}
MonitorApi monitor({live,summary,tracePage,nullptr,status});
CommunityPreviewApi community({80000,100000,12000,8000,180000,200000,100000,30000,5000});
wizard::WizardUiApi calibration;
struct WebRuntime {
    WebSessions sessions{{authority,origin,900000000,28800000000ULL,1000000,10}};
    AuthenticatedProfileApi auth{sessions,profile,&monitor,&community,&settings,&calibration};
    HeaderAuthenticatedProfileApi headers{auth};
    OwnerLogin<EspHmac> login{sessions,{authority,origin,60000000,30000000,5}};
    WebConnection<EspHmac> conn{login,sessions,headers,{3000000,30000000,8000000},entropy,nullptr};
    IsolatedApEndpoint endpoint{entropy,nullptr};
    WebTransportPump<WebConnection<EspHmac>,IsolatedApEndpoint> pump{conn,endpoint};
    HttpsLifecycle<decltype(pump),IsolatedApEndpoint> https{pump,endpoint,{10000000,1000000,10000}};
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
// 0 none, 1 join, 2 forget. At most 256 bytes serviced per worker slice.
int usbConfig(WifiRecord& r,bool& remember){for(unsigned i=0;i<256&&Serial.available();++i){int c=Serial.read();if(c=='\r')continue;if(c!='\n'){if(serialUsed<sizeof serialLine-1)serialLine[serialUsed++]=char(c);else serialOverflow=true;continue;}int result=0;std::string_view line(serialLine,serialUsed);if(!serialOverflow){if(line=="GAGGIA_WIFI_FORGET")result=2;else if(line.substr(0,12)=="GAGGIA_WIFI "&&line.size()>15&&(line[12]=='0'||line[12]=='1')&&line[13]==' '){auto split=line.find(' ',14);if(split!=line.npos&&decodeHex(line.substr(14,split-14),r.ssid,sizeof r.ssid)&&decodeHex(line.substr(split+1),r.pass,sizeof r.pass)&&validWifi(r)){remember=line[12]=='1';result=1;}}}eraseWebMemory(serialLine,sizeof serialLine);serialUsed=0;serialOverflow=false;if(result)return result;wipeWifi(r);r=WifiRecord{};Serial.println("WEB_USB_WIFI_INVALID");}return 0;}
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
TestSlotIo profileIo(0),settingIo(0x8000);ProfileJournal profileJournal;BrewSettingsJournal settingJournal;PersistenceOwner persistence(profileJournal,settingJournal);
MachineSettings savedConfig=config();
void storageBoot(){auto r=persistence.boot(profileIo,settingIo,bank,savedConfig,{true,true,true});Serial.printf("WEB_USB_STORAGE_BOOT profiles=%u settings=%u\r\n",unsigned(r.profiles),unsigned(r.settings));}
void storagePoll(uint64_t now){static uint32_t prevGen=0,prevRev=0;static uint64_t changed=0;const auto snapshot=mailbox.snapshot();if(prevGen!=bank.generation()||prevRev!=snapshot.revision){prevGen=bank.generation();prevRev=snapshot.revision;changed=now;}runtime.storage=persistence.status(bank,snapshot);if(!changed||now-changed<2000000||!snapshot.revision)return;changed=0;
    // This is an isolated synthetic owner, with no physical controller or outputs.
    // Never reuse this manufactured maintenance view in operational firmware.
    MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;
    if(runtime.storage.profiles==DurabilityState::Changed||(runtime.storage.profiles==DurabilityState::NoRecord&&bank.generation())){auto r=profileJournal.commit(profileIo,bank,permit.view,true);Serial.printf("WEB_USB_PROFILE_SAVE %u\r\n",unsigned(r));}
    if(runtime.storage.settings==DurabilityState::Changed||runtime.storage.settings==DurabilityState::NoRecord){auto r=settingJournal.commit(settingIo,snapshot,savedConfig,permit);Serial.printf("WEB_USB_SETTINGS_SAVE %u\r\n",unsigned(r));}runtime.storage=persistence.status(bank,snapshot);
}
void stopWeb(){if(web){web->https.stop();web->sessions.revokeAll();web.reset();}WiFi.mode(WIFI_OFF);runtime.network={};}
bool startWeb(const WifiRecord* wanted){stopWeb();WiFi.persistent(false);WiFi.setAutoReconnect(false);bool station=false;
    if(wanted&&validWifi(*wanted)){Serial.println("WEB_USB_WIFI_CONNECTING");if(WiFi.mode(WIFI_STA)&&esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK){WiFi.begin(wanted->ssid,wanted->pass);uint64_t deadline=clockUs()+20000000;while((WiFi.status()!=WL_CONNECTED||uint32_t(WiFi.localIP())==0)&&clockUs()<deadline)vTaskDelay(pdMS_TO_TICKS(100));station=WiFi.status()==WL_CONNECTED&&uint32_t(WiFi.localIP())!=0;}}
    if(!station){if(wanted)Serial.println("WEB_USB_WIFI_FALLBACK");WiFi.mode(WIFI_OFF);Serial.println("WEB_USB_STAGE open AP");if(!WiFi.mode(WIFI_AP)){Serial.println("WEB_USB_FAILED wifi mode");return false;}if(esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){Serial.println("WEB_USB_FAILED wifi storage");return false;}if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))){Serial.println("WEB_USB_FAILED AP address");return false;}if(!WiFi.softAP("Gaggia-RC843-Web-USB",nullptr,6,false,1)){Serial.println("WEB_USB_FAILED AP start");return false;}Serial.println("SSID=Gaggia-RC843-Web-USB (OPEN TEST NETWORK)");}
    auto ip=station?WiFi.localIP():WiFi.softAPIP();snprintf(authority,sizeof authority,"%u.%u.%u.%u",unsigned(ip[0]),unsigned(ip[1]),unsigned(ip[2]),unsigned(ip[3]));snprintf(origin,sizeof origin,"https://%s",authority);web.emplace();char fingerprint[65]{};Serial.println("WEB_USB_STAGE certificate");if(!certificate(fingerprint)){Serial.println("WEB_USB_FAILED certificate");stopWeb();return false;}Serial.println("WEB_USB_STAGE listener");if(!web->https.start(clockUs(),web->endpoint.linkReady())){Serial.println("WEB_USB_FAILED HTTPS listener");stopWeb();return false;}Serial.printf("URL=%s\r\nCERT_SHA256=%s\r\nWEB_USB_READY %s NO LOGIN PASSWORD - SYNTHETIC ONLY\r\n",origin,fingerprint,station?"STATION":"AP");runtime.network={EnrollmentState::Configured,EnrollmentFailure::None,true,true};return true;
}
void webWorker(void*){storageBoot();if(!enterIdle(machine)){Serial.println("WEB_USB_FAILED synthetic idle");vTaskDelete(nullptr);return;}if(settingJournal.activeSlot()>=0&&!machine.applyDefaultBrewTemperature(savedConfig.thermal.brewTemp,{}))Serial.println("WEB_USB_SETTINGS_RESTORE_FAILED");mailbox.consume(machine,{});if(!seedTrace(clockUs()-6000000,trace,latest)){Serial.println("WEB_USB_FAILED trace seed");vTaskDelete(nullptr);return;}runtime.launch=LaunchState::Running;
    WifiRecord wanted{};bool have=loadWifi(wanted);startWeb(have?&wanted:nullptr);wipeWifi(wanted);uint64_t lastReport=clockUs();uint32_t epoch=linkEpoch.load();
    esp_event_handler_instance_t connected=nullptr,disconnected=nullptr;
    esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STACONNECTED,linkChanged,nullptr,&connected);
    esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,linkChanged,nullptr,&disconnected);
    for(;;){uint64_t now=clockUs();WifiRecord request{};bool remember=false;int action=usbConfig(request,remember);if(action==2){Serial.println(saveWifi(nullptr)?"WEB_USB_WIFI_FORGOTTEN":"WEB_USB_WIFI_FORGET_FAILED");startWeb(nullptr);}else if(action==1){bool up=startWeb(&request);if(up&&WiFi.getMode()==WIFI_STA){if(remember)Serial.println(saveWifi(&request)?"WEB_USB_WIFI_SAVED":"WEB_USB_WIFI_SAVE_FAILED");else Serial.println("WEB_USB_WIFI_VOLATILE");}else Serial.println("WEB_USB_WIFI_NOT_CONNECTED");}wipeWifi(request);
        if(web){if(WiFi.getMode()==WIFI_AP){uint32_t next=linkEpoch.load();if(next!=epoch){web->sessions.revokeAll();epoch=next;}}if(!web->https.step(clockUs(),web->endpoint.linkReady())){Serial.println("WEB_USB_FAILED network/listener; returning to AP");startWeb(nullptr);}}
        now=clockUs();refreshSample(now,latest);selection.consume(machine,{});profile.pollSelection();mailbox.consume(machine,{});settings.poll();storagePoll(now);
        if(now-lastReport>=10000000){lastReport=now;Serial.printf("WEB_USB_HEALTH heap=%lu stack=%lu\r\n",static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)));}vTaskDelay(1);
    }
}
}
void setup(){Serial.begin(115200);Serial.println(identity);if(xTaskCreatePinnedToCore(webWorker,"web_usb",32768,nullptr,2,nullptr,0)!=pdPASS)Serial.println("WEB_USB_FAILED task allocation");}
void loop(){delay(1000);}
