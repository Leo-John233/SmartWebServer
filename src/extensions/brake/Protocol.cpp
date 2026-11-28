#include "Protocol.h"

static int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool parseBrakeReply(const char *text, BrakeReply &reply) {
  if (!text) return false;
  for (int i = 0; i < 4; ++i) if (!text[i]) return false;
  if (text[4]) return false;
  const int c = hexDigit(text[2]), d = hexDigit(text[3]);
  if (c < 0 || d < 0 || (text[0] != '0' && text[0] != '1') ||
      text[1] < '0' || text[1] > '6') return false;
  reply.target = text[0] == '1';
  reply.status = uint8_t(text[1] - '0');
  reply.driver = uint8_t(c * 16 + d);
  return true;
}

void BrakePolicy::begin(bool nativeOff, bool protection, uint32_t now) {
  nativeOff_ = nativeOff;
  protection_ = protection;
  released_ = nativeOff;
  lastValid_ = now;
}

void BrakePolicy::changeMode() {
  driverSeen_ = false;
  resetRequested_ = false;
  resetWaiting_ = false;
  attempted_ = false;
  status_ = 0;
}

void BrakePolicy::setProtection(bool enabled) {
  if (protection_ == enabled && !manual_) return;
  // 失联或发送未确认时退出手动 必须先静默等待主控停机
  if (manual_ && (lost_ || guarding_ || unconfirmedTx_)) guarding_ = true;
  protection_ = enabled;
  manual_ = false;
  changeMode();
}

void BrakePolicy::unlockManually() {
  manual_ = true;
  protection_ = false;
  released_ = true;
  changeMode();
}

bool BrakePolicy::requestReset() {
  if (nativeOff_ || manual_ || !protection_ || !fault() || !driverSeen_ || guarding_ || resetRequested_ || resetWaiting_) return false;
  resetRequested_ = true;
  attempted_ = false;
  return true;
}

uint32_t BrakePolicy::interval() const {
  if (lost_ || misses_ >= 3) return NormalMs;
  return misses_ || !driverSeen_ ? RetryMs : NormalMs;
}

bool BrakePolicy::due(uint32_t now) const {
  return !syncedOff_ && (manual_ || !guarding_) && (!attempted_ || uint32_t(now - lastAttempt_) >= interval());
}

bool BrakePolicy::overdue(uint32_t now) const {
  return due(now) && (!attempted_ || uint32_t(now - lastAttempt_) >= interval() + (interval() == RetryMs ? 40 : 100));
}

char BrakePolicy::prepare(uint32_t now) {
  sentMode_ = nativeOff_ ? 'X' : resetRequested_ ? 'R' : manual_ ? 'H' : protection_ ? 'A' : 'D';
  if (sentMode_ == 'R') resetWaiting_ = true;
  resetRequested_ = false;
  attempted_ = true;
  lastAttempt_ = now;
  return sentMode_;
}

void BrakePolicy::miss(uint32_t now) {
  lastTxEnd_ = now;
  unconfirmedTx_ = true;
  driverSeen_ = false;
  if (sentMode_ == 'R') resetWaiting_ = false;
  if (misses_ != 255) ++misses_;
  tick(now);
}

void BrakePolicy::receive(const BrakeReply &reply, uint32_t now) {
  // 手动请求可能发生在旧事务等待期间 丢弃旧模式回复并保留静默计时
  if (manual_ && sentMode_ != 'H') {
    lastTxEnd_ = now;
    unconfirmedTx_ = true;
    return;
  }
  misses_ = 0;
  lastValid_ = now;
  unconfirmedTx_ = false;
  driver_ = reply.driver;
  driverSeen_ = true;
  driverAt_ = now;
  status_ = reply.status;
  if (nativeOff_) {
    released_ = true;
    if (sentMode_ == 'X' && reply.status == 5) syncedOff_ = true;
    return;
  }
  if (manual_) {
    released_ = true;
    // 主控确认手动准入后清除旧失联 标记仍在过渡的故障回复
    if (reply.target && reply.status == 1) lost_ = guarding_ = false;
    else if (reply.status == 3 || reply.status == 4) guarding_ = true;
    return;
  }
  if (reply.status == 6) {
    lost_ = false;
    resetWaiting_ = false;
    released_ = false;
    return;
  }
  // 复位在主控循环中执行，下一次正常应答才显示最终结果
  if (resetWaiting_ && sentMode_ != 'R') {
    if (reply.status < 3) lost_ = false;
    resetWaiting_ = false;
  }
  if (reply.status != 5 && (!reply.target || !lost_)) released_ = reply.target;
}

void BrakePolicy::tick(uint32_t now, bool identityLost) {
  if (!nativeOff_ && (!lost_ || manual_) && (identityLost || misses_ >= 3)) {
    // 触发后保持静默 直到主控的步进许可可以过期
    guarding_ = true;
    driverSeen_ = false;
  }
  if (!nativeOff_ && !manual_ && guarding_ && uint32_t(now - lastValid_) >= LinkGuardMs &&
      (!unconfirmedTx_ || uint32_t(now - lastTxEnd_) >= QuietGuardMs)) {
    lost_ = true;
    released_ = false;
    guarding_ = false;
    resetRequested_ = resetWaiting_ = false;
    attempted_ = false;
  }
}

uint8_t BrakePolicy::driver(uint32_t now) const {
  return driverSeen_ && uint32_t(now - driverAt_) <= NormalMs * 2 ? driver_ : 0xFF;
}
