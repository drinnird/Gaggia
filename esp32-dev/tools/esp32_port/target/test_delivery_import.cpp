#include "DeliveryCalibrationJournal.h"
#include "ProfileSlotIo.h"
#include <fstream>
#include <iterator>
#include <vector>
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(int argc,char** argv){
    assert(argc==3);std::ifstream f(argv[1],std::ios::binary);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)),{});assert(!bytes.empty());
    std::string a=std::string(argv[2])+"/import-a",b=std::string(argv[2])+"/import-b";ProfileSlotIo io(a.c_str(),b.c_str());
    constexpr DeliveryPermit p{{true,true,true},true,true};const FlowPreviewPolicy policy{{1,1000,2,.004,.0001},100000,25000,100,3,.08};
    const DeliveryBootReview review{policy,p,true};DeliveryBootInput input{review,nullptr,0,bytes.data(),bytes.size()};
    const PumpCalibration baseline{60,.27f,-.2f,12};auto config=baseline;DeliveryPreview preview{};constexpr BootStoragePermit boot{true,true,true};
    assert(restoreDeliveryCalibration(io,config,input,{},preview)==JournalResult::Busy&&config.zeroFlowPerClick==baseline.zeroFlowPerClick);
    auto bad=bytes;bad[20]^=1;auto invalid=input;invalid.captureBundle=bad.data();assert(restoreDeliveryCalibration(io,config,invalid,boot,preview)==JournalResult::Corrupt);
    invalid=input;--invalid.captureBundleSize;assert(restoreDeliveryCalibration(io,config,invalid,boot,preview)==JournalResult::Corrupt);
    auto strict=input;strict.review.requireUsableDomain=true;
    assert(restoreDeliveryCalibration(io,config,strict,boot,preview)==JournalResult::Corrupt&&preview.status==DeliveryStatus::ModelOutsidePolicy&&config.zeroFlowPerClick==baseline.zeroFlowPerClick);
    assert(restoreDeliveryCalibration(io,config,input,boot,preview)==JournalResult::Ok&&std::fabs(config.zeroFlowPerClick-.285f)<.000001f);
    config=baseline;DeliveryBootInput reboot{review};assert(restoreDeliveryCalibration(io,config,reboot,boot,preview)==JournalResult::Ok&&std::fabs(config.zeroFlowPerClick-.285f)<.000001f);
    config=baseline;auto strictReboot=reboot;strictReboot.review.requireUsableDomain=true;assert(restoreDeliveryCalibration(io,config,strictReboot,boot,preview)==JournalResult::Corrupt&&config.zeroFlowPerClick==baseline.zeroFlowPerClick);
    std::cout<<"PASS: dashboard JSON interchange -> binary parser -> reviewed fit -> durable journal -> reboot pump model, corruption/truncation and denied permit. Synthetic reference data only.\n";
}
