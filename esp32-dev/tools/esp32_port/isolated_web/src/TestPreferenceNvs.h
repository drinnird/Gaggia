#pragma once
// Isolated USB firmware only. Separate keys; no namespace erase or raw partition writes.
#include <nvs.h>
#include "../../target/StopTargetJournal.h"
#include "../../target/DisplayPreferenceJournal.h"
#include "../../target/PumpCalibrationRegistry.h"
namespace gaggia::webbench {
template<bool Display,bool Pump=false> class TestPreferenceSlots {
    static constexpr size_t ImageSize=Pump?target::wizard::PumpCalibrationRegistry::ImageSize:Display?target::DisplayPreferenceJournal::ImageSize:target::StopTargetJournal::ImageSize;
public:
    target::SlotRead read(int slot,uint8_t* out,size_t cap,size_t& n)const{
        using R=target::SlotRead;n=0;const char* k=key(slot);if(!k)return R::IoError;
        nvs_handle_t h;auto e=nvs_open("gaggia-test",NVS_READONLY,&h);if(e==ESP_ERR_NVS_NOT_FOUND)return R::Missing;if(e!=ESP_OK)return R::IoError;
        size_t size=0;e=nvs_get_blob(h,k,nullptr,&size);if(e==ESP_OK&&size>cap){nvs_close(h);return R::Invalid;}
        if(e==ESP_OK){n=size;e=nvs_get_blob(h,k,out,&n);}nvs_close(h);
        return e==ESP_OK?R::Ok:e==ESP_ERR_NVS_NOT_FOUND?R::Missing:e==ESP_ERR_NVS_TYPE_MISMATCH?R::Invalid:R::IoError;
    }
    target::SlotMatch matches(int slot,const uint8_t* bytes,size_t n)const{
        using R=target::SlotMatch;uint8_t data[ImageSize]{};size_t size=0;auto r=read(slot,data,sizeof data,size);
        if(r==target::SlotRead::IoError)return R::IoError;
        return r==target::SlotRead::Ok&&size==n&&!std::memcmp(data,bytes,n)?R::Equal:R::Different;
    }
    bool write(int slot,const uint8_t* bytes,size_t n)const{
        const char* k=key(slot);if(!k||n!=ImageSize)return false;
        nvs_handle_t h;if(nvs_open("gaggia-test",NVS_READWRITE,&h)!=ESP_OK)return false;
        auto e=nvs_set_blob(h,k,bytes,n);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;
    }
private: static const char* key(int slot){return Pump?(slot==0?"pump-cal-test-a":slot==1?"pump-cal-test-b":nullptr):slot==0?(Display?"display-pref-a":"stop-pref-a"):slot==1?(Display?"display-pref-b":"stop-pref-b"):nullptr;}
};
using TestPreferenceNvs=TestPreferenceSlots<false>;
using TestDisplayNvs=TestPreferenceSlots<true>;
using TestPumpNvs=TestPreferenceSlots<false,true>;
}
