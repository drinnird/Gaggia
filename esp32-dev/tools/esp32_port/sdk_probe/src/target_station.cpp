#include <memory>
#include <new>
#include "../../target/OnlineProfileService.h"
#include "../../target/MachineNameService.h"
// Compile-only Wi-Fi ownership candidate. No startup from setup/loop.
#include <WiFi.h>
#include <mdns.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <esp_sntp.h>
#include <ctime>
#include "../../isolated_web/src/NetworkClock.h"
#include "../../isolated_web/src/ScanSession.h"
#include "../../target/LiveTelemetry.h"
#include <atomic>
#include <cstring>
#include <cstdio>
#include <string_view>
#include "../../target/StationOwner.h"
#include "../../target/StationRejoin.h"
#include "../../target/LocalDiscovery.h"
#include "../../target/LocalEnrollment.h"
#include "../../target/StoredEnrollment.h"
#include "../../target/EnrollmentTransaction.h"
#include "../../target/TaskLaunch.h"
namespace gaggia::target {bool operationalInterfaceOnly();MachineName operationalMachineName();OnlineProfileService& operationalOnlineProfiles();bool peekTelemetry(LiveTelemetry&);bool enrollmentBeginKdf(std::string_view);PasswordWork enrollmentStepKdf();bool enrollmentInstallKdf();bool enrollmentInstallStoredVerifier(const PasswordRecord&);void enrollmentClearLogin();}
extern "C" unsigned gaggia_https_listener_link_check(unsigned,uint64_t,bool,const uint8_t*,size_t,const uint8_t*,size_t);
namespace {
using namespace gaggia::target;
// Static lifetime: callbacks never hold a pointer to a destructed object.
// Exclusive radio ownership is mandatory. No AP fallback or saved SDK credentials.
class EspStation {
public:
    bool prepared()const{return prepared_;}
    bool available()const{return !prepared_&&!radioOwned_&&!wifiHandler_&&!ipHandler_&&WiFi.getMode()==WIFI_OFF;}
    bool prepare(std::string_view ssid,std::string_view password){
        if(prepared_||radioOwned_||wifiHandler_||ipHandler_||ssid.empty()||ssid.size()>32||password.size()<8||password.size()>63)return false;
        if(ssid.find('\0')!=std::string_view::npos||password.find('\0')!=std::string_view::npos)return false;
        if(!prepareRadio())return false;
        wifi_config_t config{};
        std::memcpy(config.sta.ssid,ssid.data(),ssid.size());std::memcpy(config.sta.password,password.data(),password.size());
        config.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;config.sta.pmf_cfg.capable=true;
        const bool ok=esp_wifi_set_config(WIFI_IF_STA,&config)==ESP_OK;
        volatile uint8_t* p=reinterpret_cast<volatile uint8_t*>(&config);for(size_t i=0;i<sizeof(config);++i)p[i]=0;
        if(!ok){shutdown();return false;}
        std::memcpy(expected_.data(),ssid.data(),ssid.size());expectedSize_=ssid.size();prepared_=true;return true;
    }
    bool discovery()const{return prepared_&&discovery_;}
    bool prepareDiscovery(){if(prepared_||radioOwned_||wifiHandler_||ipHandler_||!prepareRadio())return false;prepared_=true;discovery_=true;return true;}
    bool credentials(StationCredentials& out)const{
        wifi_config_t c{};const bool read=prepared_&&!discovery_&&esp_wifi_get_config(WIFI_IF_STA,&c)==ESP_OK;
        const bool ok=read&&out.set({reinterpret_cast<const char*>(c.sta.ssid),strnlen(reinterpret_cast<const char*>(c.sta.ssid),sizeof c.sta.ssid)},
            {reinterpret_cast<const char*>(c.sta.password),strnlen(reinterpret_cast<const char*>(c.sta.password),sizeof c.sta.password)});
        volatile uint8_t* p=reinterpret_cast<volatile uint8_t*>(&c);for(size_t i=0;i<sizeof c;++i)p[i]=0;return ok;
    }
    bool matches(std::string_view ssid)const{
        wifi_ap_record_t ap{};if(!link().ready()||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK||ap.primary<1||ap.primary>14)return false;
        return (ap.authmode==WIFI_AUTH_WPA2_PSK||ap.authmode==WIFI_AUTH_WPA_WPA2_PSK)&&ssid==std::string_view(reinterpret_cast<const char*>(ap.ssid),strnlen(reinterpret_cast<const char*>(ap.ssid),sizeof ap.ssid));
    }
    bool beginAttempt(){if(!prepared_||discovery_)return false;invalidate();return esp_wifi_connect()==ESP_OK;}
    void cancelAttempt(){invalidate();if(prepared_)(void)esp_wifi_disconnect();}
    StationLink link()const{
        const auto epoch=epoch_.load(std::memory_order_acquire);
        if(!prepared_||discovery_||!gotIp_.load(std::memory_order_acquire))return {0,epoch};
        wifi_ap_record_t ap{};esp_netif_ip_info_t info{};auto* netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if(!netif||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK||esp_netif_get_ip_info(netif,&info)!=ESP_OK)return {0,epoch};
        if(ap.primary<1||ap.primary>14||(ap.authmode!=WIFI_AUTH_WPA2_PSK&&ap.authmode!=WIFI_AUTH_WPA_WPA2_PSK)||std::string_view(expected_.data(),expectedSize_)!=std::string_view(reinterpret_cast<const char*>(ap.ssid),strnlen(reinterpret_cast<const char*>(ap.ssid),sizeof ap.ssid)))return {0,epoch};
        if(!gotIp_.load(std::memory_order_acquire)||epoch!=epoch_.load(std::memory_order_acquire))return {0,epoch};
        return {info.ip.addr,epoch};
    }
    void shutdown(){
        prepared_=false;discovery_=false;expected_.fill(0);expectedSize_=0;invalidate();
        if(radioOwned_){(void)esp_wifi_disconnect();if(WiFi.mode(WIFI_OFF))radioOwned_=false;}
        if(wifiHandler_&&esp_event_handler_instance_unregister(WIFI_EVENT,ESP_EVENT_ANY_ID,wifiHandler_)==ESP_OK)wifiHandler_=nullptr;
        if(ipHandler_&&esp_event_handler_instance_unregister(IP_EVENT,ESP_EVENT_ANY_ID,ipHandler_)==ESP_OK)ipHandler_=nullptr;
    }
private:
    bool prepareRadio(){
        // Do not take over an unrelated radio owner.
        if(WiFi.getMode()!=WIFI_OFF)return false;
        WiFi.persistent(false);WiFi.setAutoReconnect(false);radioOwned_=true;
        if(!WiFi.mode(WIFI_STA)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){shutdown();return false;}
        if(esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,this,&wifiHandler_)!=ESP_OK||
           esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,event,this,&ipHandler_)!=ESP_OK){shutdown();return false;}
        return true;
    }
    void invalidate(){gotIp_.store(false,std::memory_order_release);epoch_.fetch_add(1,std::memory_order_acq_rel);}
    static void event(void* arg,esp_event_base_t base,int32_t id,void* data){
        auto& r=*static_cast<EspStation*>(arg);
        if(base==WIFI_EVENT&&(id==WIFI_EVENT_STA_DISCONNECTED||id==WIFI_EVENT_STA_STOP))r.invalidate();
        else if(base==IP_EVENT&&id==IP_EVENT_STA_LOST_IP)r.invalidate();
        else if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
            const auto* info=static_cast<const ip_event_got_ip_t*>(data);
            if(!info||info->ip_changed)r.invalidate();
            r.gotIp_.store(true,std::memory_order_release);
        }
    }
    std::array<char,32> expected_{};size_t expectedSize_=0;
    std::atomic<uint32_t> epoch_{0};std::atomic<bool> gotIp_{false};esp_event_handler_instance_t wifiHandler_=nullptr,ipHandler_=nullptr;bool prepared_=false,radioOwned_=false,discovery_=false;
};
struct EspService {
    bool start(uint64_t now){return gaggia_https_listener_link_check(1,now,true,nullptr,0,nullptr,0)!=0;}
    bool step(uint64_t now){return gaggia_https_listener_link_check(2,now,true,nullptr,0,nullptr,0)!=0;}
    void stop(){(void)gaggia_https_listener_link_check(4,0,false,nullptr,0,nullptr,0);}
};
#if defined(GAGGIA_OPERATIONAL_HTTP)
constexpr char WebDiscoveryType[]="_http";constexpr unsigned WebDiscoveryPort=80;
#else
constexpr char WebDiscoveryType[]="_https";constexpr unsigned WebDiscoveryPort=443;
#endif
struct EspDiscovery {
    bool start(){if(mdns_init()!=ESP_OK)return false;started=true;const auto name=operationalMachineName();if(mdns_hostname_set("gaggia")!=ESP_OK||mdns_service_add(name.data(),WebDiscoveryType,"_tcp",WebDiscoveryPort,nullptr,0)!=ESP_OK){stop();return false;}advertised=name;return true;}
    void refresh(uint64_t now){if(!started||now<nextAttempt)return;const auto name=operationalMachineName();if(name==advertised)return;nextAttempt=now+2000000;if(mdns_service_instance_name_set(WebDiscoveryType,"_tcp",name.data())==ESP_OK)advertised=name;}
    void stop(){if(started){mdns_free();started=false;}}
    bool started=false;MachineName advertised{};uint64_t nextAttempt=0;
};
EspStation radio;EspService https;EspDiscovery mdns;
LocalDiscoveryService<EspService,EspDiscovery> service{https,mdns};
StationOwner<EspStation,decltype(service)> owner{radio,service,{20000000,1000000,60000000,2000000}};
}
// Only a trusted local network owner can invoke this fixture. Local provisioning
// provides SSID/password and the existing TLS/password records separately.
extern "C" __attribute__((noinline)) unsigned gaggia_station_owner_link_check(unsigned op,uint64_t now,bool allowNetwork,bool allowService,std::string_view ssid,std::string_view password,gaggia::target::StationStats& stats){
    if(op==0){if(!allowNetwork||owner.state()!=gaggia::target::StationState::Disabled||!radio.prepare(ssid,password))return 0;if(!owner.start(now)){radio.shutdown();return 0;}return 1;}
    if(op==1)return owner.step(now,allowNetwork,allowService);
    if(op==2){owner.stop();return 1;}
    if(op==3){stats=owner.stats();return unsigned(owner.state());}
    if(op==4)return service.advertised()?1:0;
    if(op==5)return service.discoveryFailures();
    return 0;
}

