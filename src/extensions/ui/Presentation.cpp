#include "../../pages/Page.h"
#include "Appearance.h"
#include "../../pages/Pages.common.h"
#include "../../lib/tasks/OnTask.h"

bool pageClientConnected() {
  #if OPERATIONAL_MODE == WIFI
    #if defined(ESP8266)
      return !www.responseAborted() && www.client().connected();
    #else
      return www.client().connected();
    #endif
  #else
    return true;
  #endif
}

// 内联模板共用 1 KB 缓冲，连接中止后立即退出
class PageResourceWriter {
  public:
    PageResourceWriter() { data_.reserve(1024); }
    void append(const char *content, size_t length) {
      char part[257];
      for (size_t offset = 0; offset < length;) {
        if (!connected()) { data_ = ""; return; }
        const size_t count = min(size_t(256), min(length - offset, size_t(1024) - data_.length()));
        memcpy_P(part, content + offset, count);
        part[count] = 0;
        data_ += part;
        offset += count;
        if (data_.length() == 1024) finish();
      }
    }
    void finish() {
      if (!data_.length()) return; // 空分块会结束响应，不能发送空缓冲
      if (!connected()) { data_ = ""; return; }
      www.sendContentAndClear(data_);
      if (connected()) { Y; }
    }
  private:
    bool connected() const {
      return pageClientConnected();
    }
    String data_;
};

static const char styleStart[] PROGMEM = "<style>";
static const char styleEnd[] PROGMEM = "</style>";
static const char scriptStart[] PROGMEM = "<script" SWS_TRACK_MESSAGES ">";
static const char scriptEnd[] PROGMEM = "</script>";

void sendPageResource(const char *content, size_t length) {
  PageResourceWriter writer;
  writer.append(content, length);
  writer.finish();
}

static void appendPageAppearance(PageResourceWriter &writer) {
  // 首屏只发送完整样式和极简导航停止拦截
  const String page = www.uri();
  const bool mount = page == "/mount.htm";
  const bool controller = page == "/" || page == "/index.htm";
  if (page == "/net.htm") writer.append(html_network_css, sizeof(html_network_css) - 1);
  writer.append(styleStart, sizeof(styleStart) - 1);
  writer.append(html_shared_styles, sizeof(html_shared_styles) - 1);
  writer.append(styleEnd, sizeof(styleEnd) - 1);
  if (page == "/focuser.htm" || page == "/rotator.htm") writer.append(html_accessory_styles, sizeof(html_accessory_styles) - 1);
  if (page == "/enc.htm") writer.append(html_encoder_styles, sizeof(html_encoder_styles) - 1);
  if (page == "/auxiliary.htm") writer.append(html_auxiliary_styles, sizeof(html_auxiliary_styles) - 1);
  if (mount) writer.append(html_mount_detail_styles, sizeof(html_mount_detail_styles) - 1);
  if (mount) writer.append(html_editor_styles, sizeof(html_editor_styles) - 1);
  if (controller) writer.append(html_board_io_styles, sizeof(html_board_io_styles) - 1);
  writer.append(html_page_navigation, sizeof(html_page_navigation) - 1);
}

void pageScripts() {
  PageResourceWriter writer;
  const String page = www.uri();
  writer.append(scriptStart, sizeof(scriptStart) - 1);
  writer.append(html_page_controls, sizeof(html_page_controls) - 1);
  writer.append(scriptEnd, sizeof(scriptEnd) - 1);
  if (page == "/mount.htm") writer.append(html_settings_editors, sizeof(html_settings_editors) - 1);
  if (page == "/" || page == "/index.htm") writer.append(html_board_io_script, sizeof(html_board_io_script) - 1);
  writer.finish();
}

void pageHead(bool preventSelection) {
  PageResourceWriter writer;
  writer.append(html_head_begin, sizeof(html_head_begin) - 1);
  writer.append(html_main_css_begin, sizeof(html_main_css_begin) - 1);
  writer.append(html_main_css_core, sizeof(html_main_css_core) - 1);
  writer.append(html_main_css_control, sizeof(html_main_css_control) - 1);
  writer.append(html_main_css_buttons, sizeof(html_main_css_buttons) - 1);
  writer.append(html_main_css_collapse, sizeof(html_main_css_collapse) - 1);
  if (preventSelection) writer.append(html_main_css_no_select, sizeof(html_main_css_no_select) - 1);
  writer.append(html_main_css_end, sizeof(html_main_css_end) - 1);
  appendPageAppearance(writer);
  writer.append(html_head_end, sizeof(html_head_end) - 1);
  writer.finish();
}
