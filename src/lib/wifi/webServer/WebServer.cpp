// -----------------------------------------------------------------------------------
// Web server

#include "WebServer.h"

#if OPERATIONAL_MODE == WIFI && WEB_SERVER == ON

  #if defined(ESP32)
    WebServer www(80);
  #elif defined(ESP8266)
    SWSWebServer www(80);

    void SWSWebServer::begin() {
      ESP8266WebServer::begin();
      _server.setNoDelay(true);
    }

    void SWSWebServer::handleClient() {
      if (_currentStatus == HC_NONE) {
        _currentClient = _server.available();
        if (!_currentClient) return;
        _currentClient.setNoDelay(true);
        aborted_ = false;
        _currentStatus = HC_WAIT_READ;
        _statusChange = millis();
      }

      if (_currentClient.connected()) {
        if (_currentStatus == HC_WAIT_READ) {
          if (_currentClient.available()) {
            if (_parseRequest(_currentClient)) {
              _currentClient.setTimeout(3500);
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
        } else if (_currentStatus == HC_WAIT_CLOSE && millis() - _statusChange <= 400) {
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
      if (!_chunked) {
        _currentClientWrite(content.c_str(), length);
        return;
      }

      // 每次写出一个完整块，内存不足时继续使用栈上的小块
      constexpr size_t headerCapacity = 12;
      constexpr size_t overhead = headerCapacity + 2;
      char small[256];
      size_t capacity = sizeof(small) - overhead;
      char *frame = small;
      if (length > capacity) {
        const size_t desired = min(length, size_t(1024));
        if (char *allocated = static_cast<char *>(malloc(desired + overhead))) {
          frame = allocated;
          capacity = desired;
        }
      }
      size_t offset = 0;
      do {
        const size_t count = min(length - offset, capacity);
        const size_t header = snprintf_P(frame, headerCapacity, PSTR("%x\r\n"), unsigned(count));
        memcpy(frame + header, content.c_str() + offset, count);
        frame[header + count] = '\r';
        frame[header + count + 1] = '\n';
        _currentClientWrite(frame, header + count + 2);
        offset += count;
      } while (!aborted_ && offset < length);
      if (frame != small) free(frame);
      if (!length) _chunked = false;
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
