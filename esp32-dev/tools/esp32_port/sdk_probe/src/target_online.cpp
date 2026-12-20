// On-demand public catalog worker, using the same fixed origin as Profile Studio.
// It never receives local login/session credentials, changes radio config, or
// accesses GPIO. TLS trust must be provided by the pinned SDK's certificate bundle.
#include "../../target/OnlineProfileService.h"
#include <sdkconfig.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <cJSON.h>
#include <mbedtls/sha1.h>
#include <cstdio>
#include <cstring>
#include <cctype>
#endif
namespace gaggia::target {
PhaseLimits operationalProfileLimits();
namespace {OnlineProfileService online;}
OnlineProfileService& operationalOnlineProfiles(){return online;}
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
namespace {
constexpr char origin[]="https://api.github.com/repos/Zer0-bit/gaggiuino";
constexpr Gen3ScreenPolicy screening{80000,100000,12000,8000,180000,200000,100000,30000,5000};
uint64_t nowUs(){return uint64_t(esp_timer_get_time());}
bool alive(uint64_t deadline){return !online.cancelled()&&nowUs()<deadline;}
bool hexSha(const char* s){if(!s||std::strlen(s)!=40)return false;for(unsigned i=0;i<40;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;return true;}
const cJSON* unique(const cJSON* obj,const char* key){const cJSON* found=nullptr;for(auto* x=obj->child;x;x=x->next)if(x->string&&!std::strcmp(x->string,key)){if(found)return nullptr;found=x;}return found;}
// Streaming array of bounded objects: a 256 KiB catalog never needs a 256 KiB
// allocation. Reject malformed/truncated/oversized catalog, never partial success.
class CatalogParser {
public:
    explicit CatalogParser(OnlineCatalog& out):out_(out){out_.count=0;}
    bool feed(const char* data,size_t n){for(size_t i=0;i<n;++i){const char c=data[i];if(++total_>262144)return false;
        if(depth_){if(used_==row_.size()-1)return false;row_[used_++]=c;
            if(inString_){if(escape_)escape_=false;else if(c=='\\')escape_=true;else if(c=='"')inString_=false;}
            else if(c=='"')inString_=true;else if(c=='{')++depth_;else if(c=='}'&&!--depth_){row_[used_]=0;if(!parseRow())return false;used_=0;stage_=Stage::CommaOrEnd;}
            continue;}
        if(c==' '||c=='\r'||c=='\n'||c=='\t')continue;
        if(stage_==Stage::Start&&c=='['){stage_=Stage::RowOrEnd;continue;}
        if((stage_==Stage::RowOrEnd||stage_==Stage::Row)&&c=='{'){if(++rows_>256)return false;depth_=1;row_[0]=c;used_=1;inString_=escape_=false;continue;}
        if((stage_==Stage::RowOrEnd||stage_==Stage::CommaOrEnd)&&c==']'){stage_=Stage::Done;continue;}
        if(stage_==Stage::CommaOrEnd&&c==','){stage_=Stage::Row;continue;}return false;
    }return true;}
    bool complete()const{return !depth_&&stage_==Stage::Done;}
private:
    enum class Stage {Start,RowOrEnd,Row,CommaOrEnd,Done};
    bool parseRow(){
        const char* end=nullptr;auto* obj=cJSON_ParseWithOpts(row_.data(),&end,1);if(!obj||!cJSON_IsObject(obj)){if(obj)cJSON_Delete(obj);return false;}
        const auto* type=unique(obj,"type");const auto* name=unique(obj,"name");const auto* path=unique(obj,"path");const auto* sha=unique(obj,"sha");const auto* size=unique(obj,"size");
        bool ok=true;
        if(!cJSON_IsString(type)||!cJSON_IsString(name))ok=false;
        else if(!std::strcmp(type->valuestring,"file")){
            std::string_view n(name->valuestring);
            if(n.size()>=5){char ext[6]{};for(size_t i=0;i<5;++i)ext[i]=char(std::tolower(static_cast<unsigned char>(n[n.size()-5+i])));
                if(!std::strcmp(ext,".json")){
                    OnlineRecipeEntry entry{};char expected[128]{};int k=std::snprintf(expected,sizeof expected,"profiles/%s",name->valuestring);
                    if(n.find('/')!=n.npos||n.find('\\')!=n.npos||!entry.name.assign(n.data(),n.size())||k<=0||size_t(k)>=sizeof expected||!cJSON_IsString(path)||std::strcmp(expected,path->valuestring)||!cJSON_IsString(sha)||!hexSha(sha->valuestring)||!cJSON_IsNumber(size)||size->valuedouble<1||size->valuedouble>NativeProfileJson::MaxBytes||std::floor(size->valuedouble)!=size->valuedouble)ok=false;
                    else {char lower[ProfileName::Capacity+1]{};for(size_t i=0;i<n.size();++i)lower[i]=char(std::tolower(static_cast<unsigned char>(n[i])));
                        // Exclude utility/test recipes just as the browser does.
                        const bool utility=std::strstr(lower,"calibrat")||std::strstr(lower,"boiler")||std::strstr(lower,"pump test")||std::strstr(lower,"pump-test")||std::strstr(lower,"pump_test")||std::strstr(lower,"tube")||std::strstr(lower,"utility")||std::strstr(lower,"test");
                        if(!utility){if(out_.count>=out_.Capacity)ok=false;else{for(size_t i=0;i<out_.count;++i)if(out_.rows[i].name.size==n.size()&&!std::memcmp(out_.rows[i].name.bytes.data(),n.data(),n.size()))ok=false;
                            if(ok){std::memcpy(entry.sha.data(),sha->valuestring,40);entry.size=uint32_t(size->valuedouble);out_.rows[out_.count++]=entry;}}}
                    }
                }
            }
        }
        cJSON_Delete(obj);return ok;
    }
    OnlineCatalog& out_;std::array<char,3072> row_{};size_t used_=0,total_=0,rows_=0;unsigned depth_=0;bool inString_=false,escape_=false;Stage stage_=Stage::Start;
};
template<class Consume> bool get(const char* url,const char* accept,uint64_t deadline,Consume&& consume){
    if(!alive(deadline))return false;
    esp_http_client_config_t cfg{};cfg.url=url;cfg.transport_type=HTTP_TRANSPORT_OVER_SSL;cfg.crt_bundle_attach=esp_crt_bundle_attach;cfg.timeout_ms=2000;cfg.disable_auto_redirect=true;cfg.max_authorization_retries=-1;cfg.user_agent="Gaggia-ESP32-RC10";cfg.buffer_size=1024;
    auto h=esp_http_client_init(&cfg);if(!h)return false;bool ok=esp_http_client_set_header(h,"Accept",accept)==ESP_OK&&esp_http_client_open(h,0)==ESP_OK;
    if(ok){const auto len=esp_http_client_fetch_headers(h);ok=len>=0&&esp_http_client_get_status_code(h)==200&&alive(deadline);}
    char buffer[1024];while(ok&&alive(deadline)){const int n=esp_http_client_read(h,buffer,sizeof buffer);if(n<0){ok=false;break;}if(!n)break;if(!consume(buffer,size_t(n))){ok=false;break;}}
    ok=ok&&alive(deadline)&&esp_http_client_is_complete_data_received(h);(void)esp_http_client_close(h);(void)esp_http_client_cleanup(h);return ok;
}
// Raw blob media type avoids allocating a second base64 copy. Check exact
// Git object identity and length before the existing native converter.
std::array<char,NativeProfileJson::MaxBytes> blob{};
bool matchesBlob(const OnlineRecipeEntry& entry,size_t n){
    if(n!=entry.size||!hexSha(entry.sha.data()))return false;
    char prefix[32]{};int k=std::snprintf(prefix,sizeof prefix,"blob %u",unsigned(n));if(k<=0||size_t(k)>=sizeof prefix)return false;
    unsigned char digest[20]{};mbedtls_sha1_context c;mbedtls_sha1_init(&c);int result=mbedtls_sha1_starts_ret(&c);if(!result)result=mbedtls_sha1_update_ret(&c,reinterpret_cast<const unsigned char*>(prefix),size_t(k)+1);if(!result)result=mbedtls_sha1_update_ret(&c,reinterpret_cast<const unsigned char*>(blob.data()),n);if(!result)result=mbedtls_sha1_finish_ret(&c,digest);mbedtls_sha1_free(&c);if(result)return false;
    constexpr char hex[]="0123456789abcdef";for(size_t i=0;i<20;++i)if(entry.sha[2*i]!=hex[digest[i]>>4]||entry.sha[2*i+1]!=hex[digest[i]&15])return false;return true;
}
void execute(const OnlineProfileService::Request& r,OnlineProfileService::Reply& out){
    // The service clears the reply after the previous receipt; never publish
    // an old recipe if fetch/conversion fails.
    out.ok=out.incompatible=false;if(!alive(r.deadline))return;
    char url[160]{};if(r.catalog){std::snprintf(url,sizeof url,"%s/contents/profiles?ref=community",origin);CatalogParser parser(out.catalog);
        out.ok=get(url,"application/vnd.github+json",r.deadline,[&](const char* b,size_t n){return parser.feed(b,n);})&&parser.complete();return;}
    if(!hexSha(r.entry.sha.data())||!r.entry.size||r.entry.size>blob.size())return;
    std::snprintf(url,sizeof url,"%s/git/blobs/%s",origin,r.entry.sha.data());size_t n=0;
    const bool downloaded=get(url,"application/vnd.github.raw+json",r.deadline,[&](const char* b,size_t size){if(size>blob.size()-n||size>r.entry.size-n)return false;std::memcpy(blob.data()+n,b,size);n+=size;return true;});
    if(!downloaded||!matchesBlob(r.entry,n)||!alive(r.deadline))return;
    Gen3Preview preview{};out.ok=Gen3Compatibility::convert(blob.data(),n,screening,operationalProfileLimits(),preview,out.recipe);out.incompatible=!out.ok;
}
}
#endif
// Created once by the existing task launch barrier, lower priority than the
// controller. No task allocation or network requests on the control core.
void operationalOnlineWorker(){
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    online.workerAvailable(true);
    // The service submits work at 20 ms cadence; polling every scheduler tick
    // while idle wastes CPU and power. No change to fetch deadlines or ownership.
    const TickType_t idleTicks=pdMS_TO_TICKS(20)>0?pdMS_TO_TICKS(20):1;
    for(;;){
        OnlineProfileService::Request r{};
        if(online.takeWork(r)){execute(r,online.workerReply());online.finishWork();}
        vTaskDelay(idleTicks);
    }
#else
    online.workerAvailable(false);
#endif
}
}
