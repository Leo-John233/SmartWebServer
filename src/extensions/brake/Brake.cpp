#include "Brake.h"
#include "../../lib/tasks/OnTask.h"
#include "../../libApp/cmd/Cmd.h"
#include "../../libApp/status/Status.h"

Brake brake;
static void pollBrakeOutput() { brake.tick(); }
static void pollBrakeLink() { brake.poll(); }

void Brake::initPin() {
  #if SWS_RA_BRAKE_PIN != OFF
    level_ = available() ? LOW : HIGH;
    digitalWrite(SWS_RA_BRAKE_PIN, level_);
    pinMode(SWS_RA_BRAKE_PIN, OUTPUT);
  #endif
}

void Brake::begin(bool protection) {
  #if SWS_RA_BRAKE_PIN == OFF
    return;
  #endif
  policy_.begin(!available(), protection, millis());
  // 关闭模式借用原有状态轮询同步 无需创建抱闸任务
  if (!available()) { started_ = true; return; }
  outputTask_ = tasks.add(20, 0, true, 1, pollBrakeOutput, "BrakeIO");
  if (!outputTask_) { startFailed_ = true; return; }
  task_ = tasks.add(0, 0, true, 4, pollBrakeLink, "BrakeLink");
  if (!task_) { tasks.remove(outputTask_); outputTask_ = 0; startFailed_ = true; return; }
  tasks.setPeriodMicros(task_, BrakePolicy::NormalMs * 1000UL);
  taskInterval_ = BrakePolicy::NormalMs;
  started_ = true;
  tick();
}

void Brake::applyOutput() {
  #if SWS_RA_BRAKE_PIN != OFF
    const int target = !available() || policy_.released() ? HIGH : LOW;
    if (target != level_) { digitalWrite(SWS_RA_BRAKE_PIN, target); level_ = target; }
  #endif
}

void Brake::updateTask() {
  if (!task_) return;
  const uint32_t interval = policy_.interval();
  if (interval != taskInterval_) {
    tasks.setPeriodMicros(task_, interval * 1000UL);
    taskInterval_ = interval;
  }
}

void Brake::tick() {
  if (!started_ || servicing_) return;
  const uint32_t now = millis();
  const bool identityLost = status.identityRecoveryFailed();
  policy_.tick(now, identityLost);
  applyOutput();
  if (identityLost) return;
  updateTask();
  if (policy_.due(now)) {
    if (policy_.overdue(now) && !promoted_) { tasks.setPriority(task_, 1); promoted_ = true; }
    if (!kicked_) { tasks.immediate(task_); kicked_ = true; }
  }
}

void Brake::poll() {
  if (!started_) return;
  kicked_ = false;
  if (servicing_ || status.identityRecoveryFailed() || !policy_.due(millis())) {
    if (promoted_) { tasks.setPriority(task_, 4); promoted_ = false; }
    return;
  }
  servicing_ = true;
  const char mode = policy_.prepare(millis());
  #if SWS_RA_BRAKE_PIN != OFF
    const int readback = digitalRead(SWS_RA_BRAKE_PIN) == HIGH ? 1 : 0;
  #else
    const int readback = 1;
  #endif
  char command[9], response[80];
  snprintf(command, sizeof(command), ":GXb%c%d#", mode, readback);
  const bool received = onStep.processCommand(command, response, 200);
  BrakeReply parsed;
  const size_t length = strlen(response);
  if (received && length && response[length - 1] == '#') {
    response[length - 1] = 0;
    if (parseBrakeReply(response, parsed)) policy_.receive(parsed, millis());
    else policy_.miss(millis());
  } else policy_.miss(millis());
  servicing_ = false;
  if (promoted_) { tasks.setPriority(task_, 4); promoted_ = false; }
  if (available()) tick();
}

bool Brake::setProtection(bool enabled) {
  if (!started_ || servicing_ || !available()) return false;
  policy_.setProtection(enabled);
  tick();
  return true;
}

bool Brake::unlockManually() {
  if (!started_ || !available()) return false;
  policy_.unlockManually();
  // 等待旧串口事务时也立即松闸 事务结束后再发送手动模式
  applyOutput();
  if (!servicing_) tick();
  return true;
}

bool Brake::resetFault() {
  if (!started_ || servicing_ || !available() || !policy_.requestReset()) return false;
  tick();
  return true;
}
