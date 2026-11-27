#pragma once
#include <stdint.h>

struct BrakeReply {
  uint8_t token = 0;
  uint8_t status = 0;
  uint8_t driver = 0xFF;
  bool target = false;
};

bool parseBrakeReply(const char *text, BrakeReply &reply);

class BrakePolicy {
public:
  enum : uint32_t { NormalMs = 1500, RetryMs = 250, LinkGuardMs = 5000 };
  void begin(bool nativeOff, bool protection, bool dropOnLoss, uint32_t now);
  void setProtection(bool enabled);
  void unlockManually();
  bool requestReset();
  bool due(uint32_t now) const;
  bool overdue(uint32_t now) const;
  bool needsSerialRecovery(uint32_t now) const { return !syncedOff_ && misses_ >= 3 && uint32_t(now - lastValid_) >= LinkGuardMs; }
  uint32_t interval() const;
  char prepare(uint8_t &ack, uint32_t now);
  void receive(const BrakeReply &reply, uint32_t now);
  void miss(uint32_t now);
  void tick(uint32_t now);
  bool released() const { return released_; }
  bool protection() const { return protection_; }
  bool manual() const { return manual_; }
  bool lost() const { return lost_; }
  bool syncedOff() const { return syncedOff_; }
  bool fault() const { return lost_ || status_ == 3 || status_ == 4; }
  uint8_t status() const { return status_; }
  uint8_t driver(uint32_t now) const;
  bool synchronizing() const { return synchronizing_; }

private:
  void changeMode();
  bool nativeOff_ = false, protection_ = false, dropOnLoss_ = false;
  bool manual_ = false, released_ = false, lost_ = false, syncedOff_ = false;
  bool attempted_ = false, synchronizing_ = true, resetRequested_ = false;
  bool driverSeen_ = false, resetWaiting_ = false;
  uint8_t token_ = 0, sentAck_ = 0, misses_ = 0, status_ = 0, driver_ = 0xFF;
  char sentMode_ = 'X';
  uint32_t lastAttempt_ = 0, lastValid_ = 0, driverAt_ = 0;
};
