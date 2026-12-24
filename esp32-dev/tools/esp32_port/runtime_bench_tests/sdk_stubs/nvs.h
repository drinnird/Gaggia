#pragma once
// Host-only NVS API shim for the actual commissioning source. No target use.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using esp_err_t=int;
constexpr esp_err_t ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_ERR_NVS_INVALID_LENGTH=2,ESP_ERR_NVS_TYPE_MISMATCH=3;
enum nvs_open_mode_t {NVS_READONLY,NVS_READWRITE};
struct NvsHostHandle {std::string name;bool writable;std::map<std::string,std::vector<uint8_t>> pending;};
using nvs_handle_t=NvsHostHandle*;
inline std::map<std::string,std::vector<uint8_t>> nvsHostRecords;
inline esp_err_t nvs_open(const char* name,nvs_open_mode_t mode,nvs_handle_t* h){*h=new NvsHostHandle{name,mode==NVS_READWRITE,{}};return ESP_OK;}
inline void nvs_close(nvs_handle_t h){delete h;}
inline esp_err_t nvs_get_blob(nvs_handle_t h,const char* key,void* out,size_t* n){auto it=nvsHostRecords.find(h->name+":"+key);if(it==nvsHostRecords.end())return ESP_ERR_NVS_NOT_FOUND;if(*n<it->second.size())return ESP_ERR_NVS_INVALID_LENGTH;*n=it->second.size();std::memcpy(out,it->second.data(),*n);return ESP_OK;}
inline esp_err_t nvs_set_blob(nvs_handle_t h,const char* key,const void* p,size_t n){if(!h->writable)return ESP_ERR_NVS_TYPE_MISMATCH;const auto* b=static_cast<const uint8_t*>(p);h->pending[h->name+":"+key]={b,b+n};return ESP_OK;}
inline esp_err_t nvs_commit(nvs_handle_t h){for(auto& p:h->pending)nvsHostRecords[p.first]=p.second;h->pending.clear();return ESP_OK;}
