#pragma once
// Host-only mock declarations for compiling the original thermal source.
#include <cstdint>
constexpr int PA15=15,PC13=113,PC14=114,PC15=115,PA12=12,PB15=215;
constexpr int HIGH=1,LOW=0,OUTPUT=1,OUTPUT_OPEN_DRAIN=2,INPUT_PULLUP=3;
inline void pinMode(int,int){}
inline int digitalRead(int){return HIGH;}
void digitalWrite(int,int);
template<class T,class U,class V> inline T constrain(T value,U low,V high){return value<low?T(low):value>high?T(high):value;}
