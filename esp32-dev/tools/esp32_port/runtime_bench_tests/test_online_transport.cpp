// Host-only contract test. Real target compilation and HTTPS remain separate.
#include "../sdk_probe/src/target_online.cpp"
#include <cassert>
#include <iostream>
#include <string>
struct esp_http_client {};
namespace {
esp_http_client client;
int64_t clockUs=100;
int status=200,headers=0,openResult=0,readResult=3;
unsigned opened=0,closed=0,cleaned=0,reads=0;
bool complete=true,initFails=false,cancelOnRead=false;
void reset(){status=200;headers=openResult=0;readResult=3;opened=closed=cleaned=reads=0;complete=true;initFails=cancelOnRead=false;clockUs=100;}
}
int64_t esp_timer_get_time(){return clockUs;}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* cfg){
    assert(std::string_view(cfg->url).find("https://api.github.com/")==0);
    assert(cfg->cert_pem==gaggia::target::OnlineProfileRootsPem);
    assert(cfg->cert_len==std::strlen(cfg->cert_pem)+1);
    assert(!cfg->skip_cert_common_name_check&&!cfg->crt_bundle_attach);
    assert(cfg->transport_type==HTTP_TRANSPORT_OVER_SSL&&cfg->disable_auto_redirect);
    assert(cfg->timeout_ms==2000&&cfg->max_authorization_retries==-1);
    return initFails?nullptr:&client;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t,const char* k,const char* v){assert(std::string_view(k)=="Accept"&&std::string_view(v)=="application/vnd.github+json");return 0;}
esp_err_t esp_http_client_open(esp_http_client_handle_t,int n){assert(n==0);++opened;return openResult;}
int esp_http_client_fetch_headers(esp_http_client_handle_t){return headers;}
int esp_http_client_get_status_code(esp_http_client_handle_t){return status;}
int esp_http_client_read(esp_http_client_handle_t,char* b,int cap){assert(cap>=3);++reads;if(cancelOnRead)gaggia::target::operationalOnlineProfiles().cancel();if(reads>1)return 0;if(readResult>0)std::memcpy(b,"abc",3);return readResult;}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t){return complete;}
esp_err_t esp_http_client_close(esp_http_client_handle_t){++closed;return 0;}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t){++cleaned;return 0;}
int main(){
    using namespace gaggia::target;
    auto attempt=[](bool accept=true){return get(origin,"application/vnd.github+json",200,[=](const char* b,size_t n){assert(n==3&&std::string_view(b,n)=="abc");return accept;});};
    reset();assert(attempt());assert(reads==2&&closed==1&&cleaned==1);
    reset();headers=3;assert(attempt());assert(cleaned==1);
    reset();status=302;assert(!attempt()&&reads==0&&cleaned==1);
    reset();openResult=-1;assert(!attempt()&&reads==0&&cleaned==1);
    reset();headers=-1;assert(!attempt()&&reads==0&&cleaned==1);
    reset();readResult=-1;assert(!attempt()&&cleaned==1);
    reset();complete=false;assert(!attempt()&&cleaned==1);
    reset();assert(!attempt(false)&&cleaned==1);
    reset();initFails=true;assert(!attempt()&&opened==0&&cleaned==0);
    reset();clockUs=200;assert(!attempt()&&opened==0&&cleaned==0);
    reset();cancelOnRead=true;assert(!attempt()&&cleaned==1);
    std::cout<<"PASS: 11 online transport cases; explicit CA, hostname check, redirect rejection, complete-body, deadline, cancellation and cleanup. Host fixture only.\n";
}
