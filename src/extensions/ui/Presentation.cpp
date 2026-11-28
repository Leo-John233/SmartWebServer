#include "../../pages/Page.h"
#include "Appearance.h"
#include "../../pages/Pages.common.h"
#include "../../lib/tasks/OnTask.h"

#if OPERATIONAL_MODE == WIFI
  #include "Assets.generated.h"

static const char cssLink[] PROGMEM = "<link rel='stylesheet' href='" SWS_CSS_URL "'>";
static const char jsLink[] PROGMEM = "<script src='" SWS_JS_URL "'" SWS_TRACK_MESSAGES "></script>";

static bool acceptsGzip() {
  const String encodings = www.header(F("Accept-Encoding"));
  for (unsigned start = 0; start < encodings.length();) {
    int end = encodings.indexOf(',', start);
    if (end < 0) end = encodings.length();
    String coding = encodings.substring(start, end);
    const int separator = coding.indexOf(';');
    String name = separator < 0 ? coding : coding.substring(0, separator);
    name.trim();
    if (name.equalsIgnoreCase(F("gzip"))) {
      if (separator < 0) return true;
      String quality = coding.substring(separator + 1);
      quality.trim();
      return quality.startsWith(F("q=")) && quality.substring(2).toFloat() > 0;
    }
    start = end + 1;
  }
  return false;
}

static void sendGzip(const String &type, const String &version, const uint8_t *data, size_t size) {
  www.sendHeader(F("Vary"), F("Accept-Encoding"));
  if (!acceptsGzip()) {
    www.send(406, String(F("text/plain")), F("gzip required"));
    return;
  }
  www.sendHeader(F("Content-Encoding"), F("gzip"));
  www.sendHeader(F("Cache-Control"), www.arg(F("v")) == version ? F("public, max-age=31536000, immutable") : F("no-cache"));
  www.setContentLength(size);
  www.send(200, type, String());
  if (pageClientConnected()) www.sendContent_P(reinterpret_cast<PGM_P>(data), size);
}

void registerPageResources() {
  const String encoding(F("Accept-Encoding"));
  const char *headers[] = {encoding.c_str()};
  www.collectHeaders(headers, 1);
  www.on(String(F("/sws.css")), HTTP_GET, [] { sendGzip(F("text/css"), F(SWS_CSS_HASH), swsCSSGzip, sizeof(swsCSSGzip)); });
  www.on(String(F("/sws.js")), HTTP_GET, [] { sendGzip(F("application/javascript"), F(SWS_JS_HASH), swsJSGzip, sizeof(swsJSGzip)); });
}
#endif

bool pageClientConnected() {
  #if OPERATIONAL_MODE == WIFI && defined(ESP8266)
    return !www.responseAborted() && www.client().connected();
  #elif OPERATIONAL_MODE == WIFI
    return www.client().connected();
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
  #if OPERATIONAL_MODE == WIFI
    if (acceptsGzip()) {
      writer.append(swsAssetPalette, sizeof(swsAssetPalette) - 1);
      writer.append(cssLink, sizeof(cssLink) - 1);
    } else
  #endif
      writer.append(html_shared_styles, sizeof(html_shared_styles) - 1);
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
  #if OPERATIONAL_MODE == WIFI
    if (acceptsGzip()) writer.append(jsLink, sizeof(jsLink) - 1);
    else
  #endif
      writer.append(html_page_controls, sizeof(html_page_controls) - 1);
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
