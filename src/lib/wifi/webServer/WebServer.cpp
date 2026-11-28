// -----------------------------------------------------------------------------------
// Web server

#include "WebServer.h"

#if OPERATIONAL_MODE == WIFI && WEB_SERVER == ON

  #if defined(ESP32)
    WebServer www(80);
  #elif defined(ESP8266)
    SWSWebServer www(80);

    void SWSWebServer::handleClient() {
      if (_currentStatus == HC_NONE) {
        _currentClient = _server.available();
        if (!_currentClient) return;
        aborted_ = false;
        _currentStatus = HC_WAIT_READ;
        _statusChange = millis();
      }

      if (_currentClient.connected()) {
        if (_currentStatus == HC_WAIT_READ) {
          if (_currentClient.available()) {
            if (_parseRequest(_currentClient)) {
              _currentClient.setTimeout(1500);
              _contentLength = CONTENT_LENGTH_NOT_SET;
              _handleRequest();
              if (!aborted_ && _currentClient.connected()) {
                _currentStatus = HC_WAIT_CLOSE;
                _statusChange = millis();
                return;
              }
            }
          } else if (millis() - _statusChange <= 400) {
            yield();
            return;
          }
        } else if (_currentStatus == HC_WAIT_CLOSE && millis() - _statusChange <= 100) {
          yield();
          return;
        }
      }

      if (_currentClient.connected()) _currentClient.stop();
      _currentClient = WiFiClient();
      _currentStatus = HC_NONE;
      _currentUpload.reset();
    }

    size_t SWSWebServer::checkWrite(size_t written, size_t expected) {
      if (written < expected) {
        aborted_ = true;
        _chunked = false;
        _currentClient.stop();
      }
      return written;
    }

    size_t SWSWebServer::_currentClientWrite(const char *data, size_t length) {
      if (aborted_ || !length) return 0;
      return checkWrite(_currentClient.write(data, length), length);
    }

    size_t SWSWebServer::_currentClientWrite_P(PGM_P data, size_t length) {
      if (aborted_ || !length) return 0;
      return checkWrite(_currentClient.write_P(data, length), length);
    }

    void SWSWebServer::sendContent(const String &content) {
      if (aborted_) return;
      const size_t length = content.length();
      if (_chunked) {
        // SDK 的块尾直接写客户端 这里让块头、正文和块尾共用短写检查
        char header[12];
        const int size = snprintf_P(header, sizeof(header), PSTR("%x\r\n"), unsigned(length));
        _currentClientWrite(header, size);
        _currentClientWrite(content.c_str(), length);
        _currentClientWrite("\r\n", 2);
        if (!length) _chunked = false;
      } else {
        _currentClientWrite(content.c_str(), length);
      }
    }

    void SWSWebServer::sendContentAndClear(String &content) {
      if (content.length() && !aborted_) {
        sendContent(content);
        if (!aborted_) delay(1);
      }
      content = "";
    }
  #endif

#endif
