// -----------------------------------------------------------------------------------
// Web server
#pragma once

#include "../../../Common.h"
#include "../WifiManager.h"

#if OPERATIONAL_MODE == WIFI && WEB_SERVER == ON

  #if defined(ESP32)
    #include <WebServer.h>
  #elif defined(ESP8266)
    #include <ESP8266WebServer.h>
  #else
    #error "Configuration (Config.h): No Wifi support is present for this device"
  #endif

  #if defined(ESP32)
    extern WebServer www;
    #define sendContentAndClear(x) sendContent(x); x = "";
  #elif defined(ESP8266)
    class SWSWebServer : public ESP8266WebServer {
    public:
      explicit SWSWebServer(int port) : ESP8266WebServer(port) {}
      void begin() override;
      void begin(uint16_t port) override;
      void handleClient() override;
      void servicePendingClients();
      void sendContent(const String &content);
      void sendContentAndClear(String &content);
      bool responseAborted() const { return aborted_; }

    protected:
      size_t _currentClientWrite(const char *data, size_t length) override;
      size_t _currentClientWrite_P(PGM_P data, size_t length) override;

    private:
      void takeClient(const WiFiClient &client);
      size_t checkWrite(size_t written, size_t expected);
      WiFiClient pending_[2];
      uint8_t pendingCount_ = 0;
      bool aborted_ = false;
    };
    extern SWSWebServer www;
  #endif

#endif
