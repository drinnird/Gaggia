#pragma once
// Bounded interchange from the dashboard capture export. Parsed ONLY by the
// local prelaunch review path; this format is not an authorization receipt.
#include "DeliveryCalibration.h"
#include "ProfileLibrary.h"
#include <memory>
#include <new>
namespace gaggia::target {
class DeliveryEvidenceImport {
public:
    static constexpr size_t MaxWindows=512, Header=8, RunHeader=40, Window=32;
    static constexpr size_t MaxSize=Header+DeliveryRuns*(RunHeader+8+MaxWindows*Window)+4;
    bool decode(const uint8_t* p,size_t n){
        clear();if(!p||n<Header+DeliveryRuns*(RunHeader+8)+4||n>MaxSize||std::memcmp(p,"GDI1",4)||u32(p+4)!=DeliveryRuns||u32(p+n-4)!=ProfileLibrary::checksum(p,n-4))return false;
        size_t at=Header;uint64_t lastId=0,lastEnd=0;
        for(size_t i=0;i<DeliveryRuns;++i){
            if(n-4-at<RunHeader)return reject();
            const auto* h=p+at;const uint64_t id=u64(h),start=u64(h+8),initial=u64(h+16),end=u64(h+24);
            const unsigned rate=u32(h+32),count=u32(h+36);at+=RunHeader;
            if(id<=lastId||!start||start<=lastEnd||end<=start||!validRate(rate)||!count||count>MaxWindows||n-4-at<8+count*Window)return reject();
            const double volume=f64(p+at);at+=8;
            if(!std::isfinite(volume)||volume<=0)return reject();
            auto& mem=windows_[i];mem.reset(new(std::nothrow) FlowEvidenceWindow[count]);if(!mem)return reject();
            uint64_t previous=start,total=initial;
            for(size_t j=0;j<count;++j){const auto* w=p+at;at+=Window;
                const auto stamp=u64(w),clicks=u64(w+8),pressureStamp=u64(w+16);const float bar=f32(w+24);
                if(u32(w+28)!=rate||stamp<=previous||stamp-previous<50000||stamp-previous>100000||clicks<total||pressureStamp<previous||pressureStamp>stamp||!std::isfinite(bar))return reject();
                const unsigned hz=rate>60?rate/2:rate;
                if(clicks-total>((stamp-previous)*hz+999999)/1000000+1)return reject();
                mem[j]={{stamp,clicks,true,rate},{bar,pressureStamp,true}};previous=stamp;total=clicks;
            }
            if(previous!=end)return reject();
            runs_[i]={id,{start,initial,true,rate},mem.get(),count,start,end,volume};lastId=id;lastEnd=end;
        }
        if(at!=n-4)return reject();
        ready_=true;return true;
    }
    const FlowEvidenceRun* runs()const{return ready_?runs_.data():nullptr;}
private:
    // Eight extra bytes per run for the measured volume.
    static bool validRate(unsigned r){return r==50||r==60||r==100||r==120;}
    static uint32_t u32(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static uint64_t u64(const uint8_t* p){uint64_t v=0;for(unsigned i=0;i<8;++i)v|=uint64_t(p[i])<<(8*i);return v;}
    static float f32(const uint8_t* p){auto v=u32(p);float f;std::memcpy(&f,&v,4);return f;}
    static double f64(const uint8_t* p){auto v=u64(p);double f;std::memcpy(&f,&v,8);return f;}
    bool reject(){clear();return false;}
    void clear(){ready_=false;runs_={};for(auto& w:windows_)w.reset();}
    static_assert(sizeof(float)==4&&sizeof(double)==8&&std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    std::array<std::unique_ptr<FlowEvidenceWindow[]>,DeliveryRuns> windows_{};std::array<FlowEvidenceRun,DeliveryRuns> runs_{};bool ready_=false;
};
}
