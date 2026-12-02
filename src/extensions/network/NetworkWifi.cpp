#include "NetworkWifi.h"

#if OPERATIONAL_MODE == WIFI
#include "../../lib/wifi/WifiManager.h"
#include "StationConnection.h"
#include "StationIdentity.h"
#include "StationReconnect.h"

extern bool loginRequired;

namespace {
bool scanning = false, scanAddedSta = false, connecting = false, failed = false;
bool networkAdopted = false, backgroundConnecting = false, wasConnected = false;
bool authenticationRejected = false;
bool rescueApActive = false, recentApConfiguration = false;
bool apRestorePending = false;
#ifdef ESP32
bool stationDisconnectPending = false;
#endif
uint32_t apConfigurationAt = 0, apRestoreAt = 0, staOnlineSince = 0;
int lastStationStatus = 0;
uint8_t pending = 0; // 1 表示连接路由器，2 表示设置热点，先返回网页响应再切换网络
unsigned long scheduledAt = 0, scanStarted = 0;
swsWifi::StationConnection stationConnection;
swsWifi::StationReconnect stationReconnect;
// 上游将路由器参数和密码独立保存，提交时一起暂存并在应用时更新
WifiSettings proposed;
StationSettings proposedStation;
StationPassword proposedPassword;
bool stationCandidate = false;
String notice;
const char *noticeTarget = "sta";

// 待验证参数只供当前连接使用，其他设置写入时仍看到原来的已保存凭据
StationSettings &connectionStation() { return stationCandidate ? proposedStation : *wifiManager.sta; }
StationPassword &connectionPassword() { return stationCandidate ? proposedPassword : *wifiManager.staPwd; }

// 转义网络名称中的引号和控制字符，保证扫描结果始终是合法 JSON
String quote(const String &value) {
  String out = "\"";
  for (unsigned int i = 0; i < value.length(); i++) {
    unsigned char c = value[i];
    if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
    else if (c < 32) { char escaped[7]; snprintf(escaped, sizeof(escaped), "\\u%04x", c); out += escaped; }
    else out += (char)c;
  }
  return out + '"';
}
void disableStationSleep() {
  #if defined(ESP8266) && !defined(WIFI_MANAGER_ALLOW_SLEEP)
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
  #elif defined(ESP32) && !defined(WIFI_MANAGER_ALLOW_SLEEP)
    WiFi.setSleep(false);
  #endif
}
void reply(int code, const String &body) {
  www.sendHeader("Connection", "close");
  www.sendHeader("Cache-Control", "no-store");
  www.send(code, "application/json; charset=utf-8", body);
}
void error(int code, const String &message) { reply(code, "{\"error\":" + quote(message) + "}"); }
bool apActive() { return (WiFi.getMode() & WIFI_AP) != 0; }
bool stationLinked();
// SDK 上电连接或掉线恢复时也可能正在关联，扫描不能打断这段过程
bool stationAssociating() {
  #ifdef ESP8266
    return (WiFi.getMode() & WIFI_STA) && wifi_station_get_connect_status() == STATION_CONNECTING;
  #elif defined(ESP32)
    // ESP32 在已关联但仍等待 DHCP 时尚未报告 WL_CONNECTED。
    return (WiFi.getMode() & WIFI_STA) && (WiFi.getStatusBits() & STA_CONNECTED_BIT) && !stationLinked();
  #else
    return false;
  #endif
}
String ipText(const uint8_t *ip) { return IPAddress(ip).toString(); }
uint32_t ipNumber(const uint8_t *ip) {
  return ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | ip[3];
}
bool stationLinked() {
  // 停搜后，忽略驱动尚未更新的旧连接状态，直到明确开始新的连接。
  if (networkAdopted && !wasConnected && !stationReconnect.active() && !connecting) return false;
  if (!(WiFi.getMode() & WIFI_STA) || WiFi.status() != WL_CONNECTED) return false;
  IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
  return ipNumber(&ip[0]) && ipNumber(&mask[0]);
}
// 比较两个网段是否重叠，避免热点和路由器使用同一地址范围
bool overlap(const uint8_t *a, const uint8_t *am, const uint8_t *b, const uint8_t *bm) {
  uint32_t mask = ipNumber(am) & ipNumber(bm);
  return (ipNumber(a) & mask) == (ipNumber(b) & mask);
}
bool parseIp(const String &s, uint8_t *out) {
  unsigned int index = 0;
  for (int octet = 0; octet < 4; octet++) {
    int number = 0, digits = 0;
    while (index < s.length() && s[index] >= '0' && s[index] <= '9') {
      number = number * 10 + s[index++] - '0';
      if (++digits > 3 || number > 255) return false;
    }
    if (!digits) return false;
    out[octet] = number;
    if (octet < 3 && (index >= s.length() || s[index++] != '.')) return false;
  }
  return index == s.length();
}
// 同时检查地址格式、连续子网掩码和网关所属网段
bool addresses(uint8_t *ip, uint8_t *gw, uint8_t *sn) {
  if (!parseIp(www.arg("ip"), ip) || !parseIp(www.arg("gw"), gw) || !parseIp(www.arg("sn"), sn)) return false;
  uint32_t mask = ipNumber(sn), host = ipNumber(ip) & ~mask;
  uint32_t inverse = ~mask;
  return mask && inverse >= 3 && !(inverse & (inverse + 1)) && host && host != inverse &&
    ip[0] > 0 && ip[0] < 224 && ip[0] != 127 && gw[0] > 0 && gw[0] < 224 &&
    (ipNumber(ip) & mask) == (ipNumber(gw) & mask);
}
bool startAp() {
  AccessPointSettings &a = wifiManager.settings.ap;
  if (!WiFi.softAP(a.ssid, a.pwd, a.channel)) return false;
  return WiFi.softAPConfig(IPAddress(a.ip), IPAddress(a.gw), IPAddress(a.sn));
}
bool ensureAp() {
  if (apActive()) return true;
  const bool ready = startAp();
  // softAPConfig 失败时 AP 模式位仍可能保持开启，清除它以便之后重试。
  if (!ready) WiFi.enableAP(false);
  if (!wifiManager.settings.accessPointEnabled) {
    rescueApActive = apActive();
  }
  return ready;
}
bool configuringAp() {
  return recentApConfiguration && apActive() && WiFi.softAPgetStationNum() > 0;
}
bool ensureQuietAp() {
  if (!apActive() && !wifiManager.settings.accessPointEnabled && !wifiManager.settings.stationApFallback) {
    apRestorePending = false;
    return false;
  }
  const bool ready = ensureAp();
  apRestorePending = !ready;
  apRestoreAt = millis() + 5000;
  return ready;
}
void endScan() {
  WiFi.scanDelete();
  scanning = false;
  if (scanAddedSta) WiFi.enableSTA(false);
  scanAddedSta = false;
  wifiManager.networkBusy = false;
}
// 清除 SDK 自动重连及正在进行的关联，不改变保存的网络参数。
bool quietStationSearch() {
  WiFi.setAutoReconnect(false);
  WiFi.disconnect();
  stationReconnect.failed();
  connecting = backgroundConnecting = false;
  #ifdef ESP32
    stationDisconnectPending = false;
  #endif
  wifiManager.networkBusy = false;
  stationCandidate = false;
  wasConnected = false;
  staOnlineSince = 0;
  const bool apReady = ensureQuietAp();
  WiFi.enableSTA(false);
  return apReady;
}
// 只在有效的手动操作即将执行时让出后台连接，错误输入不影响正在连接的网络。
void interruptBackgroundConnection() {
  // 若网络刚恢复，先让 HTTP 响应发出，换网由延迟应用阶段断开。
  if (stationLinked()) return;
  if (backgroundConnecting || (stationReconnect.active() && !wasConnected)) quietStationSearch();
}
// 应用地址和凭据，由 SDK 维护本次连接。
bool beginStation() {
  StationSettings &s = connectionStation();
  IPAddress zero((uint32_t)0);
  const bool configured = s.dhcpEnabled ? WiFi.config(zero, zero, zero) :
    WiFi.config(IPAddress(s.ip), IPAddress(s.gw), IPAddress(s.sn), IPAddress(s.gw));
  if (!configured) return false;
  swsWifi::applyStationHostname();
  WiFi.begin(s.ssid, connectionPassword().password);
  WiFi.setAutoReconnect(true);
  return true;
}
// 发起连接后立即返回，由主循环判断成功或超时
bool configureStation() {
  authenticationRejected = wasConnected = false;
  staOnlineSince = 0;
  lastStationStatus = 0;
  if (!WiFi.enableSTA(true)) return false;
  disableStationSleep();
  #ifdef ESP32
    // 断开是异步的；旧关联尚未释放时先等待状态位清除再调用 begin。
    stationDisconnectPending = !backgroundConnecting &&
      (WiFi.status() == WL_CONNECTED || (WiFi.getStatusBits() & STA_CONNECTED_BIT));
    if (!backgroundConnecting) WiFi.setAutoReconnect(false);
  #endif
  if (!backgroundConnecting) WiFi.disconnect();
  #ifdef ESP32
    if (!stationDisconnectPending && !beginStation()) return false;
  #else
    if (!beginStation()) return false;
  #endif
  stationConnection.begin(millis());
  connecting = true;
  wifiManager.networkBusy = true;
  failed = false;
  notice = L_UI_CONNECTING_NOTE;
  noticeTarget = "sta";
  return true;
}
void connectionFailed(const String &reason) {
  const bool apWanted = apActive() || wifiManager.settings.accessPointEnabled || wifiManager.settings.stationApFallback;
  const bool apReady = quietStationSearch();
  failed = true;
  notice = authenticationRejected ? String(L_UI_WIFI_AUTH_FAILED) : reason;
  if (apWanted) notice += apReady ? L_UI_AP_AVAILABLE : L_UI_AP_FAILED;
  noticeTarget = "sta";
}
// 页面只读取配置和运行状态，不返回任何保存的密码
String configJson() {
  StationSettings &s = connectionStation();
  AccessPointSettings &a = wifiManager.settings.ap;
  String json = "{\"sta\":{\"enabled\":";
  json += (pending == 1 ? proposed.stationEnabled : wifiManager.settings.stationEnabled) ? "true" : "false";
  json += ",\"ssid\":" + quote(s.ssid) + ",\"dhcp\":" + (s.dhcpEnabled ? "true" : "false");
  json += ",\"open\":"; json += connectionPassword().password[0] == 0 ? "true" : "false";
  json += ",\"remembered\":"; json += !stationCandidate && strlen(wifiManager.staPwd->password) >= 8 ? "true" : "false";
  json += ",\"known\":"; json += stationReconnect.known() ? "true" : "false";
  json += ",\"ip\":" + quote(ipText(s.ip)) + ",\"gw\":" + quote(ipText(s.gw)) + ",\"sn\":" + quote(ipText(s.sn)) + "},\"ap\":{\"enabled\":";
  json += wifiManager.settings.accessPointEnabled ? "true" : "false";
  json += ",\"ssid\":" + quote(a.ssid) + ",\"channel\":" + String(a.channel);
  json += ",\"ip\":" + quote(ipText(a.ip)) + ",\"gw\":" + quote(ipText(a.gw)) + ",\"sn\":" + quote(ipText(a.sn)) + "}";
  json += ",\"connected\":"; json += stationLinked() ? "true" : "false";
  json += ",\"connecting\":"; json += (connecting || stationAssociating()) ? "true" : "false";
  json += ",\"uptimeMs\":" + String(millis());
  json += ",\"lastStationStatus\":" + String(lastStationStatus);
  #ifdef ESP8266
    json += ",\"resetReason\":" + quote(ESP.getResetReason());
    // 只读诊断用于区分重启、内存紧张与无线关联失败，不修改无线模式或重启热点
    json += ",\"resetInfo\":" + quote(ESP.getResetInfo());
    json += ",\"freeHeap\":" + String(ESP.getFreeHeap());
    json += ",\"wifiMode\":" + String((int)WiFi.getMode());
    json += F(",\"sleepMode\":");
    json += String((int)WiFi.getSleepMode());
    json += ",\"apClients\":" + String(WiFi.softAPgetStationNum());
  #endif
  json += ",\"background\":"; json += backgroundConnecting ? "true" : "false";
  json += ",\"pending\":"; json += pending ? "true" : "false";
  json += ",\"failed\":"; json += failed ? "true" : "false";
  json += ",\"apActive\":"; json += apActive() ? "true" : "false";
  json += ",\"ssid\":" + quote(WiFi.SSID()) + ",\"ip\":" + quote(WiFi.localIP().toString());
  json += ",\"rssi\":" + String(WiFi.RSSI()) + ",\"apIp\":" + quote(WiFi.softAPIP().toString());
  json += ",\"apSsid\":" + quote(a.ssid) + ",\"messageTarget\":\"" + String(noticeTarget) + "\",\"message\":" + quote(notice) + "}";
  return json;
}
}

