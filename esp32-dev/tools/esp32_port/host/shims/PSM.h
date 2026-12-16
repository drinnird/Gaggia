#pragma once
// Deliberately a no-I/O stub. NOT the real PSM timing library.
class PSM {
public:
  PSM(unsigned char,unsigned char,unsigned int,int,unsigned char,unsigned char) {}
  void initTimer(unsigned int,int) {}
  void set(unsigned int) {}
  long getCounter() {return 0;}
  void resetCounter() {}
  void stopAfter(long) {}
  unsigned int cps() {return 50;}
  void setDivider(unsigned char) {}
  void shiftDividerCounter(char=1) {}
};
