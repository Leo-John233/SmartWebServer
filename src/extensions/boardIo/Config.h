#pragma once

#ifndef SWS_ACTIVITY_LED_PIN
  #if OPERATIONAL_MODE == WIFI && defined(ESP8266)
    #define SWS_ACTIVITY_LED_PIN LED_STATUS_PIN
  #else
    #define SWS_ACTIVITY_LED_PIN OFF
  #endif
#endif
