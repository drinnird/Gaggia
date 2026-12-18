#pragma once
#include "HttpRequestFrame.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
struct HostHmac {
    std::array<uint8_t,128> key{};size_t length=0;
    static inline uint64_t calls=0,failAt=0;static inline bool failBegin=false;
    bool begin(const uint8_t* data,size_t n){end();if(failBegin||n>key.size())return false;std::copy_n(data,n,key.begin());length=n;return n!=0;}
    bool sign(const uint8_t* data,size_t n,uint8_t* out){++calls;if(calls==failAt)return false;unsigned count=0;return length&&HMAC(EVP_sha256(),key.data(),int(length),data,n,out,&count)&&count==32;}
    void end(){OPENSSL_cleanse(key.data(),key.size());length=0;}
};
struct Entropy {std::mt19937 rng{981};bool fail=false,zero=false;static bool read(void* c,uint8_t* out,size_t n){auto& e=*static_cast<Entropy*>(c);if(e.fail)return false;for(size_t i=0;i<n;++i)out[i]=e.zero?0:uint8_t(e.rng());return true;}};
constexpr std::string_view password="My espresso passphrase 2026!"; // Test fixture only; not a device default.
constexpr uint32_t rounds=PasswordRecord::MinRounds;
constexpr WebSessionPolicy sessionPolicy{"gaggia.local","https://gaggia.local",1000000000,2000000000,1000000,20};
constexpr OwnerLoginPolicy loginPolicy{"gaggia.local","https://gaggia.local",60000000,30000000,5};
inline PasswordBytes reference(std::string_view pw,const PasswordBytes& salt,uint32_t count){PasswordBytes out{};assert(PKCS5_PBKDF2_HMAC(pw.data(),int(pw.size()),salt.data(),int(salt.size()),int(count),EVP_sha256(),int(out.size()),out.data())==1);return out;}
inline std::string wire(std::string_view method,std::string_view path,std::string_view headers,std::string_view body={}){
    return std::string(method)+" "+std::string(path)+" HTTP/1.1\r\nHost: gaggia.local\r\n"+std::string(headers)+"\r\n"+std::string(body);
}
