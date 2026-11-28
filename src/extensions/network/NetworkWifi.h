#pragma once

#include "../../pages/Pages.common.h"

#if OPERATIONAL_MODE == WIFI
void renderWifiNetwork(String &data);
void handleWifiNetwork();
void noteWifiConfiguration();
void pollWifiNetwork();
#endif
