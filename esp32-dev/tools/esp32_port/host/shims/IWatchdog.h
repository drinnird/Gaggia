#pragma once
struct HostWatchdog {
  bool isReset() { return false; }
  void clearReset() {}
  void begin(unsigned long) {}
  void reload() {}
};
inline HostWatchdog IWatchdog;