// 只有通过热点打开配网页、手动扫描或保存才延长保护期，状态轮询不续期。
void noteWifiConfiguration() {
  if (apActive() && www.client().localIP() == WiFi.softAPIP()) {
    apConfigurationAt = millis();
    recentApConfiguration = true;
  }
}

void handleWifiNetwork() {
  // 沿用网络页面的登录状态，未登录时不能扫描或修改配置
  if (loginRequired) { error(403, L_UI_LOGIN_FIRST); return; }
  String action = www.arg("action");
  if (action == "status") { reply(200, configJson()); return; }
  if (www.method() != HTTP_POST) { error(405, L_UI_POST_REQUIRED); return; }
  const bool scanPoll = action == "scan" && www.arg("start") == "0";
  // 过期轮询不能启动新扫描，也不能打断另一个页面或后台发起的连接
  if (scanPoll && !scanning) { error(409, L_UI_SCAN_FAILED); return; }
  // 切页和旧浏览器的自动扫描只返回提示，不能触发新的无线操作
  if (action == "scan" && !scanPoll) {
    if (www.arg("start") != "1" || www.arg("automatic") == "1") {
      error(409, L_UI_SCAN_MANUAL_ONLY); return;
    }
    noteWifiConfiguration();
    if (connecting || pending || stationAssociating()) { error(409, L_UI_BUSY); return; }
  }
  if (action == "connect" || action == "ap") noteWifiConfiguration();
  if (pending || (connecting && !backgroundConnecting)) { error(409, L_UI_BUSY); return; }

  if (action == "scan") {
    if (!scanning) {
      // 手动扫描接管未完成的自动恢复，扫描结束后不能重新开始后台搜索。
      if (stationReconnect.active() && !stationLinked()) quietStationSearch();
      WiFi.persistent(false);
      scanAddedSta = !(WiFi.getMode() & WIFI_STA);
      WiFi.enableSTA(true); // 保留热点和已有路由器连接，只开启扫描需要的无线接口
      if (scanAddedSta) WiFi.setAutoReconnect(false);
      disableStationSleep();
      wifiManager.networkBusy = true;
      WiFi.scanDelete();
      int result = WiFi.scanNetworks(true, false);
      if (result == -2) { endScan(); error(503, L_UI_SCAN_START_FAILED); return; }
      scanning = true; scanStarted = millis();
    }
    int count = WiFi.scanComplete();
    if (count == -1) { reply(200, "{\"running\":true}"); return; }
    if (count < 0) { endScan(); error(503, L_UI_SCAN_FAILED); return; }
    String json = "{\"running\":false,\"networks\":[";
    // 最多返回 24 条结果，限制密集网络环境下的内存占用
    int limit = count < 24 ? count : 24;
    for (int i = 0; i < limit; i++) {
      if (i) json += ',';
      json += "{\"ssid\":" + quote(WiFi.SSID(i)) + ",\"rssi\":" + String(WiFi.RSSI(i));
      #ifdef ESP8266
        bool open = WiFi.encryptionType(i) == ENC_TYPE_NONE;
      #else
        bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
      #endif
      json += ",\"open\":"; json += open ? "true}" : "false}";
    }
    json += "]}"; endScan(); reply(200, json); return;
  }
  if (scanning) { error(409, L_UI_SCAN_WAIT); return; }
  if (action != "connect" && action != "ap") { error(400, L_UI_UNKNOWN_ACTION); return; }
  proposed = wifiManager.settings;
  proposedStation = *wifiManager.sta;
  proposedPassword = *wifiManager.staPwd;
  bool enabled = www.arg("enabled") == "1";
  String ssid = www.arg("ssid"), password = www.arg("password");
  if (ssid.length() == 0 || ssid.length() > 31 || password.length() > (action == "connect" ? 63U : 31U)) {
    error(400, L_UI_CREDENTIAL_LENGTH); return;
  }
  if (action == "connect") {
    StationSettings &s = proposedStation;
    char *savedPassword = proposedPassword.password;
    bool open = www.arg("open") == "1";
    if (enabled && !open && ((password.length() && password.length() < 8) ||
        (!password.length() && (ssid != s.ssid || strlen(savedPassword) < 8)))) {
      error(400, L_UI_PASSWORD_REQUIRED); return;
    }
    proposed.stationEnabled = enabled;
    s.dhcpEnabled = www.arg("dhcp") == "1";
    if (!s.dhcpEnabled && !addresses(s.ip, s.gw, s.sn)) { error(400, L_UI_BAD_STATIC); return; }
    if (enabled && !s.dhcpEnabled && overlap(s.ip, s.sn, proposed.ap.ip, proposed.ap.sn)) {
      error(400, L_UI_STA_OVERLAP); return;
    }
    if (!enabled && !proposed.accessPointEnabled) { error(400, L_UI_ENABLE_AP_FIRST); return; }
    // 关闭状态下更换网络名称时清除旧密码，防止下次误用其他网络的密码
    bool changedNetwork = ssid != s.ssid;
    strcpy(s.ssid, ssid.c_str());
    if (open) savedPassword[0] = 0;
    else if (password.length()) strcpy(savedPassword, password.c_str());
    else if (changedNetwork) savedPassword[0] = 0;
    // 查看已连接网络后原样保存，不断开正常连接，也不重复写入相同设置
    if (enabled && stationLinked() && WiFi.SSID() == s.ssid &&
        !changedNetwork && !strcmp(savedPassword, wifiManager.staPwd->password) &&
        s.dhcpEnabled == wifiManager.sta->dhcpEnabled &&
        (s.dhcpEnabled || (!memcmp(s.ip, wifiManager.sta->ip, 4) &&
          !memcmp(s.gw, wifiManager.sta->gw, 4) && !memcmp(s.sn, wifiManager.sta->sn, 4)))) {
      if (!wifiManager.settings.stationEnabled) {
        wifiManager.settings.stationEnabled = true;
        wifiManager.writeSettings();
      }
      failed = false;
      notice = L_UI_CONNECTED;
      noticeTarget = "sta";
      reply(200, "{\"message\":" + quote(notice) + "}");
      return;
    }
    // 先保存开关意图并提交存储，待验证的密码不在此时写入
    if (!wifiManager.saveStationEnabled(enabled)) { error(500, L_IO_SAVE_FAILED); return; }
    pending = 1;
  } else {
    AccessPointSettings &a = proposed.ap;
    if (password.length() && password.length() < 8) { error(400, L_UI_AP_PASSWORD_LENGTH); return; }
    if (!enabled && (!stationLinked() || !proposed.stationEnabled)) {
      error(400, L_UI_CONNECT_FIRST); return;
    }
    if (!addresses(a.ip, a.gw, a.sn)) { error(400, L_UI_BAD_AP_IP); return; }
    if (enabled && stationLinked()) {
      IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
      if (overlap(a.ip, a.sn, &ip[0], &mask[0])) { error(400, L_UI_AP_OVERLAP); return; }
    }
    String channel = www.arg("channel");
    int ch = channel.toInt();
    if (ch < 1 || ch > 11 || String(ch) != channel) { error(400, L_UI_BAD_CHANNEL); return; }
    strcpy(a.ssid, ssid.c_str());
    if (password.length()) strcpy(a.pwd, password.c_str());
    a.channel = ch;
    proposed.accessPointEnabled = enabled;
    const AccessPointSettings &saved = wifiManager.settings.ap;
    // 原样保存不重启热点 DHCP，也不打断正在进行的 STA 重连
    if (enabled == wifiManager.settings.accessPointEnabled && enabled == apActive() &&
        !strcmp(a.ssid, saved.ssid) && !strcmp(a.pwd, saved.pwd) && a.channel == saved.channel &&
        !memcmp(a.ip, saved.ip, 4) && !memcmp(a.gw, saved.gw, 4) && !memcmp(a.sn, saved.sn, 4)) {
      reply(200, "{\"message\":" + quote(L_UI_AP_SAVED) + "}");
      return;
    }
    pending = 2;
  }
  interruptBackgroundConnection();
  scheduledAt = millis(); failed = false;
  noticeTarget = pending == 2 ? "ap" : "sta";
  notice = L_UI_APPLYING;
  reply(202, "{\"message\":" + quote(notice) + "}");
}

