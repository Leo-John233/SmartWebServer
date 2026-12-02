// -----------------------------------------------------------------------------------
// Limits and Backlash tile
#include "LimitsTile.h"

#include "../KeyValue.h"
#include "../Pages.common.h"
#include "../../extensions/ui/Template.h"
#include "../../extensions/ui/Presentation.h"
#include <cmath>
#include <stdlib.h>

namespace {
const char syncLimitArgs[][10] = {"syncPolar", "syncAxis1", "syncAxis2"};
const int syncLimitMin[] = {60, 0, 0};
const int syncLimitMax[] = {90, 30, 30};

bool parseSyncLimit(int index, const char *text, double &value) {
  if (!*text || strspn(text, "+-0123456789.eE") != strlen(text)) return false;
  char *end;
  value = strtod(text, &end);
  return *end == 0 && std::isfinite(value) &&
         value >= syncLimitMin[index] && value <= syncLimitMax[index];
}

bool readSyncLimit(int index, char *reply, double &value) {
  char command[] = ":GXEH#";
  command[4] += index;
  return onStep.command(command, reply) && parseSyncLimit(index, reply, value);
}
}

// create the related webpage tile
void limitsTile(String &data)
{
  char reply[120] = "";

  data.concat(F("<div class='b1 sws-limits sws-editor'><header class='sws-editor-heading'><h2>" L_LIMITS_SETTINGS "</h2><button class='sws-secondary sws-edit-button' type='button' data-edit-form='sws-limits-form'>" SWS_EDIT_ICON L_EDIT_LIMITS "</button></header>"));
  // get backlash and limits
  if (!pageClientConnected()) return;
  if (!onStep.command(":%BR#", reply)) strcpy(reply, "0");
  int backlashAxis1 = (int)strtol(&reply[0], NULL, 10);

  if (!pageClientConnected()) return;
  if (!onStep.command(":%BD#", reply)) strcpy(reply, "0");
  int backlashAxis2 = (int)strtol(&reply[0], NULL, 10);

  if (!pageClientConnected()) return;
  if (!onStep.command(":Gh#", reply)) strcpy(reply, "0");
  int minAlt = (int)strtol(&reply[0], NULL, 10);

  if (!pageClientConnected()) return;
  if (!onStep.command(":Go#", reply)) strcpy(reply, "0");
  int maxAlt = (int)strtol(&reply[0], NULL, 10);

  if (!pageClientConnected()) return;
  if (!onStep.command(":GXE9#", reply)) strcpy(reply, "0");
  int degPastMerE = (int)strtol(&reply[0], NULL, 10);
  degPastMerE = round((degPastMerE * 15.0) / 60.0);

  if (!pageClientConnected()) return;
  if (!onStep.command(":GXEA#", reply)) strcpy(reply, "0");
  int degPastMerW = (int)strtol(&reply[0], NULL, 10);
  degPastMerW = round((degPastMerW * 15.0) / 60.0);

  data.concat(F("<form id='sws-limits-form' class='sws-settings-editor sws-limits-form' method='get' action='/mount.htm'>"));
  // Overhead and Horizon Limits
  appendPageFormat(data, html_configMaxAlt, maxAlt);
  appendPageFormat(data, html_configMinAlt, minAlt);

  // Meridian Limits
  if (status.mountType == MT_GEM)
  {
    appendPageFormat(data, html_configPastMerE, degPastMerE);

    appendPageFormat(data, html_configPastMerW, degPastMerW);
  }
  else
    data.concat(F("<br />\n"));

  if (status.hasSyncLimits()) {
    data.concat(F("<details class='sws-backlash-editor'><summary>" L_SYNC_LIMITS_TITLE "</summary>"));
    www.sendContentAndClear(data);
    for (int i = 0; i < 3; ++i) {
      if (!pageClientConnected()) return;
      data.concat(F("<label class='sws-number-field'><span>"));
      if (i == 0) data.concat(F(L_SYNC_LIMIT_POLAR));
      else if (i == 1) data.concat(F(L_SYNC_LIMIT_AXIS1));
      else data.concat(F(L_SYNC_LIMIT_AXIS2));
      data.concat(F("</span>"));
      double value;
      if (readSyncLimit(i, reply, value)) {
        // Retain the controller's decimal precision when saving other fields.
        const char *number = reply + (reply[0] == '+');
        appendPageFormat(data, html_syncLimitInput, syncLimitArgs[i], syncLimitMin[i], syncLimitMax[i], number);
      } else {
        data.concat(F("<input type='number' disabled>"));
      }
      data.concat(F("</label>"));
    }
    data.concat(F("<p class='sws-help'>" L_SYNC_LIMIT_POLAR_OFF " / " L_SYNC_LIMIT_OFFSET_OFF "</p></details>"));
    www.sendContentAndClear(data);
  }

  data.concat(F("<details class='sws-backlash-editor'><summary>" L_BACKLASH "</summary>"));
  appendPageFormat(data, html_configBlAxis1, backlashAxis1);
  appendPageFormat(data, html_configBlAxis2, backlashAxis2);
  data.concat(F("</details><div class='sws-editor-footer'><button type='reset' class='sws-secondary'>" L_UI_CANCEL "</button><button type='submit'>" L_SAVE_SETTINGS "</button></div></form></div>"));
  www.sendContentAndClear(data);
}

