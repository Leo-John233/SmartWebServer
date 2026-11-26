// -----------------------------------------------------------------------------------
// Home/Park tile
#include "HomeParkTile.h"

#include "../KeyValue.h"
#include "../Pages.common.h"
#include "../../extensions/ui/Template.h"

const char *getHomeParkStateStr();

// 显示到小数点后四位，每个整数角秒都能换算回原值
static double homeOffsetDegrees(long arcseconds) {
  return round(arcseconds / 3600.0 * 10000.0) / 10000.0;
}

// create the related webpage tile
void homeParkTile(String &data)
{
  char reply[120] = "";

  // 卡片标记用于响应式布局，不改变设备功能判断
  appendPageFormat(data, html_tile_beg, "22em", "15em", L_HOME_PARK_TITLE);
  data.concat(F("<div class='sws-card-marker' data-card='homepark'></div>"));
  data.concat(F("<div style='float: right; text-align: right;' id='hp_sta' class='c'>"));
  data.concat(getHomeParkStateStr());
  data.concat(F("</div><br /><hr>"));

  // 归位与停车各占一组，常用操作在同一行排列
  data.concat(F("<div class='sws-home-actions'><div><h3>" L_HOME_ACTIONS "</h3><div class='sws-action-pair'>"));
  data.concat(FPSTR(html_homeReturn));
  data.concat(FPSTR(html_homeReset));
  data.concat(F("</div></div><div><h3>" L_PARK_ACTIONS "</h3><div class='sws-action-pair'>"));
  data.concat(F("<div class='sws-park-toggle'>"));
  data.concat(FPSTR(html_park));
  data.concat(FPSTR(html_unpark));
  data.concat(F("</div>"));
  data.concat(FPSTR(html_setpark));
  data.concat(F("</div></div></div>"));
  data.concat(F("<hr>"));

  appendPageFormat(data, html_collapsable_beg, L_HOME_STARTUP);

  data.concat(F("<div class='sws-option-grid'>"));
  www.sendContentAndClear(data);

  // home options when home sense is available
  if (status.getVersionMajor()*100 + status.getVersionMinor() >= 1020) {
    data.concat(F("<div class='sws-option-row'>" L_HOME_AUTO "<br />"));
    data.concat(FPSTR(html_homeAuto));
    data.concat(F("</div>"));
    www.sendContentAndClear(data);

    data.concat(F("</div>"));
    if (onStep.command(":h?#", reply)) {
      status.hasHomeSense = false;
      int hasHomeSense = 0;
      long homeOffsetAxis1 = 0;
      long homeOffsetAxis2 = 0;
      if (sscanf(reply, "%d,%ld,%ld", &hasHomeSense, &homeOffsetAxis1, &homeOffsetAxis2) == 3) {
        status.hasHomeSense = (bool)hasHomeSense;

        if (status.hasHomeSense) {

          data.concat(FPSTR(html_collapsable_end));
          data.concat(F("<div style='margin-top: 0.5em';></div>"));
          www.sendContentAndClear(data);

          appendPageFormat(data, html_collapsable_beg, L_HOME_OFFSET);

          #ifdef HOME_SWITCH_DIRECTION_CONTROL
            data.concat(F(L_HOME_REV "<br />"));
            data.concat(html_homeReverse);
          #endif

          appendPageFormat(data, html_form_begin, "mount.htm");

          // 表单标明度单位，旧页面提交的角秒值仍按原单位处理
          data.concat(F("<input type='hidden' name='hcUnit' value='deg'><div class='sws-option-grid'>"));
          const double range1 = homeOffsetDegrees(HOME_OFFSET_RANGE_AXIS1);
          const double range2 = homeOffsetDegrees(HOME_OFFSET_RANGE_AXIS2);
          appendPageFormat(data, html_homeOffsetField, L_HOME_AXIS1, range1, 1, homeOffsetDegrees(homeOffsetAxis1), range1, range1);
          appendPageFormat(data, html_homeOffsetField, L_HOME_AXIS2, range2, 2, homeOffsetDegrees(homeOffsetAxis2), range2, range2);
          data.concat(F("</div><div class='sws-actions'><button type='submit'>" L_SAVE_SETTINGS "</button></div>"));
          data.concat(FPSTR(html_form_end));
          www.sendContentAndClear(data);
        }
      }
    }
  }

  if (status.getVersionMajor()*100 + status.getVersionMinor() < 1020) data.concat(F("</div>"));
  data.concat(FPSTR(html_collapsable_end));

  data.concat(FPSTR(html_tile_end));
  www.sendContentAndClear(data);
}

