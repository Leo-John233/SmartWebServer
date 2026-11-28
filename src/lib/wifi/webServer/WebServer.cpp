// -----------------------------------------------------------------------------------
// Web server

// Match the ESP8266 WiFi implementation when including lwIP internals: the
// WiFi and lwIP headers otherwise both declare the TCP state enumerators.
#if defined(ESP8266) && !defined(LWIP_INTERNAL)
  #define LWIP_INTERNAL
#endif

#include "WebServer.h"

#if OPERATIONAL_MODE == WIFI && WEB_SERVER == ON

  #if defined(ESP32)
    WebServer www(80);
  #elif defined(ESP8266)
    #include <debug.h>
    #include <lwip/opt.h>
    #include <lwip/ip.h>
    #include <lwip/tcp.h>
    #include <lwip/inet.h>
    #include <lwip/netif.h>
    #include <include/ClientContext.h>

    namespace {
      constexpr uint32_t minimumFreeHeap = 6144;
      constexpr uint32_t idleWait = 500;
      constexpr uint32_t queuedIdleWait = 120;
      constexpr uint32_t closeWait = 80;

      // A pointer to the protected base member can be formed in a derived
      // class and then applied to an actual WiFiClient, without a downcast.
      class WiFiClientAccess : public WiFiClient {
      public:
        static ClientContext *WiFiClient::* contextMember() {
          return &WiFiClientAccess::_client;
        }
      };

      void abortClient(WiFiClient &client) {
        ClientContext *context = client.*WiFiClientAccess::contextMember();
        if (context) context->abort();
        client = WiFiClient();
      }
    }

    SWSWebServer www(80);

    void SWSWebServer::begin() {
      ESP8266WebServer::begin();
      _server.setNoDelay(true);
    }

    void SWSWebServer::begin(uint16_t port) {
      ESP8266WebServer::begin(port);
      _server.setNoDelay(true);
    }

    void SWSWebServer::takeClient(const WiFiClient &client) {
      _currentClient = client;
      _currentClient.setNoDelay(true);
      aborted_ = false;
      _currentStatus = HC_WAIT_READ;
      _statusChange = millis();
    }

    void SWSWebServer::servicePendingClients() {
      // Compact first so a disconnected queued client cannot occupy a slot.
      uint8_t kept = 0;
      for (uint8_t i = 0; i < pendingCount_; ++i) {
        if (pending_[i].status() == CLOSED || (!pending_[i].connected() && !pending_[i].available())) {
          pending_[i] = WiFiClient();
        } else {
          if (kept != i) {
            pending_[kept] = pending_[i];
            pending_[i] = WiFiClient();
          }
          ++kept;
        }
      }
      pendingCount_ = kept;

      if (_currentStatus == HC_NONE && pendingCount_) {
        takeClient(pending_[0]);
        for (uint8_t i = 1; i < pendingCount_; ++i) pending_[i - 1] = pending_[i];
        pending_[--pendingCount_] = WiFiClient();
      }

      // available() claims even a closed entry. Testing its bool value before
      // advancing the queue would leave cancelled contexts and receive pbufs.
      while (_server.hasClient()) {
        WiFiClient client = _server.available();
        // CLOSED may still retain received bytes in 2.4.2, but it has no
        // writable PCB and cannot produce a response; release those bytes now.
        if (client.status() == CLOSED || (!client.connected() && !client.available())) continue;

        if (ESP.getFreeHeap() < minimumFreeHeap) {
          abortClient(client);
        } else if (_currentStatus == HC_NONE) {
          takeClient(client);
        } else if (pendingCount_ < 2) {
          client.setNoDelay(true);
          pending_[pendingCount_++] = client;
        } else {
          abortClient(client);
        }
      }
    }

    void SWSWebServer::handleClient() {
      servicePendingClients();
      if (_currentStatus == HC_NONE) return;

      bool keepCurrentClient = false;
      bool callYield = false;
      if (_currentStatus == HC_WAIT_READ) {
        if (_currentClient.available()) {
          _currentClient.setTimeout(1500);
          if (_parseRequest(_currentClient)) {
            // The SDK resets its timeout whenever a write makes progress.
            _currentClient.setTimeout(5500);
            _contentLength = CONTENT_LENGTH_NOT_SET;
            _handleRequest();
            servicePendingClients();
            if (!aborted_) {
              // Bound the work in case a peer keeps sending after its request.
              for (unsigned i = 0; i < 1024 && _currentClient.available(); ++i) _currentClient.read();
              if (_currentClient.connected()) {
                if (pendingCount_ || _server.hasClient()) {
                  _currentClient.stop();
                } else {
                  _currentStatus = HC_WAIT_CLOSE;
                  _statusChange = millis();
                  keepCurrentClient = true;
                }
              }
            }
          }
        } else if (_currentClient.connected()) {
          const uint32_t limit = (pendingCount_ || _server.hasClient()) ? queuedIdleWait : idleWait;
          if (uint32_t(millis() - _statusChange) < limit) {
            keepCurrentClient = true;
            callYield = true;
          } else {
            _currentClient.stop();
          }
        }
      } else if (_currentStatus == HC_WAIT_CLOSE && _currentClient.connected()) {
        if (!pendingCount_ && !_server.hasClient() && uint32_t(millis() - _statusChange) < closeWait) {
          keepCurrentClient = true;
          callYield = true;
        } else {
          _currentClient.stop();
        }
      }

      if (!keepCurrentClient) {
        _currentClient = WiFiClient();
        _currentStatus = HC_NONE;
        _currentUpload.reset();
      }
      if (callYield) yield();
    }

    size_t SWSWebServer::checkWrite(size_t written, size_t expected) {
      if (written < expected) {
        aborted_ = true;
        _chunked = false;
        abortClient(_currentClient);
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
      servicePendingClients();
      const size_t length = content.length();
      if (!_chunked) {
        _currentClientWrite(content.c_str(), length);
        return;
      }
      if (!length) {
        _currentClientWrite("0\r\n\r\n", 5);
        _chunked = false;
        return;
      }

      // A frame never exceeds one 536-byte MSS; at low heap use the stack.
      char small[256];
      char *frame = small;
      size_t frameSize = sizeof(small);
      if (length > sizeof(small) - 7 && ESP.getFreeHeap() >= minimumFreeHeap) {
        if (char *allocated = static_cast<char *>(malloc(536))) {
          frame = allocated;
          frameSize = 536;
        }
      }
      const size_t capacity = frameSize - 7; // up to three hex digits and CRLF pairs
      size_t offset = 0;
      while (!aborted_ && offset < length) {
        servicePendingClients();
        const size_t count = min(length - offset, capacity);
        const size_t header = snprintf(frame, 8, "%x\r\n", unsigned(count));
        memcpy(frame + header, content.c_str() + offset, count);
        frame[header + count] = '\r';
        frame[header + count + 1] = '\n';
        _currentClientWrite(frame, header + count + 2);
        offset += count;
      }
      if (frame != small) free(frame);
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
