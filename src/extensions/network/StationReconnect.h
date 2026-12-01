#pragma once

#include <stdint.h>

// 已保存网络的一次有限后台恢复，时间均从开机连接或掉线开始计算。
namespace swsWifi {
class StationReconnect {
  public:
    void init(bool saved, uint32_t now) { knownNetwork = saved; lost(now); }
    void online(uint32_t now) { (void)now; knownNetwork = true; running = false; }
    void lost(uint32_t now) {
      running = knownNetwork;
      attemptedOnce = false;
      firstObservation = true;
      associating = false;
      started = now;
      next = now + 8000;
    }
    // 连续关联也要有上限；第一次轮询较晚时从启动/掉线时刻保守计时。
    void observeAssociation(uint32_t now, bool inProgress) {
      if (!running) return;
      if (inProgress && !associating) associationStarted = firstObservation ? started : now;
      associating = inProgress;
      firstObservation = false;
    }
    void defer(uint32_t now) { next = now + 3000; }
    void attempted() { attemptedOnce = true; }
    void failed() { running = false; }
    bool due(uint32_t now) const {
      return running && !attemptedOnce && int32_t(now - next) >= 0;
    }
    bool expired(uint32_t now) const {
      return running && (uint32_t(now - started) >= 33000 ||
        (associating && uint32_t(now - associationStarted) >= 25000));
    }
    bool known() const { return knownNetwork; }
    bool active() const { return running; }

  private:
    bool knownNetwork = false, running = false, attemptedOnce = false;
    bool firstObservation = false, associating = false;
    uint32_t started = 0, next = 0, associationStarted = 0;
};
}
