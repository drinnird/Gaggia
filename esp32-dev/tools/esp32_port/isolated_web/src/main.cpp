// GAGGIA WP60 RC8.4.2 WEB USB CANDIDATE - MACHINE DISCONNECTED
// Standalone original ESP32 powered only by USB; no physical machine I/O.
// All data and settings are volatile synthetic fixtures, not machine recipes.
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
constexpr char identity[]="GAGGIA WP60 RC8.4.2 WEB USB CANDIDATE - MACHINE DISCONNECTED";
constexpr char authority[]="192.168.4.1",origin[]="https://192.168.4.1";
std::atomic<uint32_t> linkEpoch{0};
uint64_t clockUs(){return uint64_t(esp_timer_get_time())+10000000;}
void linkChanged(void*,esp_event_base_t,int32_t,void*){linkEpoch.fetch_add(1,std::memory_order_release);}
bool entropy(void*,uint8_t* out,size_t count){if(WiFi.getMode()!=WIFI_AP||!out||!count)return false;esp_fill_random(out,count);return true;}
int certRng(void*,unsigned char* out,size_t size){return entropy(nullptr,out,size)?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;}
void hex(const uint8_t* data,size_t n,char* out){constexpr char digits[]="0123456789abcdef";for(size_t i=0;i<n;++i){out[2*i]=digits[data[i]>>4];out[2*i+1]=digits[data[i]&15];}out[n*2]=0;}
bool randomPassword(char (&out)[33]){uint8_t bytes[16]{};if(!entropy(nullptr,bytes,sizeof bytes))return false;hex(bytes,sizeof bytes,out);eraseWebMemory(reinterpret_cast<char*>(bytes),sizeof bytes);return true;}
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
WebSessions sessions({authority,origin,900000000,28800000000ULL,1000000,10});
AuthenticatedProfileApi auth(sessions,profile,&monitor,&community,&settings,&calibration);
HeaderAuthenticatedProfileApi headers(auth);OwnerLogin<EspHmac> login(sessions,{authority,origin,60000000,30000000,5});
WebConnection<EspHmac> conn(login,sessions,headers,{3000000,30000000,8000000},entropy,nullptr);
IsolatedApEndpoint endpoint(entropy,nullptr);WebTransportPump<WebConnection<EspHmac>,IsolatedApEndpoint> pump(conn,endpoint);
HttpsLifecycle<decltype(pump),IsolatedApEndpoint> https(pump,endpoint,{10000000,1000000,10000});
// Ephemeral certificate generated locally; the browser must validate its
// fingerprint via the independently connected USB serial console.
bool certificate(char (&fingerprint)[65]){
    mbedtls_pk_context key;mbedtls_pk_init(&key);mbedtls_x509write_cert w;mbedtls_x509write_crt_init(&w);mbedtls_mpi serial;mbedtls_mpi_init(&serial);
    uint8_t bytes[16]{},der[1024]{},privateDer[512]{},hash[32]{};
    bool ok=entropy(nullptr,bytes,sizeof bytes)&&mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))==0&&mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key),certRng,nullptr)==0;
    bytes[0]=(bytes[0]&0x7f)|1;
    if(ok){mbedtls_x509write_crt_set_subject_key(&w,&key);mbedtls_x509write_crt_set_issuer_key(&w,&key);mbedtls_x509write_crt_set_md_alg(&w,MBEDTLS_MD_SHA256);mbedtls_x509write_crt_set_version(&w,MBEDTLS_X509_CRT_VERSION_3);
        static const unsigned char san[]={0x30,0x06,0x87,0x04,192,168,4,1};
        ok=mbedtls_mpi_read_binary(&serial,bytes,sizeof bytes)==0&&mbedtls_x509write_crt_set_serial(&w,&serial)==0&&mbedtls_x509write_crt_set_subject_name(&w,"CN=192.168.4.1,O=Gaggia USB Web Test")==0&&mbedtls_x509write_crt_set_issuer_name(&w,"CN=192.168.4.1,O=Gaggia USB Web Test")==0&&mbedtls_x509write_crt_set_validity(&w,"20250101000000","20350101000000")==0&&mbedtls_x509write_crt_set_basic_constraints(&w,0,-1)==0&&mbedtls_x509write_crt_set_key_usage(&w,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)==0&&mbedtls_x509write_crt_set_extension(&w,MBEDTLS_OID_SUBJECT_ALT_NAME,MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),0,san,sizeof san)==0;
    }
    int n=ok?mbedtls_x509write_crt_der(&w,der,sizeof der,certRng,nullptr):-1,k=ok?mbedtls_pk_write_key_der(&key,privateDer,sizeof privateDer):-1;
    ok=n>0&&k>0&&endpoint.configure(der+sizeof der-n,size_t(n),privateDer+sizeof privateDer-k,size_t(k))&&mbedtls_sha256_ret(der+sizeof der-n,size_t(n),hash,0)==0;
    if(ok)hex(hash,sizeof hash,fingerprint);
    eraseWebMemory(reinterpret_cast<char*>(privateDer),sizeof privateDer);mbedtls_mpi_free(&serial);mbedtls_x509write_crt_free(&w);mbedtls_pk_free(&key);return ok;
}
esp_event_handler_instance_t connected=nullptr,disconnected=nullptr,stopped=nullptr;
void fail(const char* reason){https.stop();endpoint.clear();sessions.revokeAll();login.clear();if(connected)esp_event_handler_instance_unregister(WIFI_EVENT,WIFI_EVENT_AP_STACONNECTED,connected);if(disconnected)esp_event_handler_instance_unregister(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,disconnected);if(stopped)esp_event_handler_instance_unregister(WIFI_EVENT,WIFI_EVENT_AP_STOP,stopped);WiFi.mode(WIFI_OFF);Serial.printf("WEB_USB_FAILED %s\r\n",reason);}
void webWorker(void*){
    char apPassword[33]{},ownerPassword[33]{},fingerprint[65]{};
    WiFi.persistent(false);WiFi.setAutoReconnect(false);
    bool ok=enterIdle(machine)&&WiFi.mode(WIFI_AP)&&esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK&&randomPassword(apPassword)&&randomPassword(ownerPassword)&&WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))&&WiFi.softAP("Gaggia-RC842-Web-USB",apPassword,6,false,1)&&esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STACONNECTED,linkChanged,nullptr,&connected)==ESP_OK&&esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STADISCONNECTED,linkChanged,nullptr,&disconnected)==ESP_OK&&esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_AP_STOP,linkChanged,nullptr,&stopped)==ESP_OK&&certificate(fingerprint);
    LocalPasswordProvision<EspHmac> provision;PasswordRecord record{};
    if(ok){ok=provision.begin(ownerPassword,PasswordRecord::MinRounds,entropy,nullptr);const auto start=clockUs();while(ok){auto work=provision.step(PasswordJob<EspHmac>::MaxSlice);if(work==PasswordWork::Done)break;if(work!=PasswordWork::Pending||clockUs()-start>=60000000){ok=false;break;}vTaskDelay(1);}ok=ok&&provision.take(record)&&login.installLocal(record)&&login.ready();}
    wipePasswordBytes(record.digest);wipePasswordBytes(record.salt);provision.cancel();
    mailbox.consume(machine,{});ok=ok&&seedTrace(clockUs()-6000000,trace,latest)&&https.start(clockUs(),endpoint.linkReady());
    if(ok){Serial.printf("%s\r\nSSID=Gaggia-RC842-Web-USB\r\nAP_PASSWORD=%s\r\nOWNER_PASSWORD=%s\r\nURL=%s\r\nCERT_SHA256=%s\r\nRAM ONLY - NEVER CONNECT MACHINE\r\n",identity,apPassword,ownerPassword,origin,fingerprint);runtime.launch=LaunchState::Running;runtime.network={EnrollmentState::Configured,EnrollmentFailure::None,true,true};}
    eraseWebMemory(apPassword,sizeof apPassword);eraseWebMemory(ownerPassword,sizeof ownerPassword);
    if(!ok){fail("startup");vTaskDelete(nullptr);return;}
    uint32_t epoch=linkEpoch.load(std::memory_order_acquire);uint64_t lastReport=clockUs();
    for(;;){uint64_t now=clockUs();const auto current=linkEpoch.load(std::memory_order_acquire);
        if(current!=epoch){https.stop();sessions.revokeAll();epoch=current;if(!https.start(now,endpoint.linkReady())){fail("link change");break;}}
        refreshSample(now,latest);selection.consume(machine,{});profile.pollSelection();mailbox.consume(machine,{});settings.poll();
        if(!https.step(now,endpoint.linkReady())){fail("listener stopped");break;}
        if(now-lastReport>=10000000){lastReport=now;Serial.printf("WEB_USB_HEALTH heap=%lu stack=%lu tls=%lu completed=%lu\r\n",static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)),static_cast<unsigned long>(https.stats().established),static_cast<unsigned long>(https.stats().completed));}
        vTaskDelay(1);
    }
    vTaskDelete(nullptr);
}
}
void setup(){Serial.begin(115200);Serial.println(identity);if(xTaskCreatePinnedToCore(webWorker,"web_usb",32768,nullptr,2,nullptr,0)!=pdPASS)Serial.println("WEB_USB_FAILED task allocation");}
void loop(){delay(1000);}
