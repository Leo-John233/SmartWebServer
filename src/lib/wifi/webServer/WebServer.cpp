// -----------------------------------------------------------------------------------
// Web server

#include "WebServer.h"

#if OPERATIONAL_MODE == WIFI && WEB_SERVER == ON

  #if defined(ESP32)
    WebServer www(80);
  #elif defined(ESP8266)
    SWSWebServer www(80);

    // 沿用 SDK 的连接状态机，只调整预连接等待和写入超时
    void SWSWebServer::handleClient() {
      if (_currentStatus == HC_NONE) {
        WiFiClient client = _server.available();
        if (!client) return;
        _currentClient = client;
        _currentStatus = HC_WAIT_READ;
        _statusChange = millis();
      }

      bool keepCurrentClient = false;
      bool callYield = false;
      if (_currentClient.connected()) {
        switch (_currentStatus) {
          case HC_NONE:
            break;
          case HC_WAIT_READ:
            if (_currentClient.available()) {
              if (_parseRequest(_currentClient)) {
                _currentClient.setTimeout(8000);
                _contentLength = CONTENT_LENGTH_NOT_SET;
                _handleRequest();
                if (_currentClient.connected()) {
                  _currentStatus = HC_WAIT_CLOSE;
                  _statusChange = millis();
                  keepCurrentClient = true;
                }
              }
            } else {
              keepCurrentClient = millis() - _statusChange <= 800;
              callYield = true;
            }
            break;
          case HC_WAIT_CLOSE:
            if (millis() - _statusChange <= HTTP_MAX_CLOSE_WAIT) {
              keepCurrentClient = true;
              callYield = true;
            }
            break;
        }
      }

      if (!keepCurrentClient) {
        _currentClient = WiFiClient();
        _currentStatus = HC_NONE;
        _currentUpload.reset();
      }
      if (callYield) yield();
    }
  #endif

#endif
