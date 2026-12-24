#pragma once
// Read-only service diagnostics from the existing acquisition transaction.
// No changes to conversion, control, output authority or calibration fit.
#include "CalibrationEvidence.h"
#include "SensorSchedule.h"
#include "ProfileApi.h"
#include "BoundedTextWriter.h"
namespace gaggia::target {
struct SensorDiagnostic { SamplePublication publication{}; RawSensorReceipt receipt{}; };
inline bool diagnosticUsable(const SensorDiagnostic& d,RawSensorKind kind,uint64_t now,uint64_t maxAge){
    const auto& p=d.publication; const auto& r=d.receipt; int code=0; float decoded=0;
    return p.sequence&&p.sample.valid&&r.sample.valid&&p.sample.failure==control::SampleFailure::None&&r.sample.failure==control::SampleFailure::None&&
        p.sample.time==r.sample.time&&p.sample.time<=now&&now-p.sample.time<=maxAge&&r.kind==kind&&
        sensorCode(kind,r.word,code,decoded)&&p.sample.value==decoded&&r.sample.value==decoded;
}
// Shared serializer for authenticated web and local USB acquisition reports.
// Transport authorization is enforced at the respective entry point.
inline ProfileApiReply sensorDiagnosticsJson(uint64_t now,const SensorDiagnostic& p,const SensorDiagnostic& t,char* out,size_t cap){
    if(!out||!cap)return {507,0};
    BoundedTextWriter w{out,cap};
    w.append("{\"schema\":1,\"calibration_applied\":false,");
    const auto emit=[&](const char* label,const SensorDiagnostic& d,RawSensorKind kind,uint64_t age){
        w.format("\"%s\":",label);
        if(!diagnosticUsable(d,kind,now,age)){w.append("null");return;}
        int code=0;float decoded=0;(void)sensorCode(kind,d.receipt.word,code,decoded);
        w.format("{\"sequence\":\"%llu\",\"timestamp_us\":\"%llu\",\"raw\":%lu,\"code\":%d,\"value\":%.8g}",static_cast<unsigned long long>(d.publication.sequence),static_cast<unsigned long long>(d.publication.sample.time),static_cast<unsigned long>(d.receipt.word),code,double(decoded));
    };
    // Same freshness bounds as the present controller fixture, not qualified limits.
    emit("pressure",p,RawSensorKind::Pressure1015,30000);w.append(",");emit("temperature",t,RawSensorKind::Temperature31855,150000);w.append("}");
    return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
}
inline ProfileApiReply sensorDiagnosticsReply(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,const SensorDiagnostic& p,const SensorDiagnostic& t,char* out,size_t cap){
    if(req.path!="/api/v1/calibration/sensors")return {404,0};
    if(!access.authenticated)return {401,0};
    if(!access.read)return {403,0};
    if(req.method!=ApiMethod::Get)return {405,0};
    if(!req.body.empty())return {400,0};
    return sensorDiagnosticsJson(now,p,t,out,cap);
}
}