// use Ajax key/value pairs to pass related data to the web client in the background
void homeParkTileAjax(String &data)
{
  data.concat(keyValueString("hp_sta", getHomeParkStateStr()));

  if (status.atHome || status.parked) {
    data.concat(keyValueBoolEnabled("park", false));
    data.concat(keyValueBoolEnabled("unpark", true));
  } else {
    data.concat(keyValueBoolEnabled("park", !(status.parkFail || status.parking)));
    data.concat(keyValueBoolEnabled("unpark", false));
  }

  data.concat(keyValueToggleBoolSelected("auto_on", "auto_off", status.autoHome));
    
  if (data.length() >= 768) { www.sendContentAndClear(data); }
}

// 先校验完整数值，再按主控协议舍入到最近的整数角秒
static void setHomeOffset(int axis, const String &value, long range, bool degrees) {
  if (!value.length()) return;
  const char *start = value.c_str();
  char *end;
  double offset = strtod(start, &end);
  if (end == start || *end) return;
  const double limit = degrees ? homeOffsetDegrees(range) : range;
  if (!(offset >= -limit && offset <= limit)) return;
  long arcseconds = lround(degrees ? offset * 3600.0 : offset);

  char command[32];
  snprintf(command, sizeof(command), ":hC%d,%ld#", axis, arcseconds);
  onStep.commandBlind(command);
}

// pass related data back to OnStep
void homeParkTileGet()
{
  String v;

  v = www.arg("pk");
  if (!v.equals(EmptyStr))
  {
    if (v.equals("p")) onStep.commandBool(":hP#"); // park
    if (v.equals("u")) onStep.commandBool(":hR#"); // un-park
    if (v.equals("s")) onStep.commandBool(":hQ#"); // set-park
  }

  v = www.arg("qb");
  if (!v.equals(EmptyStr))
  {
    if (v.equals("hf")) onStep.commandBlind(":hF#"); // home, reset
    if (v.equals("hc")) onStep.commandBlind(":hC#"); // home, find
  }

  v = www.arg("dr");
  if (!v.equals(EmptyStr))
  {
    if (v.equals("qr")) onStep.commandBlind(":hF#"); // home, reset
    if (v.equals("qh")) onStep.commandBlind(":hC#"); // home, find
    if (v.equals("pk")) onStep.commandBool(":hP#"); // park
    if (v.equals("pu")) onStep.commandBool(":hR#"); // un-park
  }

  v = www.arg("ha");
  if (!v.equals(EmptyStr))
  {
    if (v.equals("0")) onStep.commandBlind(":hA0#"); // turn auto home off
    if (v.equals("1")) onStep.commandBlind(":hA1#"); // turn auto home on
  }

  // home options when home sense is available
  if (status.hasHomeSense) {
    const bool degrees = www.arg("hcUnit").equals("deg");
    setHomeOffset(1, www.arg("hc1"), HOME_OFFSET_RANGE_AXIS1, degrees);
    setHomeOffset(2, www.arg("hc2"), HOME_OFFSET_RANGE_AXIS2, degrees);

    #ifdef HOME_SWITCH_DIRECTION_CONTROL
      v = www.arg("hr");
      if (!v.equals(EmptyStr))
      {
        if (v.equals("1")) onStep.commandBlind(":hC1,R#");
        if (v.equals("2")) onStep.commandBlind(":hC2,R#");
      }
    #endif
  }

}

const char *getHomeParkStateStr()
{
  static char hsta[32];
  if (status.parking) sstrcpyex(hsta, L_PARKING, 32); else
  if (status.homing) sstrcpyex(hsta, L_HOMING, 32); else
  if (status.parkFail) sstrcpyex(hsta, L_PARK_FAILED, 32); else
  if (status.parked) sstrcpyex(hsta, L_PARKED, 32); else
  if (status.atHome) sstrcpyex(hsta, L_AT_HOME, 32); else sstrcpyex(hsta, L_INACTIVE, 32);
  return hsta;
}
