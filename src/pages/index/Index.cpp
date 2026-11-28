// -----------------------------------------------------------------------------------
// The home page, status information
#include "Index.h"
#include "../../extensions/ui/Template.h"

#include "../Page.h"
#include "../../extensions/ui/Layouts.h"
#include "../Pages.common.h"
#include "../../extensions/boardIo/Page.h"
#include "../../extensions/boardIo/BoardIo.h"
#include "../../extensions/brake/Brake.h"

void processIndexGet();

void handleRoot()
{
  state.lastControllerPageLoadTime = millis();
  SERIAL_ONSTEP.setTimeout(webTimeout);

  // 表单和首次加载读取主控，普通刷新复用后台快照
  const bool submitted = www.args() > 0;
  if (submitted) {
    onStep.serialRecvFlush();
    processIndexGet();
  }
  if (submitted || !state.controllerStatusReady) state.updateController(true);
  else state.updateBrakeDriverStatus();

  www.setContentLength(CONTENT_LENGTH_UNKNOWN);
  www.sendHeader("Connection", "close");
  www.sendHeader("Cache-Control", "no-cache");
  www.send(200, "text/html", String());

  pageHead();
  if (!pageClientConnected()) return;
  String data;
  data.reserve(1024);
  data.concat(FPSTR(html_body_begin));
  www.sendContentAndClear(data);
  if (!pageClientConnected()) return;
  pageHeader(PAGE_CONTROLLER);
  if (!pageClientConnected()) return;
  data.concat(FPSTR(html_onstep_page_begin));

  // OnStep wasn't found, show warning and info.
  if (!status.onStepFound) {
    data.concat(FPSTR(html_bad_comms_message));
    data.concat(FPSTR(html_page_and_body_end));
    www.sendContentAndClear(data);
    www.sendContent("");
    return;
  }

  // scripts
  data.concat(F("<script>var ajaxPage='index.txt';</script>\n"));
  data.concat(FPSTR(html_script_ajax));
  if (data.length() >= 768) { www.sendContentAndClear(data); }
  if (!pageClientConnected()) return;
  appendPageFormat(data, html_script_ajax_get, "index-ajax-get.txt");
  if (data.length() >= 768) { www.sendContentAndClear(data); }

  // 概况与驱动分区展示，详细参数在卡片内展开
  data.concat(FPSTR(html_layout_controller_begin));


  if (!pageClientConnected()) return;
  statusTile(data);
  if (!pageClientConnected()) return;
  data.concat(FPSTR(html_layout_controller_axes));

  int numShown = 0;
  int numAxes = 5;
  if (status.getVersionMajor() >= 10) numAxes = 9;
  for (int axis = 0; axis < numAxes; axis++)
  {
    if (!pageClientConnected()) return;
    if (axisTile(axis, data)) numShown++;
  }

  data.concat(FPSTR(html_layout_controller_axes_end));

  #if DISPLAY_SERVO_MONITOR == ON
    if (!pageClientConnected()) return;
    data.concat(F("<hr>"));
    servoTile(data);
    data.concat(F("<br class=\"clear\" />\n"));
  #endif

  #if DISPLAY_STALLGUARD_MONITOR == ON
    if (!pageClientConnected()) return;
    data.concat(F("<hr>"));
    stallGuardTile(data);
    data.concat(F("<br class=\"clear\" />\n"));
  #endif

  #if DRIVE_CONFIGURATION == ON
    data.concat(FPSTR(html_layout_controller_advanced));
    if (numShown == 0) data.concat(F("<br />" L_ADV_SET_NO_EDIT "<br />"));

    appendPageFormat(data, html_form_begin, "index.htm");

    data.concat(F("<br /><button name='advanced' type='submit' "));
    if (numShown == 0) data.concat(F("value='enable'>" L_ADV_ENABLE "</button>")); else data.concat(F("value='disable'>" L_ADV_DISABLE "</button>"));

    data.concat(FPSTR(html_form_end));
    if (data.length() >= 768) { www.sendContentAndClear(data); }
    if (!pageClientConnected()) return;

    if (numShown > 0) {
      data.concat(FPSTR(html_configAxesNotes));
      if (status.getVersionMajor() < 10) data.concat(FPSTR(html_configAxesNotesOnStep));
    } else
      data.concat(F("<br /><hr>"));
    if (data.length() >= 768) { www.sendContentAndClear(data); }
    if (!pageClientConnected()) return;
  #endif

  #if DRIVE_CONFIGURATION == ON
    data.concat(FPSTR(html_layout_controller_advanced_end));
  #endif
  data.concat(FPSTR(html_layout_controller_end));
  data.concat(FPSTR(html_script_collapsible));

  data.concat(FPSTR(html_page_and_body_end));

  www.sendContentAndClear(data);
  www.sendContent("");
}

void indexAjaxGet()
{
  www.setContentLength(CONTENT_LENGTH_UNKNOWN);
  www.sendHeader("Connection", "close");
  www.sendHeader("Cache-Control", "no-cache");
  www.send(200, "text/plain", String());

  processIndexGet();

  www.sendContent("");
}

void indexAjax() {
  String data = "";
  data.reserve(1024);

  www.setContentLength(CONTENT_LENGTH_UNKNOWN);
  www.sendHeader("Connection", "close");
  www.sendHeader("Cache-Control", "no-cache");
  www.send(200, "text/plain", String());
  // 本机设置状态在主控掉线时也继续返回。
  boardIoTileAjax(data);
  if (!status.onStepFound && brake.available()) axisTileAjax(0, data);

  if (status.onStepFound)
  {
    #if DISPLAY_WEATHER == ON
      ambientTileAjax(data);
    #endif
    statusTileAjax(data);
    int numAxes = 2;
    if (status.getVersionMajor() >= 10) numAxes = 9;
    for (int axis = 0; axis < numAxes; axis++) axisTileAjax(axis, data);
    #if DISPLAY_SERVO_MONITOR == ON
      servoTileAjax(data);
    #endif
    #if DISPLAY_STALLGUARD_MONITOR == ON
      stallGuardTileAjax(data);
    #endif
  }

  www.sendContentAndClear(data);
  www.sendContent("");

  state.lastControllerPageLoadTime = millis();
}

void processIndexGet()
{
  if (www.args() == 0) return;
  String ssa = www.arg("advanced");
  if (ssa.equals("enable"))
  {
    onStep.commandBool(":SXAC,0#");
  } else
  if (ssa.equals("disable"))
  {
    onStep.commandBool(":SXAC,1#");
  }

  #if DISPLAY_WEATHER == ON
    ambientTileGet();
  #endif
  statusTileGet();
  axisTileGet();
  #if DISPLAY_SERVO_MONITOR == ON
    servoTileGet();
  #endif
  #if DISPLAY_STALLGUARD_MONITOR == ON
    stallGuardTileGet();
  #endif

  state.lastControllerPageLoadTime = millis();
}
