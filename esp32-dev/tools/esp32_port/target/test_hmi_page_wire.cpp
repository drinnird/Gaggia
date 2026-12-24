#include "HmiPageWire.h"
#include "HmiTouchRoute.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace gaggia::target;
static std::vector<std::string> decode(const HmiPageWire& b){
    assert(b.ok&&b.size&&b.size<=b.bytes.size());std::vector<std::string> fields;std::string s;
    for(size_t i=0;i<b.size;){if(b.bytes[i]==255){assert(i+2<b.size&&b.bytes[i+1]==255&&b.bytes[i+2]==255);assert(s.find("=\"")!=s.npos&&s.back()=='"');fields.push_back(s);s.clear();i+=3;}else{s+=char(b.bytes[i++]);}}
    assert(s.empty());return fields;
}
static bool has(const HmiPageWire& b,std::string field,std::string value){auto v=decode(b);return std::find(v.begin(),v.end(),field+"=\""+value+"\"")!=v.end();}
int main(){
    using C=gaggia::webbench::ClockReading;const uint64_t t=1000000;LiveTelemetry s{};s.captured=t;s.committed=true;s.view.mode=MachineMode::Idle;s.view.grant={{0,false,false},t,t+10000,true};s.tempAge=s.pressureAge=500000;s.temperature={92,t,true};s.pressure={0,t,true};DisplayPrefsValues p{};p.zone=1;StopTargetValues stop{40,60,30};
    C clock{C::Synced,1797696000,0};auto wire=homeWire(t,s,92,.5f,"Classic",true,p,clock,true,stop);
    assert(decode(wire).size()==8&&has(wire,"home.status.txt","Ready")&&has(wire,"home.temp.txt","92.0 C")&&has(wire,"home.volume.txt","60 mL"));
    assert(has(wire,"home.clock.txt",deviceClockText(clock,p).data()));p.fahrenheit=1;clock.state=C::Unavailable;
    wire=homeWire(t,s,92,.5f,"Bad\"\\\xff",true,p,clock,false,stop);assert(has(wire,"home.profile.txt","Bad___")&&has(wire,"home.clock.txt","")&&has(wire,"home.temp.txt","197.6 F")&&has(wire,"home.volume.txt",""));
    s.temperature.value=80;s.view.grant.demand.heat=true;assert(!std::strcmp(homeStatus(t,s,92,.5f),"Warming up"));s.view.grant.demand.heat=false;assert(!std::strcmp(homeStatus(t,s,92,.5f),"Not ready"));s.temperature.value=95;assert(!std::strcmp(homeStatus(t,s,92,.5f),"Cooling"));
    assert(!std::strcmp(homeStatus(t+10001,s,92,.5f),"Unavailable"));s.view.mode=MachineMode::WaitBrewRelease;assert(!std::strcmp(homeStatus(t,s,92,.5f),"Reset switch"));
    wire=homeWire(t+500001,s,92,.5f,"",false,p,clock,false,stop);assert(has(wire,"home.pressure.txt","")&&has(wire,"home.temp.txt","")&&has(wire,"home.status.txt","Unavailable"));
    LocalProfilePage page{};page.token=UINT32_MAX;page.offset=3;page.total=5;page.count=2;std::strcpy(page.rows[0].label.data(),"Classic #4");std::strcpy(page.rows[1].label.data(),"Bloom #5");wire=localWire(page);assert(has(wire,"profiles.token.txt","4294967295")&&has(wire,"profiles.pg.txt","2 / 2")&&has(wire,"profiles.row2.txt",""));page.count=4;wire=localWire(page);assert(has(wire,"profiles.token.txt","0")&&has(wire,"profiles.row0.txt",""));
    wire=displayWire(true,p);assert(has(wire,"display.zone.txt","Pacific")&&has(wire,"display.bright.txt","80%")&&has(wire,"display.units.txt","F"));wire=displayWire(false,p);assert(has(wire,"display.zone.txt",""));
    p.shotTimer=0;wire=displayWire(true,p);assert(has(wire,"display.timer.txt","Off"));s.shotRunning=true;s.shotId=7;s.shotUs=7000000;s.captured=t;wire=extractionWire(t,s,true,p);assert(has(wire,"extraction.elapsed.txt",""));p.shotTimer=1;wire=extractionWire(t,s,true,p);assert(has(wire,"extraction.elapsed.txt","7 s"));
    TraceSummary summary{};summary.id=3;summary.end=ShotEnd::Running;wire=summaryWire(&summary);assert(has(wire,"summary.elapsed.txt",""));summary.end=ShotEnd::SwitchReleased;summary.elapsedUs=32000000;summary.finalEstimateAvailable=true;summary.finalWater=61.5;summary.finalWeight=36.8;wire=summaryWire(&summary);assert(has(wire,"summary.elapsed.txt","32 s")&&has(wire,"summary.yield.txt","36.8 g")&&has(wire,"summary.reason.txt","Brew switch"));
    gaggia::webbench::ScanSession scan;wire=wifiWire(scan,0);assert(has(wire,"networks.token.txt","0"));assert(scan.begin(t));wire=wifiWire(scan,0);assert(has(wire,"networks.status.txt","Scanning"));
    using A=gaggia::lcd_preview::ScanAuth;gaggia::webbench::ScanInput networks[]={{"Coffee Lab",2412,-42,A::Wpa2Psk},{"5GHz",5180,-10,A::Wpa2Psk},{"guest",2437,-51,A::Unsupported},{"unsafe\"ssid",2462,-60,A::Wpa2Psk},{"last",2472,-80,A::Wpa2Psk}};
    assert(scan.publish(scan.token(),networks,5)&&scan.count()==4);wire=wifiWire(scan,0);assert(decode(wire).size()==9&&has(wire,"networks.row0.txt","Coffee Lab")&&has(wire,"networks.info1.txt","Unsupported")&&has(wire,"networks.row2.txt","unsafe?ssid")&&has(wire,"networks.pg.txt","1 / 2"));wire=wifiWire(scan,3);assert(has(wire,"networks.row0.txt","last")&&has(wire,"networks.row1.txt",""));wire=wifiWire(scan,1);assert(has(wire,"networks.token.txt","0")&&has(wire,"networks.status.txt","Invalid page"));scan.clear();wire=wifiWire(scan,0);assert(has(wire,"networks.token.txt","0")&&has(wire,"networks.row0.txt",""));
    // Check the manifest's existing touch IDs against the actual route implementation.
    assert(touchRoute(20,1)==TouchAction::Profiles&&touchRoute(20,2)==TouchAction::Manual&&touchRoute(20,3)==TouchAction::Settings&&touchRoute(20,4)==TouchAction::Weight&&touchRoute(20,5)==TouchAction::Volume&&touchRoute(20,6)==TouchAction::Time);
    assert(touchRoute(21,1)==TouchAction::Local&&touchRoute(21,2)==TouchAction::Online&&touchRoute(21,3)==TouchAction::Refresh&&touchRoute(21,4)==TouchAction::Home&&touchRoute(23,1)==TouchAction::Flush&&touchRoute(23,2)==TouchAction::Home);
    std::string longName(32,'A');gaggia::webbench::ScanInput maximum[]={{longName,2412,-127,A::Wpa2Psk},{longName,2437,-127,A::Unsupported},{longName,2462,-127,A::Wpa2Psk}};
    assert(scan.begin(t+1)&&scan.publish(scan.token(),maximum,3));wire=wifiWire(scan,0);assert(decode(wire).size()==9&&has(wire,"networks.row2.txt",longName));wire=wifiWire(scan,0,"Network recovery required");assert(wire.text(HmiField::MachineNameLabel,longName)&&wire.bytes.size()-wire.size>=12);
    LocalProfilePage maxPage{};maxPage.token=UINT32_MAX;maxPage.count=maxPage.total=3;for(auto& row:maxPage.rows){std::memcpy(row.label.data(),longName.data(),longName.size());}wire=localWire(maxPage);assert(decode(wire).size()==5&&has(wire,"profiles.row2.txt",longName));
    unsigned safe=0;for(unsigned c=0;c<256;++c){HmiPageWire b;char x=char(c);bool expected=c>=32&&c<=126&&c!='"'&&c!='\\';assert(b.text(HmiField::Profile,{&x,1})==expected);assert(b.ok==expected);if(expected){++safe;assert(decode(b).size()==1);}else assert(!b.size);}
    HmiPageWire b;while(b.ok)b.text(HmiField::Profile,std::string(40,'x'));assert(!b.size&&!b.ok);assert(!b.text(HmiField::Clock,"test"));
    HmiPageWire invalid;assert(!invalid.text(static_cast<HmiField>(255),"test")&&!invalid.size);
    std::cout<<"HMI wire: 256 byte cases ("<<safe<<" accepted), bounded fail-closed batches, blank clock and stale telemetry, readiness, C/F, saved targets, catalog tokens, display preferences, retained summary, Wi-Fi scan projection passed.\n";
}
