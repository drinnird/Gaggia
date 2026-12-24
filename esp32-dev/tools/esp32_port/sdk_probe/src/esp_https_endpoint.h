#pragma once
// ESP-IDF 4.4 / mbedTLS 2.x target candidate. Single station-bound IPv4 listener.
// Local provisioning and a single network owner are prerequisites. No automatic
// radio startup, certificate creation, default secrets or actuator access.
#include <esp_netif.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <mbedtls/ssl.h>
#include <mbedtls/pk.h>
#include <mbedtls/ecp.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/entropy.h>
#include "../../target/HttpsLifecycle.h"
namespace {
using namespace gaggia::target;
class EspHttpsEndpoint {
public:
    EspHttpsEndpoint(WebEntropy rng,void* ctx):rng_(rng),ctx_(ctx){mbedtls_ssl_config_init(&conf_);mbedtls_x509_crt_init(&cert_);mbedtls_pk_init(&key_);mbedtls_ssl_init(&ssl_);}
    EspHttpsEndpoint(const EspHttpsEndpoint&)=delete;EspHttpsEndpoint& operator=(const EspHttpsEndpoint&)=delete;
    ~EspHttpsEndpoint(){shutdown();clearConfig();}
    bool configure(const uint8_t* cert,size_t certLen,const uint8_t* key,size_t keyLen){
#if defined(GAGGIA_OPERATIONAL_HTTP)
        (void)cert;(void)certLen;(void)key;(void)keyLen;
        if(listener_>=0||peer_>=0)return false;
        configured_=true;return true;
#else
        if(listener_>=0||peer_>=0)return false;
        clearConfig();
        if(!rng_||!cert||!key||!certLen||certLen>4096||!keyLen||keyLen>1024)return false;
        // DER only, single P-256 leaf certificate and matching private key.
        // The browser must independently validate hostname, validity and trust.
        if(mbedtls_x509_crt_parse_der(&cert_,cert,certLen)!=0||mbedtls_pk_parse_key(&key_,key,keyLen,nullptr,0)!=0||
           !mbedtls_pk_can_do(&key_,MBEDTLS_PK_ECDSA)||!mbedtls_pk_can_do(&cert_.pk,MBEDTLS_PK_ECDSA)||
           mbedtls_pk_ec(key_)->grp.id!=MBEDTLS_ECP_DP_SECP256R1||mbedtls_pk_check_pair(&cert_.pk,&key_)!=0||
           mbedtls_ssl_config_defaults(&conf_,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)!=0){clearConfig();return false;}
        mbedtls_ssl_conf_min_version(&conf_,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
        mbedtls_ssl_conf_max_version(&conf_,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
        mbedtls_ssl_conf_ciphersuites(&conf_,suites_);
        mbedtls_ssl_conf_rng(&conf_,random,this);
        // No client certificate requested; user auth is the existing password/API layer.
        mbedtls_ssl_conf_authmode(&conf_,MBEDTLS_SSL_VERIFY_NONE);
#if defined(MBEDTLS_SSL_RENEGOTIATION)
        mbedtls_ssl_conf_renegotiation(&conf_,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
        if(mbedtls_ssl_conf_own_cert(&conf_,&cert_,&key_)!=0){clearConfig();return false;}
        configured_=true;return true;
#endif
    }
    bool linkReady()const{const uint32_t ip=stationAddress();return ip!=0&&(!bound_||bound_==ip);}
    bool listen(){
        if(!configured_||listener_>=0)return false;
        const uint32_t address=stationAddress();if(!address)return false;
        listener_=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(listener_<0)return false;
        sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(
#if defined(GAGGIA_OPERATIONAL_HTTP)
        80
#else
        443
#endif
        );local.sin_addr.s_addr=address;
        if(!nonblocking(listener_)||lwip_bind(listener_,reinterpret_cast<const sockaddr*>(&local),sizeof(local))!=0||lwip_listen(listener_,1)!=0){shutdown();return false;}
        bound_=address;
#if defined(GAGGIA_OPERATIONAL_HTTP)
        uint8_t bytes[4]{};std::memcpy(bytes,&address,4);std::snprintf(address_,sizeof address_,"%u.%u.%u.%u",unsigned(bytes[0]),unsigned(bytes[1]),unsigned(bytes[2]),unsigned(bytes[3]));
#endif
        return true;
    }
    AcceptState accept(){
        if(listener_<0||peer_>=0)return AcceptState::Error;
        peer_=lwip_accept(listener_,nullptr,nullptr);
        if(peer_<0)return wouldWait()?AcceptState::Wait:AcceptState::Error;
        int noDelay=1;(void)lwip_setsockopt(peer_,IPPROTO_TCP,TCP_NODELAY,&noDelay,sizeof noDelay);
#if defined(GAGGIA_OPERATIONAL_HTTP)
        if(!nonblocking(peer_)){drop();return AcceptState::Error;}
        return AcceptState::Accepted;
#else
        if(!nonblocking(peer_)||mbedtls_ssl_setup(&ssl_,&conf_)!=0){drop();return AcceptState::Error;}
        mbedtls_ssl_set_bio(&ssl_,this,sendBytes,receiveBytes,nullptr);return AcceptState::Accepted;
#endif
    }
    HandshakeState handshake(){
        if(peer_<0||established_)return HandshakeState::Error;
#if defined(GAGGIA_OPERATIONAL_HTTP)
        established_=true;return HandshakeState::Established;
#else
        const int r=mbedtls_ssl_handshake_step(&ssl_);
        if(r==0){if(ssl_.state==MBEDTLS_SSL_HANDSHAKE_OVER){established_=true;return HandshakeState::Established;}return HandshakeState::Progress;}
        return isWait(r)?HandshakeState::Wait:HandshakeState::Error;
#endif
    }
#if defined(GAGGIA_OPERATIONAL_HTTP)
    bool verifiedTls()const{return false;}
    std::string_view localHttpAddress()const{return address_;}
    HandshakeState closeNotify(){return established_?HandshakeState::Established:HandshakeState::Error;}
    TransportIo read(char* p,size_t n){return established_?plainResult(lwip_recv(peer_,p,n,0)):TransportIo{};}
    TransportIo write(const char* p,size_t n){return established_?plainResult(lwip_send(peer_,p,n,0)):TransportIo{};}
#else
    HandshakeState closeNotify(){if(!established_)return HandshakeState::Error;const int r=mbedtls_ssl_close_notify(&ssl_);return r==0?HandshakeState::Established:isWait(r)?HandshakeState::Wait:HandshakeState::Error;}
    TransportIo read(char* p,size_t n){return established_?ioResult(mbedtls_ssl_read(&ssl_,reinterpret_cast<unsigned char*>(p),n)):TransportIo{};}
    TransportIo write(const char* p,size_t n){return established_?ioResult(mbedtls_ssl_write(&ssl_,reinterpret_cast<const unsigned char*>(p),n)):TransportIo{};}
#endif
    void drop(){established_=false;mbedtls_ssl_free(&ssl_);mbedtls_ssl_init(&ssl_);if(peer_>=0){lwip_close(peer_);peer_=-1;}}
    void shutdown(){drop();if(listener_>=0){lwip_close(listener_);listener_=-1;}bound_=0;}
private:
#if defined(GAGGIA_OPERATIONAL_HTTP)
    static TransportIo plainResult(int r){if(r>0)return {TransportIoState::Progress,size_t(r)};if(r==0)return {TransportIoState::End,0};if(wouldWait())return {TransportIoState::Wait,0};return {};}
    char address_[16]{};
#endif
    inline static const int suites_[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    static uint32_t stationAddress(){wifi_ap_record_t ap{};if(esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return 0;auto* netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");esp_netif_ip_info_t info{};if(!netif||esp_netif_get_ip_info(netif,&info)!=ESP_OK)return 0;return info.ip.addr;}
    static bool nonblocking(int fd){return fcntl(fd,F_SETFL,O_NONBLOCK)==0;}
    static bool wouldWait(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
    static bool isWait(int r){return r==MBEDTLS_ERR_SSL_WANT_READ||r==MBEDTLS_ERR_SSL_WANT_WRITE;}
    static int random(void* ctx,unsigned char* p,size_t n){auto& e=*static_cast<EspHttpsEndpoint*>(ctx);return e.linkReady()&&e.rng_(e.ctx_,p,n)?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;}
    static int sendBytes(void* ctx,const unsigned char* p,size_t n){auto& e=*static_cast<EspHttpsEndpoint*>(ctx);const int r=lwip_send(e.peer_,p,n,0);return r>=0?r:wouldWait()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    static int receiveBytes(void* ctx,unsigned char* p,size_t n){auto& e=*static_cast<EspHttpsEndpoint*>(ctx);const int r=lwip_recv(e.peer_,p,n,0);return r>=0?r:wouldWait()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    static TransportIo ioResult(int r){if(r>0)return {TransportIoState::Progress,size_t(r)};if(isWait(r))return {TransportIoState::Wait,0};if(r==0||r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)return {TransportIoState::End,0};return {};}
    void clearConfig(){configured_=false;mbedtls_ssl_config_free(&conf_);mbedtls_x509_crt_free(&cert_);mbedtls_pk_free(&key_);mbedtls_ssl_config_init(&conf_);mbedtls_x509_crt_init(&cert_);mbedtls_pk_init(&key_);}
    WebEntropy rng_;void* ctx_;mbedtls_ssl_config conf_{};mbedtls_x509_crt cert_{};mbedtls_pk_context key_{};mbedtls_ssl_context ssl_{};int listener_=-1,peer_=-1;uint32_t bound_=0;bool configured_=false,established_=false;
};
}
