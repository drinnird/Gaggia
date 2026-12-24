#pragma once
// Host-only fake of the narrow NVS interface, not an ESP32 SDK replacement.
#include <array>
#include <vector>
#include <cstring>
#include <cstdint>
using nvs_handle_t=unsigned;using esp_err_t=int;
constexpr int ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_ERR_NVS_TYPE_MISMATCH=2,ESP_FAIL=3,NVS_READONLY=0,NVS_READWRITE=1;
namespace fake_nvs {inline bool exists=false,failCommit=false,failRead=false;inline std::array<std::vector<uint8_t>,4> committed{},pending{};inline int index(const char* k){return std::strcmp(k,"stop-pref-a")==0?0:std::strcmp(k,"stop-pref-b")==0?1:std::strcmp(k,"display-pref-a")==0?2:std::strcmp(k,"display-pref-b")==0?3:-1;}}
inline esp_err_t nvs_open(const char* name,int mode,nvs_handle_t* h){if(std::strcmp(name,"gaggia-test"))return ESP_FAIL;if(!fake_nvs::exists&&mode==NVS_READONLY)return ESP_ERR_NVS_NOT_FOUND;if(mode==NVS_READWRITE)fake_nvs::exists=true;*h=1;fake_nvs::pending=fake_nvs::committed;return ESP_OK;}
inline esp_err_t nvs_get_blob(nvs_handle_t,const char* key,void* out,size_t* n){int i=fake_nvs::index(key);if(i<0||fake_nvs::failRead)return ESP_FAIL;const auto& v=fake_nvs::committed[i];if(v.empty())return ESP_ERR_NVS_NOT_FOUND;if(!out){*n=v.size();return ESP_OK;}if(*n<v.size())return ESP_FAIL;*n=v.size();std::memcpy(out,v.data(),v.size());return ESP_OK;}
inline esp_err_t nvs_set_blob(nvs_handle_t,const char* key,const void* in,size_t n){int i=fake_nvs::index(key);if(i<0)return ESP_FAIL;const auto* b=static_cast<const uint8_t*>(in);fake_nvs::pending[i].assign(b,b+n);return ESP_OK;}
inline esp_err_t nvs_commit(nvs_handle_t){if(fake_nvs::failCommit)return ESP_FAIL;fake_nvs::committed=fake_nvs::pending;return ESP_OK;}
inline void nvs_close(nvs_handle_t){}