// All operations must run in the same future service owner, never in an
// ISR, control/sensor task, HTTP handler or automatic boot path.
namespace {
struct EspEnrollmentBackend {
    bool acquire(){
        if(acquired||owner.state()!=StationState::Disabled||!radio.available()||!gaggia_https_listener_link_check(5,0,false,nullptr,0,nullptr,0))return false;
        acquired=true;enrollmentClearLogin();return true;
    }
    bool configureTls(const uint8_t* cert,size_t n,const uint8_t* key,size_t k){
        tlsOwned=gaggia_https_listener_link_check(0,0,true,cert,n,key,k)!=0;return tlsOwned;
    }
    bool startRadio(uint64_t now,std::string_view ssid,std::string_view pass){
        // Even a partially failed prepare can require another teardown attempt.
        // EspStation::shutdown only releases resources it actually acquired.
        radioOwned=true;
        if(!radio.prepare(ssid,pass))return false;
        return owner.start(now);
    }
    bool startDiscovery(){radioOwned=true;return radio.prepareDiscovery();}
    bool recoverDiscovery(){owner.stop();return startDiscovery();}
    bool networkStep(uint64_t now,bool serviceAllowed){return radio.discovery()&&owner.state()==StationState::Disabled?true:owner.step(now,true,serviceAllowed);}
    StationLink link()const{return owner.state()==StationState::Online?radio.link():StationLink{};}
    bool beginKdf(std::string_view pass){return enrollmentBeginKdf(pass);}
    PasswordWork stepKdf(){return enrollmentStepKdf();}
    bool installKdf(){return enrollmentInstallKdf();}
    bool installStoredVerifier(const PasswordRecord& verifier){return enrollmentInstallStoredVerifier(verifier);}
    void release(){
        if(!acquired)return;
        if(radioOwned){owner.stop();radioOwned=false;}
        if(tlsOwned){(void)gaggia_https_listener_link_check(3,0,false,nullptr,0,nullptr,0);tlsOwned=false;}
        enrollmentClearLogin();acquired=false;
    }
    bool acquired=false,tlsOwned=false,radioOwned=false;
};
EspEnrollmentBackend enrollmentBackend;
LocalEnrollment<EspEnrollmentBackend> enrollment{enrollmentBackend,{60000000,180000000}};
}
namespace gaggia::target {bool stageOperationalEnrollment(const EnrollmentInput&,bool);EnrollmentStatus readOperationalEnrollmentStatus();}
// Compile-only local enrollment entry point. Existing raw fixture anchors
// are alternatives for compile inspection, not concurrent runtime owners.
extern "C" __attribute__((noinline)) unsigned gaggia_local_enrollment_link_check(unsigned op,uint64_t now,bool trustedLocal,bool allowNetwork,bool allowService,const gaggia::target::EnrollmentInput& input){
    switch(op){
    case 0:return enrollment.start(now,trustedLocal,allowNetwork,input)?1:0;
    case 1:return enrollment.step(now,trustedLocal,allowNetwork,allowService)?1:0;
    case 2:enrollment.stop();return 1;
    case 3:return unsigned(enrollment.state());
    case 4:return unsigned(enrollment.failure());
    case 5:return allowNetwork&&gaggia::target::stageOperationalEnrollment(input,trustedLocal);
    case 6:{const auto s=gaggia::target::readOperationalEnrollmentStatus();return unsigned(s.state)|(unsigned(s.failure)<<8)|(unsigned(s.allowed)<<16)|(unsigned(s.serving)<<17);}
    default:return 0;
    }
}

