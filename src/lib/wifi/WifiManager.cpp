// wifi manager, used by the webserver and wifi serial IP
#include "WifiManager.h"

#if OPERATIONAL_MODE == WIFI

#include "../tasks/OnTask.h"
#include "../nv/Nv.h"
#include "../../extensions/network/StationIdentity.h"

static void disableWifiSleep() {
  #if defined(ESP8266) && !defined(WIFI_MANAGER_ALLOW_SLEEP)
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
  #elif defined(ESP32) && !defined(WIFI_MANAGER_ALLOW_SLEEP)
    WiFi.setSleep(false);
  #endif
}

#if STA_AUTO_RECONNECT == true
  void reconnectStationWrapper() { wifiManager.reconnectStation(); }
#endif

bool WifiManager::init() {
  if (!active) {

    readSettings();

    setStation(stationNumber);

    IPAddress ap_ip = IPAddress(settings.ap.ip);
    IPAddress ap_gw = IPAddress(settings.ap.gw);
    IPAddress ap_sn = IPAddress(settings.ap.sn);

    IPAddress sta_ip = IPAddress(sta->ip);
    IPAddress sta_gw = IPAddress(sta->gw);
    IPAddress sta_sn = IPAddress(sta->sn);

    char name[32] = HOST_NAME;
    strtohostname(name);

    bool startStation = settings.stationEnabled, startAccessPoint = settings.accessPointEnabled;
    if (!startAccessPoint && !startStation) {
      VF("MSG: WiFi, re-enabling access point mode to prevent lock-out!");
      startAccessPoint = true;
    }

    WiFi.persistent(false);
    stationAttemptStarted = false;
  TryAgain:
    WiFi.mode(startAccessPoint ? (startStation ? WIFI_AP_STA : WIFI_AP) : WIFI_STA);
    disableWifiSleep();

    // 关联路由器之前设置主机名和静态地址
    if (startStation) {
      swsWifi::applyStationHostname();
      if (!sta->dhcpEnabled) WiFi.config(sta_ip, sta_gw, sta_sn);
    }

    if (startAccessPoint) {
      VF("MSG: WiFi, starting Soft AP for SSID "); V(settings.ap.ssid); V(" PWD "); V(settings.ap.pwd); V(" CH "); VL(settings.ap.channel);
      WiFi.softAP(settings.ap.ssid, settings.ap.pwd, settings.ap.channel);
      WiFi.softAPConfig(ap_ip, ap_gw, ap_sn);
    }

    if (startStation) {
      VF("MSG: WiFi, starting Station for SSID "); V(sta->ssid); V(" PWD "); VL(staPwd->password);
      stationAttemptStartedAt = millis();
      stationAttemptStarted = true;
      WiFi.begin(sta->ssid, staPwd->password);
      WiFi.setAutoReconnect(true);
    }
    #if defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32C3)
      WiFi.setTxPower(WIFI_POWER_8_5dBm);
    #endif
    delay(100);

    // 非网页模式保留原有同步等待；网页模式由轮询管理同一启动窗口。
    if (startStation && !webManaged) {
      for (int i = 0; i < 8; i++) if (WiFi.status() != WL_CONNECTED) delay(1000); else break;
    }

    // The web manager owns recovery after startup and leaves the SDK association running.
    if (!webManaged && startStation && WiFi.status() != WL_CONNECTED) {

      // if connection fails fall back to access-point mode
      if (settings.stationApFallback && !startAccessPoint) {
        VLF("MSG: WiFi, starting station failed");
        WiFi.disconnect();
        delay(3000);
        VLF("MSG: WiFi, switching to SoftAP mode");
        startStation = false;
        startAccessPoint = true;
        goto TryAgain;
      }

      // no fallback but the AP is still enabled
      if (startAccessPoint) {
        active = true;
        VLF("MSG: WiFi, started AP but station failed");
      } else {
        // the station failed to connect and the AP isn't enabled
        DLF("WRN: WiFi, starting station failed");
        WiFi.disconnect();
      }
    } else {
      if (startStation && WiFi.status() == WL_CONNECTED) disableWifiSleep();
      active = true;
      VLF("MSG: WiFi, started");

      #if MDNS_SERVER == ON && !defined(ESP8266)
        sstrcpy(name, MDNS_NAME);
        strtohostname2(name);
        if (MDNS.begin(name)) { VF("MSG: WiFi, mDNS started for "); VL(name); } else { DF("WRN: WiFi, mDNS start FAILED for "); DL(name); }
      #endif

      if (staNameLookup && strlen(wifiManager.sta->host) > 0) {
        IPAddress ip;
        bool resolved = false;
        char name[32] = "";
        sstrcpy(name, wifiManager.sta->host);
        strtohostname(name);

        if (WiFi.hostByName(name, ip) && validip4(ip)) {
          VF("MSG: WiFi, host name "); V(name); VF(" DNS resolved to "); VL(ip.toString().c_str());
          ip4toip4(wifiManager.sta->target, ip);
          resolved = true;
        } else {
          VF("MSG: WiFi, host name "); V(name); VLF(" DNS resolution failed!");
          #if MDNS_CLIENT == ON && !defined(ESP8266)
            strtohostname2(name);
            ip = MDNS.queryHost(name);
            if (validip4(ip)) {
              ip4toip4(wifiManager.sta->target, ip);
              VF("MSG: WiFi, host name "); V(name); VF(" mDNS resolved to "); VL(ip.toString().c_str());
              resolved = true;
            } else {
              VF("MSG: WiFi, host name "); V(name); VLF(" mDNS resolution failed!");
            }
          #endif
        }

        if (!resolved && !validip4(wifiManager.sta->target) && validip4(wifiManager.sta->gw)) {
          ip4toip4(wifiManager.sta->target, wifiManager.sta->gw);
          VF("MSG: WiFi, using gateway as target "); VL(IPAddress(wifiManager.sta->target).toString().c_str());
        }
      }

      #if STA_AUTO_RECONNECT == true
        if (startStation && !webManaged) {
          VF("MSG: WiFi, start connection check task (rate 8s priority 7)... ");
          if (tasks.add(8000, 0, true, 7, reconnectStationWrapper, "WifiChk")) { VLF("success"); } else { VLF("FAILED!"); }
        }
      #endif
    }
  }

  return active;
}

