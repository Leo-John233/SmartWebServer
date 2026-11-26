// 控件按用途分组，保留原有参数名称和中文语言资源
// -----------------------------------------------------------------------------------
// Home/Park tile
#pragma once

#include "../htmlHeaders.h"
#include "../htmlMessages.h"
#include "../htmlScripts.h"

extern void homeParkTile(String &data);
extern void homeParkTileAjax(String &data);
extern void homeParkTileGet();

// Homing
const char html_homeReturn[] PROGMEM =
"<button onpointerdown=\"g('qh')\" type='button'>" L_RETURN_HOME "</button>";
const char html_homeReset[] PROGMEM =
"<button class='sws-secondary'" SWS_CONFIRM_ATTRIBUTE " onpointerdown=\"if (confirm(this.dataset.confirm)) g('qr')\" type='button'>" L_RESET_HOME "</button>";

// Parking
const char html_unpark[] PROGMEM =
"<button hidden id='unpark' onpointerdown=\"s('pk','u')\" type='button' disabled>" L_UNPARK "</button>";
const char html_park[] PROGMEM =
"<button id='park' onpointerdown=\"s('pk','p')\" type='button' disabled>" L_PARK "</button>";
const char html_setpark[] PROGMEM =
"<button class='sws-secondary' title='" L_SET_PARK_CURRENT_COORDS "' id='setpark' onpointerdown=\"s('pk','s')\" type='button'>" L_SET_PARK "</button><br />";

// Home automatically
const char html_homeAuto[] PROGMEM = 
"<button id='auto_on' class='btns_right' onpointerdown=\"s('ha','1')\" type='button'>" L_ON "</button>"
"<button id='auto_off' class='btns_left' onpointerdown=\"s('ha','0')\" type='button'>" L_OFF "</button><br />\n";

// 两轴共用偏移输入模板，范围和读数均按度显示
const char html_homeOffsetField[] PROGMEM =
  "<label class='sws-option-row'><strong>%s</strong> <small>(&plusmn;%.8g&deg;)</small>"
  "<input type='number' name='hc%d' value='%.8g' min='-%.8g' max='%.8g' step='any' required style='display:block;width:100%;box-sizing:border-box;margin:0.5em 0 0'></label>";

#ifdef HOME_SWITCH_DIRECTION_CONTROL
  const char html_homeReverse[] PROGMEM =
    "<button id='hrev1'" SWS_CONFIRM_ATTRIBUTE " onpointerdown=\"if (confirm(this.dataset.confirm)) s('hr','1')\" type='button'>Axis1 Reverse</button>"
    "<button id='hrev2'" SWS_CONFIRM_ATTRIBUTE " onpointerdown=\"if (confirm(this.dataset.confirm)) s('hr','2')\" type='button'>Axis2 Reverse</button><br />";
#endif
