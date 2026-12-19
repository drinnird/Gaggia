#pragma once
#include <mbedtls/md.h>
#include <cstdint>
#include <cstddef>
namespace {
class EspHmac {
public:
    EspHmac(){mbedtls_md_init(&ctx_);}~EspHmac(){end();}
    EspHmac(const EspHmac&)=delete;EspHmac& operator=(const EspHmac&)=delete;
    bool begin(const uint8_t* key,size_t n){end();const auto* info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!info||mbedtls_md_setup(&ctx_,info,1)!=0||mbedtls_md_hmac_starts(&ctx_,key,n)!=0){end();return false;}ready_=true;return true;}
    bool sign(const uint8_t* data,size_t n,uint8_t* out){return ready_&&mbedtls_md_hmac_reset(&ctx_)==0&&mbedtls_md_hmac_update(&ctx_,data,n)==0&&mbedtls_md_hmac_finish(&ctx_,out)==0;}
    void end(){mbedtls_md_free(&ctx_);mbedtls_md_init(&ctx_);ready_=false;}
private:mbedtls_md_context_t ctx_{};bool ready_=false;
};
}
