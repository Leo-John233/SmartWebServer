#include "Protocol.h"

static int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool parseBrakeReply(const char *text, BrakeReply &reply) {
  if (!text) return false;
  for (int i = 0; i < 6; ++i) if (!text[i]) return false;
  if (text[6]) return false;
  const int a = hexDigit(text[0]), b = hexDigit(text[1]);
  const int c = hexDigit(text[4]), d = hexDigit(text[5]);
  if (a < 0 || b < 0 || c < 0 || d < 0 || (a == 0 && b == 0) ||
      (text[2] != '0' && text[2] != '1') || text[3] < '0' || text[3] > '5') return false;
  reply.token = uint8_t(a * 16 + b);
  reply.target = text[2] == '1';
  reply.status = uint8_t(text[3] - '0');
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
  token_ = 0;
  synchronizing_ = true;
  resetRequested_ = false;
  resetWaiting_ = false;
  attempted_ = false;
  status_ = 0;
}

void BrakePolicy::setProtection(bool enabled) {
  if (protection_ == enabled && !manual_) return;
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
  if (nativeOff_ || manual_ || !protection_ || !fault() || !token_ || synchronizing_ || resetRequested_ || resetWaiting_) return false;
  resetRequested_ = true;
  attempted_ = false;
  return true;
}

uint32_t BrakePolicy::interval() const {
  if (lost_ || misses_ >= 3) return NormalMs;
  return misses_ || synchronizing_ ? RetryMs : NormalMs;
}

bool BrakePolicy::due(uint32_t now) const {
  return !syncedOff_ && (!attempted_ || uint32_t(now - lastAttempt_) >= interval());
}

bool BrakePolicy::overdue(uint32_t now) const {
  return due(now) && (!attempted_ || uint32_t(now - lastAttempt_) >= interval() + (interval() == RetryMs ? 40 : 100));
}

char BrakePolicy::prepare(uint8_t &ack, uint32_t now) {
  sentMode_ = nativeOff_ ? 'X' : resetRequested_ ? 'R' : manual_ ? 'H' : protection_ ? 'A' : 'D';
  if (sentMode_ == 'R') resetWaiting_ = true;
  resetRequested_ = false;
  sentAck_ = ack = token_;
  attempted_ = true;
  lastAttempt_ = now;
  return sentMode_;
}

void BrakePolicy::miss(uint32_t now) {
  token_ = 0;
  synchronizing_ = true;
  driverSeen_ = false;
  if (misses_ != 255) ++misses_;
  tick(now);
}

void BrakePolicy::receive(const BrakeReply &reply, uint32_t now) {
  // 只有预期的下一令牌证明本次回执被主控接收
  const uint8_t expected = sentAck_ == 255 ? 1 : uint8_t(sentAck_ + 1);
  if (!reply.token || (sentAck_ && reply.token != expected)) {
    miss(now);
    return;
  }
  token_ = reply.token;
  // 同步回复本身不能证明双向通信，也不能刷新失联期限
  if (!sentAck_) return;
  misses_ = 0;
  lastValid_ = now;
  driver_ = reply.driver;
  driverSeen_ = true;
  driverAt_ = now;
  synchronizing_ = false;
  status_ = reply.status;
  if (nativeOff_) {
    released_ = true;
    if (sentMode_ == 'X' && reply.status == 5) syncedOff_ = true;
    return;
  }
  if (manual_) { released_ = true; return; }
  // 复位在主控循环中执行，下一次正常应答才显示最终结果
  if (resetWaiting_ && sentMode_ != 'R') {
    if (reply.status < 3) lost_ = false;
    resetWaiting_ = false;
  }
  if (reply.status != 5 && (!reply.target || !lost_)) released_ = reply.target;
}

void BrakePolicy::tick(uint32_t now, bool identityLost) {
  if (identityLost) {
    // 身份恢复失败后重新同步令牌 不延长主控的运动许可
    token_ = 0;
    synchronizing_ = true;
    driverSeen_ = false;
  }
  if (!nativeOff_ && !manual_ && !lost_ && (identityLost || misses_ >= 3) && uint32_t(now - lastValid_) >= LinkGuardMs) {
    lost_ = true;
    released_ = false;
  }
}

uint8_t BrakePolicy::driver(uint32_t now) const {
  return driverSeen_ && uint32_t(now - driverAt_) <= NormalMs * 2 ? driver_ : 0xFF;
}
