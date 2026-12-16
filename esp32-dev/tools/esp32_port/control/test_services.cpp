#include "ServicePrimitives.h"
#include "NextionIntake.h"
#include <string_view>
#include <cassert>
#include <iostream>
using namespace gaggia::control;
int main(){
 Transfer t;assert(!t.begin(0,0,2));assert(!t.begin(0,10,5));assert(t.begin(0,10,2));auto id=t.id();assert(!t.begin(1,10,2));assert(!t.complete(2,id+1,true,{},2).accepted);auto r=t.complete(9,id,true,{0x12,0x30,0,0},2);assert(r.accepted&&r.started==0&&r.bytes[1]==0x30);assert(t.begin(10,10,4));id=t.id();t.tick(20);assert(t.state()==TransferState::Failed);assert(!t.complete(21,id,true,{},4).accepted);assert(!t.recover(22,false));assert(!t.begin(22,10,2));assert(t.recover(22,true));assert(t.begin(23,10,2));assert(!t.complete(24,id,true,{},2).accepted);assert(!t.complete(25,t.id(),true,{},1).accepted);assert(t.state()==TransferState::Failed);assert(t.recover(26,true));assert(t.begin(27,10,2));assert(!t.complete(28,t.id(),false,{},2).accepted);assert(t.recover(29,true));assert(!t.begin(28,10,2));assert(!t.begin(UINT64_MAX,1,2));assert(t.begin(30,10,2));t.tick(29);assert(t.state()==TransferState::Failed);
 StorageArbiter a;a.requestSave();assert(a.beginMachine());assert(!a.beginFlash(true,true,false));assert(!a.endMachine(false));assert(a.endMachine(true));assert(!a.beginFlash(false,true,false));assert(!a.beginFlash(true,false,false));assert(!a.beginFlash(true,true,true));assert(a.beginFlash(true,true,false));assert(!a.beginMachine());assert(!a.endFlash(false,true));assert(!a.beginMachine());a.requestSave();assert(a.endFlash(true,true)&&a.pending());assert(a.beginFlash(true,true,false));assert(a.endFlash(true,false)&&a.pending());assert(a.beginFlash(true,true,false));assert(a.endFlash(true,true)&&!a.pending());assert(a.beginMachine());
 DisplayStartup lcd;assert(lcd.begin(0,100));lcd.byte(1,0x88);lcd.byte(2,0xff);lcd.byte(3,0x88);lcd.byte(4,0xff);lcd.byte(5,0xff);lcd.byte(6,0xff);assert(lcd.status()==DisplayStatus::SeenStartup);assert(lcd.begin(10,10));lcd.byte(11,0x88);lcd.tick(20);lcd.byte(21,0xff);assert(lcd.status()==DisplayStatus::TimedOut);assert(!lcd.begin(UINT64_MAX,1));
 auto alias=displayAlias("A\"\n\xff\xff\xff;B");assert(std::string_view(alias.data())=="A______B");auto longName=displayAlias("abcdefghijklmnopqrstuvwxyz0123456789");assert(std::string_view(longName.data()).size()==32);
 std::cout<<"PASS: bounded transfer timeout, late completion, short read, recovery and flash arbitration, bounded Nextion startup and safe display alias scenarios\n";
}