namespace gaggia::target {
// Trusted boot/commissioning owner only, before launching any project tasks.
// No HTTP, HMI, automatic discovery or stored password authority. This probe
// has no caller and no operational provisioning UI. The service task owns all
// subsequent network operations. An unconfigured startup stays offline.
namespace {
std::unique_ptr<PendingEnrollment> pendingEnrollment;
// A trusted protected-storage owner must authenticate and bind the entire
// payload to this device before staging. Plaintext is held only in RAM.
std::unique_ptr<StoredEnrollmentPayload> pendingStored;
StoredEnrollmentInput pendingStoredInput{};
bool pendingStoredReady=false;
void clearPendingStored(){pendingStored.reset();wipePasswordBytes(pendingStoredInput.verifier.digest);wipePasswordBytes(pendingStoredInput.verifier.salt);pendingStoredInput={};pendingStoredReady=false;}
std::atomic<bool> operationalNetworkAllowed{false};
bool serviceBooted=false;
EnrollmentAuthority credentialAuthority{};
bool localEnrollmentStore=false;
WifiSaveState wifiSave=WifiSaveState::Unavailable;
uint64_t wifiSaveAt=0;
StationCredentials wifiSaveCandidate;
StationLink wifiSaveLink{};
void clearWifiSave(WifiSaveState state){wifiSaveCandidate.clear();wifiSaveLink={};wifiSaveAt=0;wifiSave=state;}
bool wifiSavePending(){return wifiSave==WifiSaveState::PendingSave||wifiSave==WifiSaveState::PendingForget;}
EnrollmentPublication operationalEnrollmentStatus;
webbench::NetworkClock operationalClock;
// Same service task and station owner as enrollment and HTTPS. Discovery
// never takes over the radio or saves credentials. Explicit local rejoin
// uses this same owner, with RAM-only rollback.
webbench::ScanSession operationalScan;
StationRejoin<EspStation,decltype(owner)> wifiRejoin{radio,owner};
bool scanActive=false;uint32_t scanEpoch=0;
bool scanIdle(uint64_t now){LiveTelemetry t{};return peekTelemetry(t)&&t.committed&&displayFresh(now,t)&&t.view.mode==MachineMode::Idle&&t.switchesReleased;}
// The locked composition has no controller, display, or actuator backend.
// Only passive scans may use this exception; rejoin/save retain scanIdle.
bool passiveScanAllowed(uint64_t now){return operationalInterfaceOnly()||scanIdle(now);}
StationLink scanLink(){return !wifiRejoin.busy()&&operationalNetworkAllowed.load(std::memory_order_acquire)&&enrollment.state()==EnrollmentState::Configured&&owner.state()==StationState::Online?radio.link():StationLink{};}
bool scanAvailable(){return !wifiRejoin.busy()&&operationalNetworkAllowed.load(std::memory_order_acquire)&&enrollment.state()==EnrollmentState::Configured&&(radio.discovery()||scanLink().ready());}
void pollScan(uint64_t now){
    const auto link=radio.link();const bool available=scanAvailable();
    if(!scanActive){if(!available||link.epoch!=scanEpoch)operationalScan.clear();return;}
    if(WiFi.getMode()==WIFI_OFF){scanActive=false;operationalScan.clear();WiFi.scanDelete();return;}
    const int16_t count=WiFi.scanComplete();
    if(!available||link.epoch!=scanEpoch||!passiveScanAllowed(now)||operationalScan.expired(now)){
        operationalScan.fail();if(count==WIFI_SCAN_RUNNING){(void)esp_wifi_scan_stop();return;}
    }
    if(count==WIFI_SCAN_RUNNING)return;
    scanActive=false;
    if(operationalScan.state()!=webbench::ScanState::Running||count<0){operationalScan.fail();WiFi.scanDelete();return;}
    std::array<String,webbench::WifiScanCatalog::maxInput> names{};
    std::array<webbench::ScanInput,webbench::WifiScanCatalog::maxInput> rows{};size_t n=0;
    for(int i=0;i<count&&i<int(rows.size());++i){
        const auto channel=WiFi.channel(i);if(channel<1||channel>14)continue;
        names[n]=WiFi.SSID(i);const auto auth=WiFi.encryptionType(i);
        rows[n]={{names[n].c_str(),names[n].length()},uint16_t(channel==14?2484:2407+5*channel),int16_t(WiFi.RSSI(i)),auth==WIFI_AUTH_WPA2_PSK?lcd_preview::ScanAuth::Wpa2Psk:auth==WIFI_AUTH_WPA_WPA2_PSK?lcd_preview::ScanAuth::MixedWpaWpa2Psk:lcd_preview::ScanAuth::Unsupported};++n;
    }
    if(!operationalScan.publish(operationalScan.token(),rows.data(),n))operationalScan.fail();
    WiFi.scanDelete();
}

bool ntpRunning=false;uint32_t ntpEpoch=0;uint64_t nextClockPoll=0;
void stopOperationalClock(){operationalClock.networkLost();if(ntpRunning){esp_sntp_stop();ntpRunning=false;}}
void pollOperationalClock(uint64_t now,bool allowed){
    const auto link=allowed&&owner.state()==StationState::Online?radio.link():StationLink{};
    if(!link.ready()){stopOperationalClock();return;}
    if(ntpRunning&&ntpEpoch!=link.epoch)stopOperationalClock();
    if(!ntpRunning){
        esp_sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
        esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
        esp_sntp_setservername(0,"pool.ntp.org");esp_sntp_setservername(1,"time.cloudflare.com");
        esp_sntp_set_sync_interval(3600000);esp_sntp_init();ntpRunning=true;ntpEpoch=link.epoch;nextClockPoll=now;
    }
    if(now>=nextClockPoll){nextClockPoll=now+1000000;
        if(esp_sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED)(void)operationalClock.observe(now,static_cast<int64_t>(time(nullptr)));
    }
}
}
// Only before launch; the trusted caller must serialize staging and launch.
LaunchState shadowLaunchState();
JournalResult readCommissionedEnrollment(const EnrollmentAuthority&,const MaintenanceStoragePermit&,EnrollmentPlaintext&);
JournalResult writeCommissionedEnrollment(const EnrollmentAuthority&,const StoredEnrollmentInput*,bool,const MaintenanceStoragePermit&,EnrollmentPlaintext&);
JournalResult accessLocalEnrollment(const StoredEnrollmentInput*,const MaintenanceStoragePermit&,EnrollmentPlaintext&);
bool stageLocalEnrollmentStore(){
    if(shadowLaunchState()!=LaunchState::Dormant||serviceBooted||credentialAuthority.valid()||localEnrollmentStore)return false;
    localEnrollmentStore=true;wifiSave=WifiSaveState::Idle;return true;
}
bool stageEnrollmentAuthority(const EnrollmentAuthority& authority){
    if(shadowLaunchState()!=LaunchState::Dormant||serviceBooted||localEnrollmentStore||credentialAuthority.valid()||!authority.valid())return false;
    credentialAuthority=authority;wifiSave=WifiSaveState::Idle;return true;
}
void discardEnrollmentAuthority(){if(shadowLaunchState()==LaunchState::Dormant){credentialAuthority={};localEnrollmentStore=false;clearWifiSave(WifiSaveState::Unavailable);}}
WifiSaveState operationalWifiSaveState(){return wifiSave;}
bool operationalWifiStoragePending(){return wifiSavePending();}
bool operationalWifiSaveAvailable(){return (localEnrollmentStore||credentialAuthority.valid())&&!wifiSavePending()&&enrollment.state()==EnrollmentState::Configured;}
bool requestOperationalWifiSave(uint64_t now,bool forget){
    if(!operationalWifiSaveAvailable()||!scanIdle(now)||scanActive||wifiRejoin.busy()||operationalOnlineProfiles().busy())return false;
    if(!forget){
        if(wifiSave==WifiSaveState::Saved||wifiRejoin.state()!=RejoinState::Connected||!scanLink().ready()||!radio.credentials(wifiSaveCandidate)||!radio.matches(wifiSaveCandidate.ssid())){wifiSaveCandidate.clear();return false;}
        wifiSaveLink=scanLink();if(!wifiSaveLink.ready()){wifiSaveCandidate.clear();return false;}
    }
    wifiSaveAt=now;wifiSave=forget?WifiSaveState::PendingForget:WifiSaveState::PendingSave;return true;
}
// Only invoked from the existing controller-owned storage transaction.
// Keep credential material in bounded RAM and wipe it after every result.
JournalResult flushOperationalWifiSave(const MaintenanceStoragePermit& permit){
    if(!wifiSavePending())return JournalResult::Unchanged;
    if(!permit.allowed()||(!localEnrollmentStore&&(!credentialAuthority.valid()||!credentialAuthority.held(credentialAuthority.context))))return JournalResult::Busy;
    const bool forget=wifiSave==WifiSaveState::PendingForget;
    std::unique_ptr<EnrollmentPlaintext> plain(new(std::nothrow) EnrollmentPlaintext);
    if(!plain){clearWifiSave(WifiSaveState::Failed);return JournalResult::Unavailable;}
    JournalResult result=JournalResult::Unavailable;
    if(!forget){const auto link=scanLink();if(!link.ready()||link.epoch!=wifiSaveLink.epoch||link.ipv4!=wifiSaveLink.ipv4||!radio.matches(wifiSaveCandidate.ssid())){clearWifiSave(WifiSaveState::Failed);return JournalResult::Conflict;}}
    result=localEnrollmentStore?accessLocalEnrollment(nullptr,permit,*plain):readCommissionedEnrollment(credentialAuthority,permit,*plain);
    if(result==JournalResult::Ok){
        std::unique_ptr<StoredEnrollmentPayload> record(new(std::nothrow) StoredEnrollmentPayload);
        StoredEnrollmentInput input{};
        if(record&&record->decodeAuthenticated(plain->data(),plain->Size,true,input,
#if defined(GAGGIA_OPERATIONAL_HTTP)
            localEnrollmentStore
#else
            false
#endif
        )){
            input.offline=forget;input.ssid=forget?std::string_view{}:wifiSaveCandidate.ssid();input.wifiPassword=forget?std::string_view{}:wifiSaveCandidate.pass();
            result=localEnrollmentStore?accessLocalEnrollment(&input,permit,*plain):writeCommissionedEnrollment(credentialAuthority,&input,false,permit,*plain);
        }else result=JournalResult::Corrupt;
        wipePasswordBytes(input.verifier.digest);wipePasswordBytes(input.verifier.salt);
    }else if(result==JournalResult::Empty)result=JournalResult::Unavailable;
    const bool ok=result==JournalResult::Ok;
    clearWifiSave(ok?(forget?WifiSaveState::Forgotten:WifiSaveState::Saved):WifiSaveState::Failed);
    if(ok&&forget){
        // Preserve TLS/verifier, withdraw listener and credentials; return to
        // discovery-only radio. No AP, passwordless login or hidden reconnect.
        wifiRejoin.reset();owner.stop();stopOperationalClock();operationalScan.clear();operationalOnlineProfiles().cancel();
        if(!radio.prepareDiscovery()){enrollment.stop();operationalNetworkAllowed.store(false,std::memory_order_release);}
    }
    return ok?JournalResult::Ok:result;
}
void cancelOperationalWifiSave(){if(wifiSavePending())clearWifiSave(WifiSaveState::Failed);}
bool stageOperationalEnrollment(const EnrollmentInput& in,bool trustedLocal){
    if(!trustedLocal||shadowLaunchState()!=LaunchState::Dormant||serviceBooted||pendingStoredReady||pendingEnrollment)return false;
    std::unique_ptr<PendingEnrollment> candidate(new(std::nothrow) PendingEnrollment);
    if(!candidate||!candidate->stage(in))return false;
    pendingEnrollment=std::move(candidate);
    operationalNetworkAllowed.store(true,std::memory_order_release);return true;
}
bool stageOperationalStoredEnrollment(const uint8_t* authenticatedPayload,size_t size,bool trustedLocal,bool authenticated){
    if(!trustedLocal||!authenticated||shadowLaunchState()!=LaunchState::Dormant||serviceBooted||bool(pendingEnrollment)||pendingStoredReady)return false;
    pendingStored.reset(new(std::nothrow) StoredEnrollmentPayload);
    if(!pendingStored||!pendingStored->decodeAuthenticated(authenticatedPayload,size,authenticated,pendingStoredInput,
#if defined(GAGGIA_OPERATIONAL_HTTP)
        true
#else
        false
#endif
    )){clearPendingStored();return false;}
    pendingStoredReady=true;operationalNetworkAllowed.store(true,std::memory_order_release);return true;
}
void cancelOperationalEnrollmentBeforeService(){pendingEnrollment.reset();clearPendingStored();operationalNetworkAllowed.store(false,std::memory_order_release);}
void revokeOperationalNetwork(){operationalNetworkAllowed.store(false,std::memory_order_release);}
void pollProfileService();
const webbench::ScanSession& operationalWifiScan(){return operationalScan;}
bool operationalWifiReady(){return scanLink().ready();}
// Read-only projection of the service-owned, validated station association.
// Never expose credentials or a stale association from a different link epoch.
bool operationalWifiDetails(char (&ssidHex)[65],char (&ip)[16],int& rssi){
    const auto before=scanLink();wifi_ap_record_t ap{};
    if(!before.ready()||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return false;
    const auto after=scanLink();if(!after.ready()||after.epoch!=before.epoch||after.ipv4!=before.ipv4)return false;
    constexpr char hex[]="0123456789abcdef";const auto len=strnlen(reinterpret_cast<const char*>(ap.ssid),32);
    for(size_t i=0;i<len;++i){const auto c=ap.ssid[i];ssidHex[2*i]=hex[c>>4];ssidHex[2*i+1]=hex[c&15];}ssidHex[2*len]=0;
    uint8_t bytes[4]{};std::memcpy(bytes,&after.ipv4,4);const int n=std::snprintf(ip,sizeof ip,"%u.%u.%u.%u",unsigned(bytes[0]),unsigned(bytes[1]),unsigned(bytes[2]),unsigned(bytes[3]));
    rssi=int(ap.rssi);return n>0&&size_t(n)<sizeof ip;
}
bool operationalWifiDiscoveryReady(){return scanAvailable();}
bool startOperationalWifiScan(uint64_t now){
    if(wifiSavePending()||operationalOnlineProfiles().busy()||!passiveScanAllowed(now)||scanActive||wifiRejoin.busy())return false;
    // Explicit refresh after a saved network disappears. Do not disconnect a
    // healthy association; stop stale retries before entering discovery.
    if(!scanAvailable()&&operationalNetworkAllowed.load(std::memory_order_acquire)&&enrollment.state()==EnrollmentState::Configured&&!radio.link().ready()){
        stopOperationalClock();if(!enrollmentBackend.recoverDiscovery()){enrollment.stop();return false;}
    }
    const auto link=radio.link();if(!scanAvailable()||!operationalScan.begin(now))return false;
    scanEpoch=link.epoch;WiFi.scanDelete();
    if(WiFi.scanNetworks(true,false)==WIFI_SCAN_FAILED){operationalScan.fail();return false;}
    scanActive=true;return true;
}
// Local panel route only. The scan token/index and exact SSID must still match.
// This is explicitly a session connection, not a credential commit.
bool startOperationalManualWifiJoin(uint64_t now,std::string_view ssid,std::string_view pass){
    if(wifiSavePending()||operationalOnlineProfiles().busy()||scanActive||!scanAvailable()||!scanIdle(now)||!lcd_preview::validWifiCredentials(ssid,pass))return false;
    stopOperationalClock();const bool accepted=radio.discovery()?wifiRejoin.beginFirst(now,true,ssid,pass):wifiRejoin.begin(now,true,ssid,pass);
    if(accepted){operationalScan.clear();if(localEnrollmentStore||credentialAuthority.valid())clearWifiSave(WifiSaveState::Idle);}
    return accepted;
}
bool startOperationalWifiJoin(uint64_t now,uint64_t token,size_t index,std::string_view ssid,std::string_view pass){
    const auto* row=operationalScan.row(token,index);if(!row||!row->supported||row->exactName()!=ssid)return false;
    return startOperationalManualWifiJoin(now,ssid,pass);
}
RejoinState operationalWifiJoinState(){return wifiRejoin.state();}
void cancelOperationalWifiJoin(uint64_t now){wifiRejoin.cancel(now);}
// Same service-task owner only. Recheck the actual link and its epoch before
// exposing a time value; no cached time on disconnect/reconnect.
webbench::ClockReading readOperationalClock(uint64_t now){
    if(!operationalNetworkAllowed.load(std::memory_order_acquire)||!ntpRunning||owner.state()!=StationState::Online)return {};
    const auto link=radio.link();if(!link.ready()||link.epoch!=ntpEpoch)return {};
    auto result=operationalClock.read(now,true);if(result.state!=webbench::ClockReading::Synced)result.utc=0;return result;
}
EnrollmentStatus readOperationalEnrollmentStatus(){return operationalEnrollmentStatus.snapshot();}
void pollOperationalServices(uint64_t now){
    // Same task owns profile/calibration API and TLS callbacks. UART and
    // controller remain independent. No duplicate service task or connection.
    const bool allowed=operationalNetworkAllowed.load(std::memory_order_acquire);
    if(!serviceBooted){
        serviceBooted=true;
        if(allowed&&pendingStoredReady){const auto& r=pendingStoredInput;
#if defined(GAGGIA_OPERATIONAL_HTTP)
            // Existing trusted-LAN HTTP mode does not use TLS or owner login.
            // Existing legacy records remain readable and are not rewritten.
            (void)enrollment.restoreHttp(now,true,true,r.offline,r.ssid,r.wifiPassword);
#else
            if(r.offline)(void)enrollment.restoreOffline(now,true,true,true,r.cert,r.certLen,r.key,r.keyLen,r.verifier);else (void)enrollment.restore(now,true,true,true,r.ssid,r.wifiPassword,r.cert,r.certLen,r.key,r.keyLen,r.verifier);
#endif
        }
        else if(bool(pendingEnrollment)&&allowed)(void)enrollment.start(now,true,true,pendingEnrollment->input());
        pendingEnrollment.reset();clearPendingStored();
    }
    if(!allowed){cancelOperationalWifiSave();wifiRejoin.reset();if(enrollment.state()!=EnrollmentState::Off)enrollment.stop();}
    else if(wifiRejoin.busy()){
        wifiRejoin.poll(now,true,scanIdle(now));
        if(wifiRejoin.state()==RejoinState::Failed){wifiRejoin.reset();if(!enrollmentBackend.recoverDiscovery())enrollment.stop();}
    }else if(wifiRejoin.state()==RejoinState::Failed){wifiRejoin.reset();if(enrollment.state()!=EnrollmentState::Off&&!enrollmentBackend.recoverDiscovery())enrollment.stop();}
    else if(enrollment.state()!=EnrollmentState::Off&&enrollment.state()!=EnrollmentState::Failed)(void)enrollment.step(now,true,true,true);
    if(wifiSavePending()){
        LiveTelemetry live{};const bool fresh=peekTelemetry(live)&&live.committed&&displayFresh(now,live)&&live.switchesReleased;
        if(now<wifiSaveAt||now-wifiSaveAt>=60000000||!fresh||(live.view.mode!=MachineMode::Idle&&live.view.mode!=MachineMode::Storage))cancelOperationalWifiSave();
        else if(wifiSave==WifiSaveState::PendingSave){const auto link=scanLink();if(!link.ready()||link.epoch!=wifiSaveLink.epoch||link.ipv4!=wifiSaveLink.ipv4)cancelOperationalWifiSave();}
    }
    const bool enabled=operationalNetworkAllowed.load(std::memory_order_acquire);
    operationalEnrollmentStatus.publish({enrollment.state(),enrollment.failure(),enabled,enabled&&enrollment.state()==EnrollmentState::Configured&&owner.serving()});
    pollOperationalClock(now,allowed&&!wifiRejoin.busy());pollScan(now);operationalOnlineProfiles().poll(now,scanLink(),scanIdle(now)&&!scanActive,readOperationalClock(now).state==webbench::ClockReading::Synced);pollProfileService();mdns.refresh(now);
}
}
