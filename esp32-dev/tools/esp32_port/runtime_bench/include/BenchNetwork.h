#pragma once
// WP58: open isolated AP, HTTP and optional TLS, one bounded read-only peer. No machine IO.
// Runs only in the existing Core-0 service task; no controller calls or locks.
#include "BenchHttp.h"
#include <WiFi.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <atomic>
#include <mbedtls/ssl.h>
#include <mbedtls/pk.h>
#include <mbedtls/ecp.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/oid.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl_ciphersuites.h>
namespace gaggia::bench::net {
struct NetworkStats {uint32_t ready=0,epoch=0,epochOk=0,epochBytes=0,apiOk=0,handshakes=0,replies=0,rejected=0,errors=0,timeouts=0,crossEpoch=0,maxStepUs=0,clients=0,httpApi=0,httpsApi=0;};
struct Status {uint32_t epoch=0,rate=0,loaded=0,steps=0,skipped=0,deadlineMiss=0,maxExecUs=0;};
class Network {
public:
    bool begin(){
        WiFi.persistent(false);if(!WiFi.mode(WIFI_AP)){WiFi.mode(WIFI_OFF);return false;}
        // Radio enabled before entropy is requested. No stored SSID or secret.
        // Open AP is restricted to this synthetic-only executable.
        if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))||!WiFi.softAP("Gaggia-WP58-USB",nullptr,6,false,1)){WiFi.mode(WIFI_OFF);return false;}
        mbedtls_ssl_init(&ssl_);mbedtls_ssl_config_init(&conf_);mbedtls_pk_init(&key_);mbedtls_x509_crt_init(&cert_);initialized_=true;
        if(!certificate()||mbedtls_ssl_config_defaults(&conf_,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)!=0){shutdown();return false;}
        mbedtls_ssl_conf_min_version(&conf_,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);mbedtls_ssl_conf_max_version(&conf_,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
        mbedtls_ssl_conf_ciphersuites(&conf_,suites_);mbedtls_ssl_conf_rng(&conf_,random,nullptr);mbedtls_ssl_conf_authmode(&conf_,MBEDTLS_SSL_VERIFY_NONE);
#if defined(MBEDTLS_SSL_RENEGOTIATION)
        mbedtls_ssl_conf_renegotiation(&conf_,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
        if(mbedtls_ssl_conf_own_cert(&conf_,&cert_,&key_)!=0){shutdown();return false;}
        listener_=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(443);local.sin_addr.s_addr=inet_addr("192.168.4.1");
        if(listener_<0||!nonblock(listener_)||lwip_bind(listener_,reinterpret_cast<sockaddr*>(&local),sizeof local)!=0||lwip_listen(listener_,1)!=0){shutdown();return false;}
        plainListener_=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);local.sin_port=htons(80);
        if(plainListener_<0||!nonblock(plainListener_)||lwip_bind(plainListener_,reinterpret_cast<sockaddr*>(&local),sizeof local)!=0||lwip_listen(plainListener_,1)!=0){shutdown();return false;}
        unsigned char hash[32];char fingerprint[65];if(mbedtls_sha256_ret(cert_.raw.p,cert_.raw.len,hash,0)!=0){shutdown();return false;}hex(hash,sizeof hash,fingerprint);
        stats_.ready=1;Serial.printf("WP58_AP ssid=Gaggia-WP58-USB open=1 url=http://192.168.4.1 tls_url=https://192.168.4.1 cert_sha256=%s\r\n",fingerprint);return true;
    }
    const NetworkStats& stats()const{return stats_;}
    // One TLS state operation at a time; sockets never wait on the service.
    // ECC crypto may be expensive, so measure actual elapsed step time.
    void step(uint64_t now,const Status& status,const char* telemetry,const std::atomic<uint32_t>& activeEpoch){
        if(stats_.epoch!=status.epoch){stats_.epoch=status.epoch;stats_.epochOk=stats_.epochBytes=0;}
        if(!stats_.ready)return;
        const uint64_t start=uint64_t(esp_timer_get_time());advance(now,status,telemetry,activeEpoch);const uint64_t spent=uint64_t(esp_timer_get_time())-start;if(spent>stats_.maxStepUs)stats_.maxStepUs=spent>UINT32_MAX?UINT32_MAX:uint32_t(spent);
    }
