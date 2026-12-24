#include "../isolated_web/src/ScanSession.h"
#include <cassert>
#include <iostream>
using namespace gaggia::webbench;
int main(){
    ScanSession s;assert(s.begin(10));assert(!s.begin(11));assert(!s.expired(10));assert(s.expired(9));assert(s.expired(10+ScanSession::TimeoutUs));
    ScanInput a[]={{"a\"b",2412,-40,gaggia::lcd_preview::ScanAuth::Wpa2Psk},{"5g",5180,-20,gaggia::lcd_preview::ScanAuth::Wpa2Psk}};
    assert(!s.publish(2,a,2));assert(s.publish(1,a,2));assert(s.count()==1);assert(s.row(1,0)->exactName()=="a\"b");assert(!s.row(2,0));assert(s.begin(30));assert(!s.row(1,0));s.fail();assert(!s.publish(2,a,2));assert(s.begin(40));assert(s.publish(3,a,2));s.clear();assert(!s.row(3,0));assert(s.begin(50));assert(s.token()==4);
    ScanSelection sel{};assert(scanSelection("4 0 7465737470617373",sel));assert(sel.token==4&&sel.index==0&&sel.passwordHex=="7465737470617373");for(auto bad:{"0 0 7465737470617373","1 20 7465737470617373","1 0 0","1 -1 7465737470617373","18446744073709551616 0 7465737470617373","1 0 746573747061737Z","1 0 7465737470617373 x","1  0 7465737470617373"})assert(!scanSelection(bad,sel));
    std::cout<<"Shared scan session: bounded snapshot, generations, invalidation, expiry and USB selection parser passed (host only).\n";
}
