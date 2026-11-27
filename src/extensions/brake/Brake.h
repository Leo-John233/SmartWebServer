#pragma once
#include "../../Common.h"
#include "Config.h"
#include "Protocol.h"

class Brake {
public:
  void initPin();
  void begin(bool protection);
  void tick();
  void poll();
  void syncDisabledMode() {
    #if RA_BRAKE_PROTECTION == OFF && SWS_RA_BRAKE_PIN != OFF
      if (!policy_.syncedOff()) poll();
    #endif
  }
  bool setProtection(bool enabled);
  bool unlockManually();
  bool resetFault();
  bool available() const { return RA_BRAKE_PROTECTION == ON && SWS_RA_BRAKE_PIN != OFF; }
  bool ownsPin(int pin) const { return pin >= 0 && pin == SWS_RA_BRAKE_PIN; }
  bool started() const { return started_; }
  bool startFailed() const { return startFailed_; }
  const BrakePolicy &policy() const { return policy_; }

private:
  void applyOutput();
  void updateTask();
  BrakePolicy policy_;
  uint8_t task_ = 0, outputTask_ = 0;
  uint32_t taskInterval_ = 0;
  int level_ = -1;
  bool started_ = false, startFailed_ = false, servicing_ = false;
  bool kicked_ = false, promoted_ = false;
};

extern Brake brake;
