#pragma once
// Per-device calibration records. No GPIO access; load before controller task startup.
// NVS commits and independent readback preserve the previous slot on failure.
#include <nvs.h>
#include <cstddef>
#include <atomic>
#include "../../target/PeripheralCalibration.h"
namespace gaggia::target {
// Pressure coefficients are owned by the acquisition worker; replacement uses a bounded handoff.
// A stored preview is not evidence of independent machine qualification.
struct SensorCalibrationCoefficients {
    RawSensorKind kind=RawSensorKind::Pressure1015;
    double slope=0,zero=0,offset=0;
    bool present=false;
    bool convert(const SensorDiagnostic& d,uint64_t now,uint64_t maxAge,double& value)const{
        if(!present||!diagnosticUsable(d,kind,now,maxAge))return false;
        int code=0;float legacy=0;if(!sensorCode(kind,d.receipt.word,code,legacy))return false;
        value=kind==RawSensorKind::Pressure1015?(double(code)-zero)/slope:double(code)*.25+offset;
        return std::isfinite(value);
    }
};
// Validate persisted coefficients before starting acquisition. Factory mode
// permits only nominal sensitivity and bounded zero correction unless an
// independent fit policy was explicitly supplied. Structural NVS checks remain
// in effectivePressure(); missing and corrupt records are never conflated.
inline bool pressureStartupAccepted(const SensorCalibrationCoefficients& p,const FitPolicy* reviewed,bool allowFactory){
    if(!p.present||p.kind!=RawSensorKind::Pressure1015||p.offset!=0)return false;
    if(reviewed)return PressureTareLimits::fromFit(*reviewed).accepts(p.slope,p.zero);
    if(allowFactory)return PressureTareLimits::factory().accepts(p.slope,p.zero);
    return std::isfinite(p.slope)&&p.slope>0&&std::isfinite(p.zero);
}
// Single service producer and acquisition consumer. No flash or locks in the
// acquisition worker; release/acquire protects each single-slot publication.
class PressureLiveUpdate {
public:
    struct Request {uint32_t token=0; SensorCalibrationCoefficients coefficients{};};
    struct Receipt {uint32_t token=0; uint64_t sequence=0;};
    bool request(const Request& r){if(failed()||!r.token||!r.coefficients.present||r.coefficients.kind!=RawSensorKind::Pressure1015||!std::isfinite(r.coefficients.slope)||r.coefficients.slope<=0||!std::isfinite(r.coefficients.zero)||r.coefficients.offset!=0||requestFull_.load(std::memory_order_acquire))return false;request_=r;requestFull_.store(true,std::memory_order_release);return true;}
    bool take(Request& r){if(failed()||!requestFull_.load(std::memory_order_acquire))return false;r=request_;requestFull_.store(false,std::memory_order_release);return true;}
    bool publish(const Receipt& r){if(failed()||!r.token||!r.sequence||receiptFull_.load(std::memory_order_acquire))return false;receipt_=r;receiptFull_.store(true,std::memory_order_release);return true;}
    bool receive(Receipt& r){if(!receiptFull_.load(std::memory_order_acquire))return false;r=receipt_;receiptFull_.store(false,std::memory_order_release);return true;}
    void fail(){failed_.store(true,std::memory_order_release);}
    bool failed()const{return failed_.load(std::memory_order_acquire);}
private:
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    std::atomic<uint32_t> requestFull_{false},receiptFull_{false},failed_{false};Request request_{};Receipt receipt_{};
};
class SensorCalibrationNvs {
    struct Record {
        uint32_t magic=0x314c4143,sequence=0,kind=0,present=0;
        double slope=0,zero=0,offset=0;
        uint32_t crc=0,reserved=0;
    };
    static_assert(sizeof(Record)==48,"Review calibration record ABI");
    static constexpr const char* Namespace="gaggia-cal";
    static const char* key(RawSensorKind k,int slot){
        return k==RawSensorKind::Pressure1015?(slot==0?"pressure-a":"pressure-b"):(slot==0?"temp-a":"temp-b");
    }
    static uint32_t crc(const Record& r){return ProfileLibrary::checksum(reinterpret_cast<const uint8_t*>(&r),offsetof(Record,crc));}
    static bool valid(const Record& r,RawSensorKind kind){
        if(r.magic!=0x314c4143||!r.sequence||r.kind!=unsigned(kind)||r.present>1||r.reserved||r.crc!=crc(r))return false;
        if(!r.present)return r.slope==0&&r.zero==0&&r.offset==0;
        if(!std::isfinite(r.slope)||!std::isfinite(r.zero)||!std::isfinite(r.offset))return false;
        // Structural validity, not qualified machine calibration acceptance.
        return kind==RawSensorKind::Pressure1015?r.slope>0&&r.offset==0:r.slope==4&&r.zero==0;
    }
    enum class Read { Missing, Invalid, IoError, Valid };
    static Read read(RawSensorKind k,int slot,Record& r){
        nvs_handle_t h;auto e=nvs_open(Namespace,NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return Read::Missing;
        if(e!=ESP_OK)return Read::IoError;
        size_t n=sizeof r;e=nvs_get_blob(h,key(k,slot),&r,&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return Read::Missing;
        if(e==ESP_ERR_NVS_INVALID_LENGTH||e==ESP_ERR_NVS_TYPE_MISMATCH)return Read::Invalid;
        if(e!=ESP_OK)return Read::IoError;
        return n==sizeof r&&valid(r,k)?Read::Valid:Read::Invalid;
    }
    static bool load(RawSensorKind k,Record& r,int& active){
        Record a{},b{};auto x=read(k,0,a),y=read(k,1,b);active=-1;r={};
        if(x==Read::IoError||y==Read::IoError)return false;
        if(x!=Read::Valid&&y!=Read::Valid)return x==Read::Missing&&y==Read::Missing;
        if(x==Read::Valid&&y==Read::Valid&&a.sequence==b.sequence&&std::memcmp(&a,&b,sizeof a)!=0)return false;
        active=x==Read::Valid&&(y!=Read::Valid||a.sequence>=b.sequence)?0:1;r=active==0?a:b;return true;
    }
public:
    bool store(RawSensorKind kind,const CalibrationPreview* fit){
        Record old{};int slot=-1;if(!load(kind,old,slot)||old.sequence==UINT32_MAX)return false;
        Record r{};r.sequence=old.sequence+1;r.kind=unsigned(kind);
        if(fit){if(fit->status!=FitStatus::AcceptedPreview)return false;r.present=1;r.slope=fit->countsPerUnit;r.zero=fit->zeroCode;r.offset=fit->temperatureOffset;}
        r.crc=crc(r);if(!valid(r,kind))return false;
        const int dest=slot==0?1:0;nvs_handle_t h;
        if(nvs_open(Namespace,NVS_READWRITE,&h)!=ESP_OK)return false;
        auto e=nvs_set_blob(h,key(kind,dest),&r,sizeof r);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
        Record check{};return e==ESP_OK&&read(kind,dest,check)==Read::Valid&&std::memcmp(&r,&check,sizeof r)==0;
    }
    bool coefficients(RawSensorKind kind,SensorCalibrationCoefficients& out)const{
        out={};Record r{};int slot=-1;
        if(!load(kind,r,slot)||slot<0||!r.present)return false;
        out={kind,r.slope,r.zero,r.offset,true};return true;
    }
    bool effectivePressure(bool allowFactory,SensorCalibrationCoefficients& out,bool& factory)const{
        out={};factory=false;Record r{};int slot=-1;
        if(!load(RawSensorKind::Pressure1015,r,slot))return false;
        if(slot>=0&&r.present){out={RawSensorKind::Pressure1015,r.slope,r.zero,r.offset,true};return true;}
        if(!allowFactory)return false;
        out={RawSensorKind::Pressure1015,control::Pressure1015NominalCountsPerBar,control::Pressure1015NominalZero,0,true};
        factory=true;return true;
    }
    bool corrected(const SensorDiagnostic& d,RawSensorKind kind,uint64_t now,double& value)const{
        SensorCalibrationCoefficients c{};
        return coefficients(kind,c)&&c.convert(d,now,kind==RawSensorKind::Pressure1015?30000:150000,value);
    }
};
}
