// Compile-only Wi-Fi ownership candidate. No startup from setup/loop.
#include <WiFi.h>
#include <mdns.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <atomic>
#include <cstring>
#include <string_view>
#include "../../target/StationOwner.h"
#include "../../target/LocalDiscovery.h"
#include "../../target/LocalEnrollment.h"
#include "../../target/TaskLaunch.h"
namespace gaggia::target {bool enrollmentBeginKdf(std::string_view);PasswordWork enrollmentStepKdf();bool enrollmentInstallKdf();void enrollmentClearLogin();}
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
        // Do not take over an unrelated radio owner.
        if(WiFi.getMode()!=WIFI_OFF)return false;
        WiFi.persistent(false);WiFi.setAutoReconnect(false);radioOwned_=true;
        if(!WiFi.mode(WIFI_STA)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){shutdown();return false;}
        if(esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,this,&wifiHandler_)!=ESP_OK||
           esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,event,this,&ipHandler_)!=ESP_OK){shutdown();return false;}
        wifi_config_t config{};
        std::memcpy(config.sta.ssid,ssid.data(),ssid.size());std::memcpy(config.sta.password,password.data(),password.size());
        config.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;config.sta.pmf_cfg.capable=true;
        const bool ok=esp_wifi_set_config(WIFI_IF_STA,&config)==ESP_OK;
        volatile uint8_t* p=reinterpret_cast<volatile uint8_t*>(&config);for(size_t i=0;i<sizeof(config);++i)p[i]=0;
        if(!ok){shutdown();return false;}
        prepared_=true;return true;
    }
    bool beginAttempt(){if(!prepared_)return false;invalidate();return esp_wifi_connect()==ESP_OK;}
    void cancelAttempt(){invalidate();if(prepared_)(void)esp_wifi_disconnect();}
    StationLink link()const{
        const auto epoch=epoch_.load(std::memory_order_acquire);
        if(!prepared_||!gotIp_.load(std::memory_order_acquire))return {0,epoch};
        wifi_ap_record_t ap{};esp_netif_ip_info_t info{};auto* netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if(!netif||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK||esp_netif_get_ip_info(netif,&info)!=ESP_OK)return {0,epoch};
        if(!gotIp_.load(std::memory_order_acquire)||epoch!=epoch_.load(std::memory_order_acquire))return {0,epoch};
        return {info.ip.addr,epoch};
    }
    void shutdown(){
        prepared_=false;invalidate();
        if(radioOwned_){(void)esp_wifi_disconnect();if(WiFi.mode(WIFI_OFF))radioOwned_=false;}
        if(wifiHandler_&&esp_event_handler_instance_unregister(WIFI_EVENT,ESP_EVENT_ANY_ID,wifiHandler_)==ESP_OK)wifiHandler_=nullptr;
        if(ipHandler_&&esp_event_handler_instance_unregister(IP_EVENT,ESP_EVENT_ANY_ID,ipHandler_)==ESP_OK)ipHandler_=nullptr;
    }