private:
    enum class State{Accept,Handshake,Read,Write,Close};State state_=State::Accept;
    inline static const int suites_[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
    static void hex(const unsigned char* b,size_t n,char* out){constexpr char digits[]="0123456789abcdef";for(size_t i=0;i<n;++i){out[i*2]=digits[b[i]>>4];out[i*2+1]=digits[b[i]&15];}out[n*2]=0;}
    static int random(void*,unsigned char* data,size_t n){esp_fill_random(data,n);return 0;}
    bool certificate(){
        if(mbedtls_pk_setup(&key_,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))!=0||mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key_),random,nullptr)!=0)return false;
        mbedtls_x509write_cert w;mbedtls_x509write_crt_init(&w);mbedtls_mpi serial;mbedtls_mpi_init(&serial);unsigned char bytes[16];esp_fill_random(bytes,sizeof bytes);bytes[0]=(bytes[0]&0x7f)|1;
        mbedtls_x509write_crt_set_subject_key(&w,&key_);mbedtls_x509write_crt_set_issuer_key(&w,&key_);mbedtls_x509write_crt_set_md_alg(&w,MBEDTLS_MD_SHA256);mbedtls_x509write_crt_set_version(&w,MBEDTLS_X509_CRT_VERSION_3);
        // DER SubjectAltName: single IPv4 address; no DNS, no external PKI.
        static const unsigned char san[]={0x30,0x06,0x87,0x04,192,168,4,1};
        bool ok=mbedtls_mpi_read_binary(&serial,bytes,sizeof bytes)==0&&mbedtls_x509write_crt_set_serial(&w,&serial)==0&&mbedtls_x509write_crt_set_subject_name(&w,"CN=192.168.4.1,O=Gaggia USB Bench")==0&&mbedtls_x509write_crt_set_issuer_name(&w,"CN=192.168.4.1,O=Gaggia USB Bench")==0&&mbedtls_x509write_crt_set_validity(&w,"20250101000000","20350101000000")==0&&mbedtls_x509write_crt_set_basic_constraints(&w,0,-1)==0&&mbedtls_x509write_crt_set_key_usage(&w,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)==0&&mbedtls_x509write_crt_set_extension(&w,MBEDTLS_OID_SUBJECT_ALT_NAME,MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),0,san,sizeof san)==0;
        unsigned char der[1024];int n=ok?mbedtls_x509write_crt_der(&w,der,sizeof der,random,nullptr):-1;ok=n>0&&mbedtls_x509_crt_parse_der(&cert_,der+sizeof der-n,size_t(n))==0;mbedtls_mpi_free(&serial);mbedtls_x509write_crt_free(&w);return ok;
    }
    static bool nonblock(int fd){return fcntl(fd,F_SETFL,O_NONBLOCK)==0;}
    static bool waitSocket(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
    static bool waitTls(int n){return n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE;}
    static int sendBytes(void* ctx,const unsigned char* p,size_t n){auto& a=*static_cast<Network*>(ctx);int r=lwip_send(a.peer_,p,n,0);return r>=0?r:waitSocket()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    static int receiveBytes(void* ctx,unsigned char* p,size_t n){auto& a=*static_cast<Network*>(ctx);int r=lwip_recv(a.peer_,p,n,0);return r>=0?r:waitSocket()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;}
    void drop(uint64_t now){if(peer_>=0){lwip_close(peer_);peer_=-1;}if(tlsPeer_){mbedtls_ssl_free(&ssl_);mbedtls_ssl_init(&ssl_);}state_=State::Accept;nextAccept_=now+100000;used_=sent_=total_=0;route_=Route::Pending;}
    void fail(uint64_t now){++stats_.errors;drop(now);}
    void shutdown(){if(initialized_){drop(0);mbedtls_ssl_free(&ssl_);mbedtls_ssl_config_free(&conf_);mbedtls_pk_free(&key_);mbedtls_x509_crt_free(&cert_);initialized_=false;}if(listener_>=0){lwip_close(listener_);listener_=-1;}if(plainListener_>=0){lwip_close(plainListener_);plainListener_=-1;}WiFi.mode(WIFI_OFF);stats_.ready=0;}
    void advance(uint64_t now,const Status& s,const char* telemetry,const std::atomic<uint32_t>& activeEpoch){
        if(state_==State::Accept){if(now<nextAccept_)return;if(now>=nextClientPoll_){stats_.clients=WiFi.softAPgetStationNum();nextClientPoll_=now+1000000;}// Alternate listener preference so ordinary browser traffic cannot starve TLS.
            tlsPeer_=preferTls_;preferTls_=!preferTls_;
            peer_=lwip_accept(tlsPeer_?listener_:plainListener_,nullptr,nullptr);
            if(peer_<0){if(!waitSocket())++stats_.errors;tlsPeer_=!tlsPeer_;peer_=lwip_accept(tlsPeer_?listener_:plainListener_,nullptr,nullptr);}
            if(peer_<0){if(!waitSocket())++stats_.errors;nextAccept_=now+10000;return;}
            if(!nonblock(peer_)){fail(now);return;}
            acceptedEpoch_=s.epoch;
            if(tlsPeer_){if(mbedtls_ssl_setup(&ssl_,&conf_)!=0){fail(now);return;}mbedtls_ssl_set_bio(&ssl_,this,sendBytes,receiveBytes,nullptr);state_=State::Handshake;deadline_=now+5000000;}
            else {state_=State::Read;deadline_=now+3000000;}
            return;}
        if(now>=deadline_){++stats_.timeouts;drop(now);return;}
        if(state_==State::Handshake){int r=mbedtls_ssl_handshake_step(&ssl_);if(r==0){if(ssl_.state==MBEDTLS_SSL_HANDSHAKE_OVER){++stats_.handshakes;state_=State::Read;deadline_=now+3000000;}return;}if(!waitTls(r))fail(now);return;}
        if(state_==State::Read){int r=tlsPeer_?mbedtls_ssl_read(&ssl_,reinterpret_cast<unsigned char*>(request_+used_),sizeof request_-used_):receiveBytes(this,reinterpret_cast<unsigned char*>(request_+used_),sizeof request_-used_);if(r<=0){if(!waitTls(r)){if(r==0||r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)drop(now);else fail(now);}return;}used_+=size_t(r);route_=parse({request_,used_},tlsPeer_);if(route_==Route::Pending)return;responseEpoch_=s.epoch;if(!response(s,telemetry)){fail(now);return;}state_=State::Write;deadline_=now+3000000;return;}
        if(state_==State::Write){const size_t count=std::min<size_t>(1024,total_-sent_);int r=tlsPeer_?mbedtls_ssl_write(&ssl_,reinterpret_cast<unsigned char*>(reply_+sent_),count):sendBytes(this,reinterpret_cast<unsigned char*>(reply_+sent_),count);if(r<=0){if(!waitTls(r))fail(now);return;}sent_+=size_t(r);if(sent_==total_){++stats_.replies;if(route_==Route::Status){++stats_.apiOk;if(tlsPeer_)++stats_.httpsApi;else ++stats_.httpApi;if(acceptedEpoch_==s.epoch&&responseEpoch_==s.epoch&&activeEpoch.load(std::memory_order_acquire)==s.epoch){++stats_.epochOk;stats_.epochBytes+=uint32_t(total_);}else ++stats_.crossEpoch;}state_=State::Close;deadline_=now+500000;}return;}
        if(!tlsPeer_){drop(now);return;}const int r=mbedtls_ssl_close_notify(&ssl_);if(r==0||!waitTls(r))drop(now);
    }
    bool response(const Status& s,const char* telemetry){
        const char* body="Not found\n";const char* type="text/plain; charset=utf-8";const char* code="404 Not Found";
        if(route_==Route::Page){body=page;type="text/html; charset=utf-8";code="200 OK";}
        else if(route_==Route::Script){body=script;type="application/javascript; charset=utf-8";code="200 OK";}
        else if(route_==Route::Status){const auto n=std::snprintf(json_,sizeof json_,"{\"revision\":58,\"synthetic_only\":true,\"epoch\":%u,\"rate\":%u,\"loaded\":%s,\"steps\":%u,\"skipped\":%u,\"deadline_miss\":%u,\"max_exec_us\":%u,\"handshakes\":%u,\"api_ok\":%u,\"http_api\":%u,\"https_api\":%u,\"heap\":%lu,\"telemetry\":%s}",s.epoch,s.rate,s.loaded?"true":"false",s.steps,s.skipped,s.deadlineMiss,s.maxExecUs,stats_.handshakes,stats_.apiOk,stats_.httpApi,stats_.httpsApi,static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),telemetry?telemetry:"null");if(n<0||size_t(n)>=sizeof json_)return false;body=json_;type="application/json";code="200 OK";}
        else {++stats_.rejected;if(route_==Route::Reject){body="Bad request\n";code="400 Bad Request";}}
        const size_t n=std::strlen(body);const int k=std::snprintf(reply_,sizeof reply_,"HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; img-src data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n\r\n",code,type,unsigned(n));if(k<0||size_t(k)+n>sizeof reply_)return false;std::memcpy(reply_+k,body,n);total_=size_t(k)+n;sent_=0;return true;
    }
    int listener_=-1,plainListener_=-1,peer_=-1;bool initialized_=false,tlsPeer_=true,preferTls_=true;uint64_t deadline_=0,nextAccept_=0,nextClientPoll_=0;uint32_t acceptedEpoch_=0,responseEpoch_=0;size_t used_=0,sent_=0,total_=0;Route route_=Route::Pending;NetworkStats stats_{};
    mbedtls_ssl_context ssl_{};mbedtls_ssl_config conf_{};mbedtls_pk_context key_{};mbedtls_x509_crt cert_{};char request_[requestCap]{},reply_[4096]{},json_[2600]{};
};
}
