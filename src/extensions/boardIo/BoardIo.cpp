#include "BoardIo.h"
#include "../../lib/nv/Nv.h"
#include "../../lib/tasks/OnTask.h"
#include "../../libApp/status/Status.h"

BoardIo boardIo;
#if SWS_ACTIVITY_LED_PIN != OFF
  static void pollBoardOutputs() { boardIo.tick(); }
#endif

void BoardIo::begin() {
  const KvPartition::Status result = nv().kv().get("BOARD_IO_SETTINGS", settings_);
  if (result == KvPartition::Status::NotFound) nv().kv().put("BOARD_IO_SETTINGS", settings_);
  else if (result != KvPartition::Status::Ok || settings_ > 3) settings_ = 3;
  #if SWS_ACTIVITY_LED_PIN != OFF
    digitalWrite(SWS_ACTIVITY_LED_PIN, HIGH);
    pinMode(SWS_ACTIVITY_LED_PIN, OUTPUT);
    ledLevel_ = HIGH;
    started_ = tasks.add(20, 0, true, 1, pollBoardOutputs, "BoardIO");
    tick();
  #endif
}

void BoardIo::tick() {
  if (!started_) return;
  #if SWS_ACTIVITY_LED_PIN != OFF
    const uint32_t now = millis();
    const bool lit = !status.onStepFound ? (now / 400) % 2 == 0 :
                     !activityEnabled() ? LED_STATUS_ON_STATE == LOW :
                     trafficSeen_ && uint32_t(now - trafficAt_) < 180 && (now / 120) % 2 == 0;
    const int level = lit ? LOW : HIGH;
    if (level != ledLevel_) { digitalWrite(SWS_ACTIVITY_LED_PIN, level); ledLevel_ = level; }
  #endif
}

void BoardIo::networkActivity() {
  if (!started_) return;
  trafficSeen_ = true;
  trafficAt_ = millis();
}

void swsNetworkActivity() { boardIo.networkActivity(); }

bool BoardIo::saveSettings(uint8_t settings) {
  if (nv().kv().put("BOARD_IO_SETTINGS", settings) != KvPartition::Status::Ok) return false;
  settings_ = settings;
  return true;
}

bool BoardIo::saveActivity(bool enabled) { return saveSettings((settings_ & 2) | (enabled ? 1 : 0)); }
bool BoardIo::saveProtection(bool enabled) { return saveSettings((settings_ & 1) | (enabled ? 2 : 0)); }
