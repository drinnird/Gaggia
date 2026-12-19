#pragma once
// Synthetic USB web candidate ONLY. IPv4 listener bound to exactly the active test interface.
// Local runtime owner generates a new certificate for every interface start.
#include <WiFi.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <fcntl.h>
#include <cerrno>
#include <mbedtls/ssl.h>
#include <mbedtls/pk.h>
#include <mbedtls/ecp.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/entropy.h>
#include "../../target/HttpsLifecycle.h"
namespace {
using namespace gaggia::target;
class IsolatedApEndpoint {
public:
    IsolatedApEndpoint(WebEntropy rng,void* ctx):rng_(rng),ctx_(ctx){mbedtls_ssl_config_init(&conf_);mbedtls_x509_crt_init(&cert_);mbedtls_pk_init(&key_);mbedtls_ssl_init(&ssl_);}
    IsolatedApEndpoint(const IsolatedApEndpoint&)=delete;IsolatedApEndpoint& operator=(const IsolatedApEndpoint&)=delete;
    ~IsolatedApEndpoint(){shutdown();clearConfig();}
    bool configure(const uint8_t* cert,size_t certLen,const uint8_t* key,size_t keyLen){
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
    }
    bool linkReady()const{const uint32_t ip=apAddress();return ip!=0&&(!bound_||bound_==ip);}
    bool listen(){
        if(!configured_||listener_>=0)return false;
        const uint32_t address=apAddress();if(!address)return false;
        listener_=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(listener_<0)return false;
        int reuse=1;if(lwip_setsockopt(listener_,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof reuse)!=0){shutdown();return false;}
        sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(443);local.sin_addr.s_addr=address;
        if(!nonblocking(listener_)||lwip_bind(listener_,reinterpret_cast<const sockaddr*>(&local),sizeof(local))!=0||lwip_listen(listener_,1)!=0){shutdown();return false;}
        bound_=address;return true;
    }
    AcceptState accept(){
        if(listener_<0||peer_>=0)return AcceptState::Error;
        peer_=lwip_accept(listener_,nullptr,nullptr);
        if(peer_<0)return wouldWait()?AcceptState::Wait:AcceptState::Error;
        if(!nonblocking(peer_)||mbedtls_ssl_setup(&ssl_,&conf_)!=0){drop();return AcceptState::Error;}
        mbedtls_ssl_set_bio(&ssl_,this,sendBytes,receiveBytes,nullptr);return AcceptState::Accepted;
    }
    HandshakeState handshake(){
        if(peer_<0||established_)return HandshakeState::Error;
        const int r=mbedtls_ssl_handshake_step(&ssl_);
        if(r==0){if(ssl_.state==MBEDTLS_SSL_HANDSHAKE_OVER){established_=true;return HandshakeState::Established;}return HandshakeState::Progress;}
        return isWait(r)?HandshakeState::Wait:HandshakeState::Error;
    }
    HandshakeState closeNotify(){if(!established_)return HandshakeState::Error;const int r=mbedtls_ssl_close_notify(&ssl_);return r==0?HandshakeState::Established:isWait(r)?HandshakeState::Wait:HandshakeState::Error;}
    TransportIo read(char* p,size_t n){return established_?ioResult(mbedtls_ssl_read(&ssl_,reinterpret_cast<unsigned char*>(p),n)):TransportIo{};}
    TransportIo write(const char* p,size_t n){return established_?ioResult(mbedtls_ssl_write(&ssl_,reinterpret_cast<const unsigned char*>(p),n)):TransportIo{};}
    void drop(){established_=false;mbedtls_ssl_free(&ssl_);mbedtls_ssl_init(&ssl_);if(peer_>=0){lwip_close(peer_);peer_=-1;}}
    void shutdown(){drop();if(listener_>=0){lwip_close(listener_);listener_=-1;}bound_=0;}
    void clear(){shutdown();clearConfig();}
private:
    inline static const int suites_[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    static uint32_t apAddress(){const auto mode=WiFi.getMode();if(mode!=WIFI_AP&&mode!=WIFI_STA)return 0;if(mode==WIFI_STA&&WiFi.status()!=WL_CONNECTED)return 0;auto* netif=esp_netif_get_handle_from_ifkey(mode==WIFI_AP?"WIFI_AP_DEF":"WIFI_STA_DEF");esp_netif_ip_info_t info{};if(!netif||esp_netif_get_ip_info(netif,&info)!=ESP_OK||!info.ip.addr||(mode==WIFI_AP&&info.ip.addr!=inet_addr("192.168.4.1")))return 0;return info.ip.addr;}
    static bool nonblocking(int fd){return fcntl(fd,F_SETFL,O_NONBLOCK)==0;}
    static bool wouldWait(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
    static bool isWait(int r){return r==MBEDTLS_ERR_SSL_WANT_READ||r==MBEDTLS_ERR_SSL_WANT_WRITE;}
    static int random(void* ctx,unsigned char* p,size_t n){auto& e=*static_cast<IsolatedApEndpoint*>(ctx);return e.linkReady()&&e.rng_(e.ctx_,p,n)?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;}
    static int sendBytes(void* ctx,const unsigned char* p,size_t n){auto& e=*static_cast<IsolatedApEndpoint*>(ctx);const int r=lwip_send(e.peer_,p,n,0);return r>=0?r:wouldWait()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    static int receiveBytes(void* ctx,unsigned char* p,size_t n){auto& e=*static_cast<IsolatedApEndpoint*>(ctx);const int r=lwip_recv(e.peer_,p,n,0);return r>=0?r:wouldWait()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    static TransportIo ioResult(int r){if(r>0)return {TransportIoState::Progress,size_t(r)};if(isWait(r))return {TransportIoState::Wait,0};if(r==0||r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)return {TransportIoState::End,0};return {};}
    void clearConfig(){configured_=false;mbedtls_ssl_config_free(&conf_);mbedtls_x509_crt_free(&cert_);mbedtls_pk_free(&key_);mbedtls_ssl_config_init(&conf_);mbedtls_x509_crt_init(&cert_);mbedtls_pk_init(&key_);}
    WebEntropy rng_;void* ctx_;mbedtls_ssl_config conf_{};mbedtls_x509_crt cert_{};mbedtls_pk_context key_{};mbedtls_ssl_context ssl_{};int listener_=-1,peer_=-1;uint32_t bound_=0;bool configured_=false,established_=false;
};
}
