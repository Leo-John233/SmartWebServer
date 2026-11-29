#include "Page.h"
#include "View.h"
#include "BoardIo.h"
#include "../brake/Brake.h"
#include "../../libApp/status/Status.h"
#include "../ui/Template.h"

static const char *brakeMessage() {
  if (!brake.started()) return brake.startFailed() ? L_IO_BRAKE_START_FAILED : L_IO_BRAKE_STARTING;
  const BrakePolicy &p = brake.policy();
  if (p.manual()) return p.hasReply() && p.status() == 1 ? L_IO_BRAKE_MANUAL_STATE : L_IO_BRAKE_MANUAL_WAITING;
  if (p.lost() || p.status() == 4) return L_IO_BRAKE_STALE;
  if (p.status() == 3) return L_IO_BRAKE_FAULT;
  if (!p.hasReply()) return L_IO_BRAKE_WAITING;
  if (p.status() == 6) return L_IO_BRAKE_DRIVER_UNKNOWN;
  if (p.status() == 2) return L_IO_BRAKE_STOPPING;
  if (!p.protection()) return p.released() ? L_IO_BRAKE_STOPPING : L_IO_BRAKE_DISABLED;
  if (p.status() == 1 && p.released()) return L_IO_BRAKE_RELEASED;
  return L_IO_BRAKE_WAITING;
}

static const char *faultMessage() {
  const BrakePolicy &p = brake.policy();
  if (!p.manual() && (p.lost() || p.status() == 4))
    return status.onStepFound ? L_IO_FAULT_FEEDBACK : L_IO_FAULT_DISCONNECTED;
  return "";
}

static bool showReset() {
  const BrakePolicy &p = brake.policy();
  return p.fault() && p.protection() && !p.manual();
}

void boardIoTile(String &data) {
  if (!boardIo.activityAvailable() && !brake.available()) return;
  data.concat(FPSTR(html_board_io_begin));
  if (boardIo.activityAvailable()) {
    const char *enabled = boardIo.activityEnabled() ? "true" : "false";
    const char *values[] = {enabled, enabled};
    appendPageTemplate(data, html_board_io_activity, values, 2);
  }
  if (brake.available()) {
    const char *enabled = brake.policy().protection() ? "true" : "false";
    const char *values[] = {enabled, enabled, brakeMessage(), faultMessage(), showReset() ? "true" : "false"};
    appendPageTemplate(data, html_board_io_brake, values, 5);
  }
  data.concat(F("<p class='sws-io-error' role='alert'></p></section>"));
}

void boardIoTileAjax(String &data) {
  if (boardIo.activityAvailable()) {
    data.concat(F("sws-io-activity|"));
    data.concat(boardIo.activityEnabled() ? "selected\n" : "unselected\n");
  }
  if (brake.available()) {
    data.concat(F("sws-io-protection|"));
    data.concat(brake.policy().protection() ? "selected\n" : "unselected\n");
    data.concat(F("sws-io-brake-state|")); data.concat(brakeMessage()); data.concat("\n");
    data.concat(F("sws-io-fault|")); data.concat(faultMessage()); data.concat("\n");
    data.concat(F("sws-io-retry-stop|")); data.concat(showReset() ? "selected\n" : "unselected\n");
  }
}

void handleBoardIo() {
  www.sendHeader("Cache-Control", "no-store");
  www.sendHeader("Connection", "close");
  if (www.method() == HTTP_POST) {
    const String action = www.arg("action");
    if (action != "") {
      if (!brake.available() || (action != "reset" && action != "manual-unlock")) {
        www.send(400, "application/json", "{}"); return;
      }
      const bool accepted = action == "manual-unlock" ? brake.unlockManually() : brake.resetFault();
      if (!accepted) { www.send(409, "application/json", "{}"); return; }
    } else {
      const String setting = www.arg("setting"), value = www.arg("enabled");
      if ((setting != "activity" && setting != "protection") || (value != "0" && value != "1")) {
        www.send(400, "application/json", "{}"); return;
      }
      const bool enabled = value == "1";
      if (setting == "activity") {
        if (!boardIo.activityAvailable()) { www.send(409, "application/json", "{}"); return; }
        if (!boardIo.saveActivity(enabled)) { www.send(500, "application/json", "{}"); return; }
      } else {
        if (!brake.available()) { www.send(409, "application/json", "{}"); return; }
        // 关闭时先进入停止流程，保存失败也不撤销停止请求
        if (!enabled && !brake.setProtection(false)) { www.send(409, "application/json", "{}"); return; }
        if (!boardIo.saveProtection(enabled)) { www.send(500, "application/json", "{}"); return; }
        if (enabled && !brake.setProtection(true)) { www.send(409, "application/json", "{}"); return; }
      }
    }
  } else if (www.method() != HTTP_GET) {
    www.send(405, "application/json", "{}"); return;
  }
  String message = brakeMessage();
  message.replace("\\", "\\\\"); message.replace("\"", "\\\"");
  String fault = faultMessage();
  fault.replace("\\", "\\\\"); fault.replace("\"", "\\\"");
  String result = "{\"activity\":";
  result.concat(boardIo.activityEnabled() ? "true" : "false");
  result.concat(",\"protection\":"); result.concat(brake.policy().protection() ? "true" : "false");
  result.concat(",\"manualUnlocked\":"); result.concat(brake.policy().manual() ? "true" : "false");
  result.concat(",\"locked\":"); result.concat(brake.policy().fault() ? "true" : "false");
  result.concat(",\"showUnlock\":"); result.concat(brake.policy().released() ? "false" : "true");
  result.concat(",\"showStopRetry\":"); result.concat(showReset() ? "true" : "false");
  result.concat(",\"message\":\""); result.concat(message);
  result.concat("\",\"fault\":\""); result.concat(fault);
  result.concat("\"}");
  www.send(200, "application/json; charset=utf-8", result);
}