private:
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
    std::atomic<uint32_t> epoch_{0};std::atomic<bool> gotIp_{false};esp_event_handler_instance_t wifiHandler_=nullptr,ipHandler_=nullptr;bool prepared_=false,radioOwned_=false;
};
struct EspService {
    bool start(uint64_t now){return gaggia_https_listener_link_check(1,now,true,nullptr,0,nullptr,0)!=0;}
    bool step(uint64_t now){return gaggia_https_listener_link_check(2,now,true,nullptr,0,nullptr,0)!=0;}
    void stop(){(void)gaggia_https_listener_link_check(4,0,false,nullptr,0,nullptr,0);}
};
struct EspDiscovery {
    bool start(){if(mdns_init()!=ESP_OK)return false;started=true;if(mdns_hostname_set("gaggia")!=ESP_OK||mdns_service_add(nullptr,"_https","_tcp",443,nullptr,0)!=ESP_OK){stop();return false;}return true;}
    void stop(){if(started){mdns_free();started=false;}}
    bool started=false;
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
    bool networkStep(uint64_t now,bool serviceAllowed){return owner.step(now,true,serviceAllowed);}
    StationLink link()const{return owner.state()==StationState::Online?radio.link():StationLink{};}
    bool beginKdf(std::string_view pass){return enrollmentBeginKdf(pass);}
    PasswordWork stepKdf(){return enrollmentStepKdf();}
    bool installKdf(){return enrollmentInstallKdf();}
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
struct PendingEnrollment {
    std::array<char,32> ssid{};std::array<char,63> wifi{};std::array<char,128> owner{};
    std::array<uint8_t,4096> cert{};std::array<uint8_t,1024> key{};
    size_t ns=0,nw=0,no=0,nc=0,nk=0;bool ready=false;
    void wipe(){auto clear=[](auto& a){volatile uint8_t* ptr=reinterpret_cast<volatile uint8_t*>(a.data());for(size_t i=0;i<a.size();++i)ptr[i]=0;};clear(ssid);clear(wifi);clear(owner);clear(cert);clear(key);ns=nw=no=nc=nk=0;ready=false;}
    EnrollmentInput input()const{return {{ssid.data(),ns},{wifi.data(),nw},{owner.data(),no},cert.data(),nc,key.data(),nk};}
};
PendingEnrollment pendingEnrollment;
std::atomic<bool> operationalNetworkAllowed{false};
bool serviceBooted=false;
EnrollmentPublication operationalEnrollmentStatus;
}
// Only before launch; the trusted caller must serialize staging and launch.
LaunchState shadowLaunchState();
bool stageOperationalEnrollment(const EnrollmentInput& in,bool trustedLocal){
    if(!trustedLocal||shadowLaunchState()!=LaunchState::Dormant||pendingEnrollment.ready||serviceBooted||!validEnrollmentInput(in))return false;
    auto& p=pendingEnrollment;p.ns=in.ssid.size();p.nw=in.wifiPassword.size();p.no=in.ownerPassword.size();p.nc=in.certLen;p.nk=in.keyLen;
    std::memcpy(p.ssid.data(),in.ssid.data(),p.ns);std::memcpy(p.wifi.data(),in.wifiPassword.data(),p.nw);std::memcpy(p.owner.data(),in.ownerPassword.data(),p.no);std::memcpy(p.cert.data(),in.cert,p.nc);std::memcpy(p.key.data(),in.key,p.nk);p.ready=true;operationalNetworkAllowed.store(true,std::memory_order_release);return true;
}
void cancelOperationalEnrollmentBeforeService(){pendingEnrollment.wipe();operationalNetworkAllowed.store(false,std::memory_order_release);}
void revokeOperationalNetwork(){operationalNetworkAllowed.store(false,std::memory_order_release);}
void pollProfileService();
EnrollmentStatus readOperationalEnrollmentStatus(){return operationalEnrollmentStatus.snapshot();}
void pollOperationalServices(uint64_t now){
    // Same task owns profile/calibration API and TLS callbacks. UART and
    // controller remain independent. No duplicate service task or connection.
    pollProfileService();const bool allowed=operationalNetworkAllowed.load(std::memory_order_acquire);
    if(!serviceBooted){serviceBooted=true;if(pendingEnrollment.ready&&allowed)(void)enrollment.start(now,true,true,pendingEnrollment.input());pendingEnrollment.wipe();}
    if(!allowed){if(enrollment.state()!=EnrollmentState::Off)enrollment.stop();}
    else if(enrollment.state()!=EnrollmentState::Off&&enrollment.state()!=EnrollmentState::Failed)(void)enrollment.step(now,true,true,true);
    operationalEnrollmentStatus.publish({enrollment.state(),enrollment.failure(),allowed,allowed&&enrollment.state()==EnrollmentState::Configured&&owner.serving()});
}
}
