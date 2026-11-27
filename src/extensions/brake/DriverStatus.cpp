#include "Brake.h"
#include "../status/DriverStatus.h"

void State::updateBrakeDriverStatus() {
  if (!brake.available()) return;
  const uint8_t flags = brake.policy().driver(millis());
  DriverStatusEx &value = driver[0];
  value.valid = status.onStepFound && flags != 0xFF;
  value.standstill = flags & 0x01;
  value.outputA.openLoad = flags & 0x02;
  value.outputB.openLoad = flags & 0x04;
  value.outputA.shortToGround = flags & 0x08;
  value.outputB.shortToGround = flags & 0x10;
  value.overTemperature = flags & 0x20;
  value.overTemperaturePreWarning = flags & 0x40;
  value.fault = flags & 0x80;
  value.communicationFailure = false;
  formatControllerDriver(value, driverStatusStr[0], sizeof(driverStatusStr[0]));
}
