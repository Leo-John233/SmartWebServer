#include "../../pages/Page.h"
#include "Appearance.h"
#include "../../pages/Pages.common.h"
#include "../../lib/tasks/OnTask.h"

#if OPERATIONAL_MODE == WIFI
static char cssVersion[9];
static char jsVersion[9];

// 启动时按字读取对齐的 Flash 正文并计算 MurmurHash1
static void assetVersion(const char *data, size_t size, char (&version)[9]) {
  constexpr uint32_t multiplier = 0xc6a4a793u;
  uint32_t hash = uint32_t(size) * multiplier;
  while (size >= 4) {
    hash += pgm_read_dword(data);
    hash *= multiplier;
    hash ^= hash >> 16;
    data += 4;
    size -= 4;
  }
  if (size) {
    for (size_t i = 0; i < size; ++i) hash += uint32_t(pgm_read_byte(data + i)) << (8 * i);
    hash *= multiplier;
    hash ^= hash >> 16;
  }
  hash *= multiplier;
  hash ^= hash >> 10;
  hash *= multiplier;
  hash ^= hash >> 17;
  snprintf_P(version, sizeof(version), PSTR("%08lx"), static_cast<unsigned long>(hash));
}

static void sendAsset(const String &type, const char *version, const char *data, size_t size) {
  www.sendHeader(F("Cache-Control"), www.arg(F("v")) == version ? F("public, max-age=31536000, immutable") : F("no-cache"));
  // SDK 响应头已包含 Connection: close
  www.setContentLength(size);
  www.send(200, type, String());
  while (size && pageClientConnected()) {
    const size_t chunk = min(size, size_t(1024));
    www.sendContent_P(data, chunk);
    if (!pageClientConnected()) return;
    data += chunk;
    size -= chunk;
    if (size) { Y; }
  }
}

void registerPageResources() {
  assetVersion(html_shared_styles, sizeof(html_shared_styles) - 1, cssVersion);
  assetVersion(html_page_controls, sizeof(html_page_controls) - 1, jsVersion);
  www.on(String(F("/sws.css")), HTTP_GET, [] {
    sendAsset(F("text/css; charset=utf-8"), cssVersion, html_shared_styles, sizeof(html_shared_styles) - 1);
  });
  www.on(String(F("/sws.js")), HTTP_GET, [] {
    sendAsset(F("application/javascript; charset=utf-8"), jsVersion, html_page_controls, sizeof(html_page_controls) - 1);
  });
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
    void append(const char *content, size_t length, bool inFlash = true) {
      char part[257];
      for (size_t offset = 0; offset < length;) {
        if (!connected()) { data_ = ""; return; }
        const size_t count = min(size_t(256), min(length - offset, size_t(1024) - data_.length()));
        if (inFlash) memcpy_P(part, content + offset, count);
        else memcpy(part, content + offset, count);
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

#if OPERATIONAL_MODE == WIFI
static const char cssLinkStart[] PROGMEM = "<link rel='stylesheet' href='/sws.css?v=";
static const char cssLinkEnd[] PROGMEM = "'>";
static const char jsLinkStart[] PROGMEM = "<script src='/sws.js?v=";
static const char jsLinkEnd[] PROGMEM = "'" SWS_TRACK_MESSAGES "></script>";
#else
static const char styleStart[] PROGMEM = "<style>";
static const char styleEnd[] PROGMEM = "</style>";
static const char scriptStart[] PROGMEM = "<script" SWS_TRACK_MESSAGES ">";
static const char scriptEnd[] PROGMEM = "</script>";
#endif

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
    writer.append(cssLinkStart, sizeof(cssLinkStart) - 1);
    writer.append(cssVersion, sizeof(cssVersion) - 1, false);
    writer.append(cssLinkEnd, sizeof(cssLinkEnd) - 1);
  #else
    writer.append(styleStart, sizeof(styleStart) - 1);
    writer.append(html_shared_styles, sizeof(html_shared_styles) - 1);
    writer.append(styleEnd, sizeof(styleEnd) - 1);
  #endif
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
    writer.append(jsLinkStart, sizeof(jsLinkStart) - 1);
    writer.append(jsVersion, sizeof(jsVersion) - 1, false);
    writer.append(jsLinkEnd, sizeof(jsLinkEnd) - 1);
  #else
    writer.append(scriptStart, sizeof(scriptStart) - 1);
    writer.append(html_page_controls, sizeof(html_page_controls) - 1);
    writer.append(scriptEnd, sizeof(scriptEnd) - 1);
  #endif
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
