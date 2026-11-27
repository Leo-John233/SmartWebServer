#pragma once
#include "../../Common.h"
#include "Config.h"
#include "Activity.h"

class BoardIo {
public:
  void begin();
  void tick();
  void networkActivity();
  bool saveActivity(bool enabled);
  bool saveProtection(bool enabled);
  bool activityAvailable() const { return SWS_ACTIVITY_LED_PIN != OFF; }
  bool activityEnabled() const { return settings_ & 1; }
  bool protectionSetting() const { return settings_ & 2; }
  bool ownsPin(int pin) const { return pin >= 0 && pin == SWS_ACTIVITY_LED_PIN; }

private:
  bool saveSettings(uint8_t settings);
  uint8_t settings_ = 3;
  uint32_t trafficAt_ = 0;
  bool trafficSeen_ = false;
  bool started_ = false;
  int ledLevel_ = -1;
};

extern BoardIo boardIo;