// use Ajax key/value pairs to pass related data to the web client in the background
void limitsTileAjax(String &data)
{
  UNUSED(data);
}

// pass related data back to OnStep
extern void limitsTileGet()
{
  String v;
  char temp[80];

  if (status.hasSyncLimits()) {
    for (int i = 0; i < 3; ++i) {
      v = www.arg(syncLimitArgs[i]);
      double value, current;
      if (v.length() > sizeof(temp) - sizeof(":SXEH,#") || !parseSyncLimit(i, v.c_str(), value)) continue;
      char reply[120];
      if (!readSyncLimit(i, reply, current) || value == current) continue;
      snprintf(temp, sizeof(temp), ":SXE%c,%s#", 'H' + i, v.c_str());
      onStep.commandBool(temp);
    }
  }

  // Overhead limit
  v = www.arg("ol");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= 60 && v.toInt() <= 90)
    {
      snprintf(temp, sizeof(temp), ":So%d#", (int16_t)v.toInt());
      onStep.commandBool(temp);
    }
  }

  // Horizon limit
  v = www.arg("hl");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= -30 && v.toInt() <= 30)
    {
      snprintf(temp, sizeof(temp), ":Sh%d#", (int16_t)v.toInt());
      onStep.commandBool(temp);
    }
  }

  // Meridian limit E
  v = www.arg("el");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= -270 && v.toInt() <= 270)
    {
      snprintf(temp, sizeof(temp), ":SXE9,%d#", (int16_t)round((v.toInt() * 60.0) / 15.0));
      onStep.commandBool(temp);
    }
  }

  // Meridian limit W
  v = www.arg("wl");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= -270 && v.toInt() <= 270)
    {
      snprintf(temp, sizeof(temp), ":SXEA,%d#", (int16_t)round((v.toInt() * 60.0) / 15.0));
      onStep.commandBool(temp);
    }
  }

  // Backlash
  v = www.arg("b1");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= 0 && v.toInt() <= 3600)
    {
      snprintf(temp, sizeof(temp), ":$BR%d#", (int16_t)v.toInt());
      onStep.commandBool(temp);
    }
  }

  v = www.arg("b2");
  if (!v.equals(EmptyStr))
  {
    if (v.toInt() >= 0 && v.toInt() <= 3600)
    {
      snprintf(temp, sizeof(temp), ":$BD%d#", (int16_t)v.toInt());
      onStep.commandBool(temp);
    }
  }
}
