#pragma once

#include <Arduino.h>

enum class DaisyBootState { timeout, rescue, ready };

struct DaisyBootReport {
  DaisyBootState state = DaisyBootState::timeout;
  char slot = '\0';
  bool trial = false;
  char app[48] = {};
};

struct DaisyBootOutcome {
  DaisyBootReport boot;
  bool retried = false;
};

extern HardwareSerial daisyUart;
int readUartByte(unsigned long startedAt, unsigned long timeoutMs);
bool checkDaisyStartupRequest(bool assertRequest);
DaisyBootOutcome bootDaisyWithFallback();

void startWifiUpdater();
void pollWifiUpdater();
void printWifiUpdaterAccess();
bool wifiUpdateBusy();
