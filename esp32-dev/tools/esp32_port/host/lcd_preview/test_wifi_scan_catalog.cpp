#include "WifiScanCatalog.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::lcd_preview;
int main(){
    for(unsigned f=0;f<65536;++f){bool expected=f==2484;for(unsigned c=0;c<13;++c)expected|=f==2412+5*c;assert(is24GHz(f)==expected);}
    WifiScanCatalog cat; WifiProvisioningGate gate;
    ScanInput input[]={{"Same",5180,-30,ScanAuth::Wpa2Psk},{"Same",2412,-55,ScanAuth::Wpa2Psk},{"6 GHz",5955,-20,ScanAuth::Wpa2Psk},{"Open",2437,-40,ScanAuth::Unsupported},{"A\"\\\xff",2462,-60,ScanAuth::MixedWpaWpa2Psk},{"bad\n",2412,-60,ScanAuth::Wpa2Psk},{"",2412,-60,ScanAuth::Wpa2Psk},{"unknown",0,-60,ScanAuth::Wpa2Psk}};
    assert(!cat.begin(0));assert(cat.begin(1));assert(!cat.publish(2,input,8));assert(!cat.publish(1,nullptr,1));assert(cat.publish(1,input,8));assert(cat.count()==3);assert(!cat.publish(1,input,8));assert(cat.row(1,0)->exactName()=="Same");assert(cat.row(1,0)->mhz==2412);assert(std::string(cat.row(1,2)->label.data())=="A???");assert(!cat.row(1,1)->supported);
    unsigned submits=0;auto submit=[&](uint64_t,WifiAction action,std::string_view ssid,std::string_view pass){assert(action==WifiAction::Join);assert(ssid==input[4].ssid);assert(pass=="testpass");++submits;return true;};
    assert(!cat.join(gate,1,1,true,1,"testpass",submit));assert(!cat.join(gate,1,2,false,1,"testpass",submit));assert(!cat.join(gate,1,2,true,1,"short",submit));assert(!cat.join(gate,2,2,true,1,"testpass",submit));assert(!cat.join(gate,1,20,true,1,"testpass",submit));assert(cat.join(gate,1,2,true,1,"testpass",submit));assert(submits==1);assert(!cat.join(gate,1,2,true,1,"testpass",submit));assert(gate.complete(gate.token(),true));
    assert(cat.begin(2));assert(!cat.row(1,0));assert(!cat.publish(1,input,8));cat.invalidate();assert(!cat.publish(2,input,8));assert(!cat.begin(2));assert(cat.begin(3));std::array<ScanInput,41> many;many.fill(input[1]);assert(!cat.publish(3,many.data(),41));assert(cat.publish(3,many.data(),40));assert(cat.count()==20);assert(!cat.row(3,20));
    assert(cat.begin(4));assert(cat.publish(4,nullptr,0));assert(cat.count()==0);
    std::cout<<"Wi-Fi scan catalog: 65536 frequency cases, bounded scan rows, unsupported auth, byte-safe labels, stale/cancelled selection, exact SSID dispatch passed (host only).\n";
}
