#pragma once

#include <stdint.h>

// 已保存网络的后台恢复策略，独立于单次连接尝试和网页操作
namespace swsWifi {
class StationReconnect {
  public:
    void init(bool saved, uint32_t now) { knownNetwork = saved; blocked = false; lost(now); }
    void online(uint32_t now) { init(true, now); }
    void lost(uint32_t now) { failures = 0; next = now + 8000; }
    void defer(uint32_t now) { next = now + 3000; }
    // 只累计已发起的连接尝试，等待 SDK 关联或网页操作不计入失败。
    void retryLater(uint32_t now, bool attempted) {
      if (attempted && failures < 2) ++failures;
      next = now + (failures == 0 ? 8000 : failures == 1 ? 15000 : 30000);
    }
    void failed() { blocked = true; }
    bool due(uint32_t now) const { return knownNetwork && !blocked && int32_t(now - next) >= 0; }
    bool known() const { return knownNetwork; }
    bool needsRescue() const { return failures >= 2; }

  private:
    bool knownNetwork = false, blocked = false;
    uint8_t failures = 0;
    uint32_t next = 0;
};
}