void pollWifiNetwork() {
  const uint32_t now = millis();
  #ifdef ESP32
    bool stationStartedThisPoll = false;
  #endif
  if (recentApConfiguration && uint32_t(now - apConfigurationAt) >= 60000) recentApConfiguration = false;
  if (!networkAdopted) {
    networkAdopted = true;
    wifiManager.webManaged = true;
    if (WiFi.getMode() & WIFI_STA) disableStationSleep();
    WiFi.persistent(false);
    const bool saved = wifiManager.settings.stationEnabled;
    const uint32_t started = wifiManager.stationAttemptStarted ? wifiManager.stationAttemptStartedAt : now;
    stationReconnect.init(saved, started);
    rescueApActive = apActive() && !wifiManager.settings.accessPointEnabled;
    wasConnected = stationLinked();
    if (wasConnected) {
      WiFi.setAutoReconnect(true);
      stationReconnect.online(now);
      staOnlineSince = now;
    }
  }
  // 热点设置等待发送响应期间仍须观察 STA 掉线，不能跨掉线累计稳定期。
  if (!connecting && pending != 1) {
    const bool linked = stationLinked();
    if (linked && !wasConnected) {
      disableStationSleep();
      WiFi.setAutoReconnect(true);
      stationReconnect.online(now);
      staOnlineSince = now;
      if (backgroundConnecting) {
        backgroundConnecting = false;
        failed = false;
        if (strcmp(noticeTarget, "sta") == 0) notice = L_UI_CONNECTED_ADDRESS + WiFi.localIP().toString();
      }
    }
    if (!linked && wasConnected) {
      staOnlineSince = 0;
      stationReconnect.lost(now);
    }
    wasConnected = linked;
  }
  stationReconnect.observeAssociation(now, stationAssociating());
  // scanDelete 只删除结果，不能取消 SDK 扫描，等待扫描结束后再回收和恢复模式
  if (scanning && now - scanStarted >= 30000 && WiFi.scanComplete() != -1) endScan();
  if (pending && now - scheduledAt >= 1000) {
    uint8_t operation = pending; pending = 0;
    // 延迟应用期间若路由器掉线，取消关闭热点，保留可用入口
    if (operation == 2 && !proposed.accessPointEnabled && !stationLinked()) {
      failed = true;
      notice = L_UI_ROUTER_LOST;
      return;
    }
    // 延迟期间路由器地址可能改变，应用热点前再次检查网段，保留原有可用入口
    if (operation == 2 && proposed.accessPointEnabled && stationLinked()) {
      IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
      if (overlap(proposed.ap.ip, proposed.ap.sn, &ip[0], &mask[0])) {
        failed = true;
        notice = L_UI_AP_OVERLAP;
        return;
      }
    }
    const WifiSettings previousSettings = wifiManager.settings;
    const bool previousApActive = apActive();
    wifiManager.settings = proposed;
    wifiManager.setStation(wifiManager.stationNumber);
    if (operation == 1) {
      stationCandidate = proposed.stationEnabled;
      if (!stationCandidate) {
        *wifiManager.sta = proposedStation;
        *wifiManager.staPwd = proposedPassword;
      }
    }
    WiFi.persistent(false);
    if (operation == 1) {
      backgroundConnecting = false;
      wifiManager.webManaged = true;
      // 保留现有热点；仅在保存的偏好或回退设置允许时新建临时热点。
      if (wifiManager.settings.stationEnabled) {
        ensureQuietAp();
        if (!configureStation()) connectionFailed(L_UI_APPLY_IP_FAILED);
        #ifdef ESP32
          else stationStartedThisPoll = true;
        #endif
      } else {
        WiFi.setAutoReconnect(false);
        WiFi.disconnect();
        stationReconnect.failed();
        wasConnected = false;
        staOnlineSince = 0;
        if (!apActive()) ensureQuietAp();
        WiFi.enableSTA(false);
        notice = L_UI_STA_DISCONNECTED;
        wifiManager.writeSettings();
      }
    } else {
      bool applied;
      if (wifiManager.settings.accessPointEnabled) applied = startAp();
      else {
        // ESP32 某些核心版本反转了返回值，以实际接口状态判断结果。
        WiFi.softAPdisconnect(true);
        applied = !apActive();
      }
      if (!applied) {
        // 无线接口拒绝设置时恢复旧配置，失败的热点参数不能写入 Flash
        wifiManager.settings = previousSettings;
        if (previousApActive) startAp(); else WiFi.softAPdisconnect(true);
        disableStationSleep();
        failed = true;
        notice = L_UI_AP_APPLY_FAILED;
        return;
      }
      disableStationSleep();
      rescueApActive = false;
      apRestorePending = false;
      notice = wifiManager.settings.accessPointEnabled ? L_UI_AP_SAVED : L_UI_AP_CLOSED;
    }
    // 连接参数验证成功后再持久化，失败密码不能覆盖原有可用配置
    if (operation == 2) wifiManager.writeSettings();
  }
  #ifdef ESP32
    if (connecting && stationDisconnectPending && !stationStartedThisPoll) {
      if (stationConnection.poll(millis(), false, false) == swsWifi::StationConnection::Failed) {
        connectionFailed(L_UI_CONNECT_FAILED);
      } else if (WiFi.status() != WL_CONNECTED && !(WiFi.getStatusBits() & STA_CONNECTED_BIT)) {
        stationDisconnectPending = false;
        if (!beginStation()) connectionFailed(L_UI_APPLY_IP_FAILED);
        else stationStartedThisPoll = true;
      }
    }
  #endif
  if (connecting
      #ifdef ESP32
        && !stationDisconnectPending && !stationStartedThisPoll
      #endif
      ) {
    const int connection = WiFi.status();
    #ifdef ESP8266
      lastStationStatus = wifi_station_get_connect_status();
    #else
      lastStationStatus = connection;
    #endif
    if (connection == WL_CONNECT_FAILED) {
      #ifdef ESP8266
        authenticationRejected = authenticationRejected || lastStationStatus == STATION_WRONG_PASSWORD;
      #endif
    }
    IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
    // SDK 切换模式和断开连接会消耗时间，不能用本轮开始时的旧时间减去新起点
    const uint32_t connectionNow = millis();
    // 恢复早期版本的完整等待窗口，SDK 的暂时失败状态不提前结束连接
    bool linkedToCandidate = connection == WL_CONNECTED;
    #ifdef ESP32
      // SSID 是实际关联的网络，不能用旧连接验证新提交的凭据。
      if (linkedToCandidate) linkedToCandidate = WiFi.SSID() == connectionStation().ssid;
    #endif
    const swsWifi::StationConnection::Action action = stationConnection.poll(connectionNow,
      linkedToCandidate,
      ipNumber(&ip[0]) != 0 && ipNumber(&mask[0]) != 0);
    if (action == swsWifi::StationConnection::Success) {
      disableStationSleep();
      AccessPointSettings &a = wifiManager.settings.ap;
      if (apActive() && !rescueApActive && overlap(a.ip, a.sn, &ip[0], &mask[0])) {
        connectionFailed(L_UI_DHCP_OVERLAP);
      } else {
        connecting = false; wifiManager.networkBusy = false; failed = false;
        backgroundConnecting = false;
        wasConnected = true;
        WiFi.setAutoReconnect(true);
        stationReconnect.online(connectionNow);
        staOnlineSince = connectionNow;
        notice = L_UI_CONNECTED_ADDRESS + WiFi.localIP().toString();
        if (stationCandidate) {
          *wifiManager.sta = proposedStation;
          *wifiManager.staPwd = proposedPassword;
          stationCandidate = false;
          wifiManager.writeSettings();
        }
      }
    } else if (action == swsWifi::StationConnection::Failed ||
        (backgroundConnecting && (stationReconnect.expired(connectionNow) ||
          (apActive() && WiFi.softAPgetStationNum() > 0)))) {
      connectionFailed(L_UI_CONNECT_FAILED);
    }
  }
  if (rescueApActive && !wifiManager.settings.accessPointEnabled && wasConnected && stationLinked() &&
      !pending && !scanning && !connecting && uint32_t(millis() - staOnlineSince) >= 25000 && !configuringAp()) {
    // 只关临时 AP 的无线接口，保留 STA 和用户保存的热点参数。
    if (WiFi.enableAP(false)) { rescueApActive = false; disableStationSleep(); }
  }
  const uint32_t recoveryNow = millis();
  if (stationReconnect.active() && wifiManager.settings.stationEnabled && !connecting && !scanning && !pending && !wasConnected) {
    if (stationReconnect.expired(recoveryNow) || (apActive() && WiFi.softAPgetStationNum() > 0)) {
      connectionFailed(L_UI_CONNECT_FAILED);
    } else if (stationReconnect.due(recoveryNow)) {
      #if STA_AUTO_RECONNECT == true
        if (stationAssociating()) stationReconnect.defer(recoveryNow);
        else {
          stationReconnect.attempted();
          backgroundConnecting = true;
          if (wifiManager.settings.accessPointEnabled && !apActive()) ensureQuietAp();
          if (!configureStation()) connectionFailed(L_UI_APPLY_IP_FAILED);
        }
      #else
        connectionFailed(L_UI_CONNECT_FAILED);
      #endif
    }
  }
  // 若热点配置一时失败，只重试 AP，不重新启动 STA 搜索。
  if (apRestorePending && !connecting && !scanning && !pending &&
      (!wasConnected || wifiManager.settings.accessPointEnabled) && int32_t(millis() - apRestoreAt) >= 0) {
    IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
    AccessPointSettings &a = wifiManager.settings.ap;
    if (wasConnected && overlap(a.ip, a.sn, &ip[0], &mask[0])) apRestoreAt = millis() + 5000;
    else ensureQuietAp();
  }
}
#endif