#if STA_AUTO_RECONNECT == true
  void WifiManager::reconnectStation() {
    static bool reconnecting = false;
    // 网页配网有独立的超时与重试流程，不重复发起连接
    if (networkBusy || webManaged || !settings.stationEnabled) return;
    if (WiFi.status() != WL_CONNECTED) {
      #ifdef ESP8266
        if (wifi_station_get_connect_status() == STATION_CONNECTING) return;
      #endif
      reconnecting = true;
      VLF("MSG: WiFi, attempting reconnect");
      WiFi.disconnect();
      WiFi.reconnect();
    }
    if (reconnecting && WiFi.status() == WL_CONNECTED) {
      disableWifiSleep();
      reconnecting = false;
    }
  }
#endif

void WifiManager::setStation(int number) {
  if (number >= 1 && number <= WifiStationCount) stationNumber = number;
  sta = &station[stationNumber - 1];
  staPwd = &stationPassword[stationNumber - 1];
}

void WifiManager::disconnect() {
  WiFi.disconnect();
  WiFi.softAPdisconnect(true);
  active = false;
  VLF("MSG: WiFi, disconnected");      
}

void WifiManager::readSettings() {
  if (settingsReady) return;

  #ifdef NV_WIFI_SETTINGS
    VLF("MSG: WifiManager, reading settings from NV");

    if (!nv().kv().getOrInit("WIFI_SETTINGS", settings)) { DLF("WRN: Nv, init failed for WIFI_SETTINGS"); }

    for (uint8_t i = 1; i <= WifiStationCount; i++) {
      char keyStr[24];
      snprintf(keyStr, sizeof(keyStr), "WIFI_STATION%u", i);
      if (!nv().kv().getOrInit(keyStr, station[i - 1])) { DF("WRN: Nv, init failed for "); DL(keyStr); }
      snprintf(keyStr, sizeof(keyStr), "WIFI_STATION%u_PWD", i);
      if (!nv().kv().getOrInit(keyStr, stationPassword[i - 1])) { DF("WRN: Nv, init failed for "); DL(keyStr); }
    }
  #endif

  stationEnabledAtBoot = settings.stationEnabled;

  #if DEBUG != OFF
    IPAddress ap_ip = IPAddress(settings.ap.ip);
    IPAddress ap_gw = IPAddress(settings.ap.gw);
    IPAddress ap_sn = IPAddress(settings.ap.sn);

    VF("MSG: WiFi, Master Pwd   = "); VL(settings.masterPassword);

    VF("MSG: WiFi, AP Enable    = "); VL(settings.accessPointEnabled);
    VF("MSG: WiFi, AP Fallback  = "); VL(settings.stationApFallback);

    VF("MSG: WiFi, AP SSID      = "); VL(settings.ap.ssid);
    VF("MSG: WiFi, AP PWD       = "); VL(settings.ap.pwd);
    VF("MSG: WiFi, AP CH        = "); VL(settings.ap.channel);
    VF("MSG: WiFi, AP IP        = "); VL(ap_ip.toString());
    VF("MSG: WiFi, AP GATEWAY   = "); VL(ap_gw.toString());
    VF("MSG: WiFi, AP SN        = "); VL(ap_sn.toString());

    int currentStationNumber = stationNumber;

    VF("MSG: WiFi, Sta Enable   = "); VL(settings.stationEnabled);

    VF("MSG: WiFi, Sta Select   = "); VL(stationNumber);

    for (int i = 1; i <= WifiStationCount; i++) {
      setStation(i);

      IPAddress sta_ip = IPAddress(sta->ip); UNUSED(sta_ip);
      IPAddress sta_gw = IPAddress(sta->gw); UNUSED(sta_gw);
      IPAddress sta_sn = IPAddress(sta->sn); UNUSED(sta_sn);
      IPAddress target = IPAddress(sta->target); UNUSED(target);

      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" SSID    = "); VL(sta->ssid);
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" PWD     = "); VL(staPwd->password);
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" DHCP En = "); VL(sta->dhcpEnabled);
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" IP      = "); VL(sta_ip.toString());
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" GATEWAY = "); VL(sta_gw.toString());
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" SN      = "); VL(sta_sn.toString());
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" NAME    = "); VL(sta->host);
      VF("MSG: WiFi, Sta"); V(stationNumber); VF(" TARGET  = "); VL(target.toString());
    }
    stationNumber = currentStationNumber;
  #endif

  settingsReady = true;
}

bool WifiManager::saveStationEnabled(bool enabled) {
  if (!settingsReady) return false;
  #ifdef NV_WIFI_SETTINGS
    WifiSettings saved = settings;
    saved.stationEnabled = enabled;
    if (nv().kv().put("WIFI_SETTINGS", saved) != KvPartition::Status::Ok) return false;
    // 连接前完成提交，不能把开关只留在延迟写缓存中
    return nv().active().commit() == NvDevice::IoStatus::Ok;
  #else
    return true;
  #endif
}

void WifiManager::writeSettings() {
  if (!settingsReady) return;

  #ifdef NV_WIFI_SETTINGS
    VLF("MSG: WifiManager, writing settings to NV");
    nv().kv().put("WIFI_SETTINGS", settings);

    for (uint8_t i = 1; i <= WifiStationCount; i++) {
      char keyStr[24];
      snprintf(keyStr, sizeof(keyStr), "WIFI_STATION%u", i);
      nv().kv().put(keyStr, station[i - 1]);
      snprintf(keyStr, sizeof(keyStr), "WIFI_STATION%u_PWD", i);
      nv().kv().put(keyStr, stationPassword[i - 1]);
    }
  #endif
}

WifiManager wifiManager;

#endif
