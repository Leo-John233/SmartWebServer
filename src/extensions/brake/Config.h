#pragma once

#ifndef RA_BRAKE_PROTECTION
  #define RA_BRAKE_PROTECTION OFF
#endif
#ifndef RA_BRAKE_LINK_LOSS_DROP
  #define RA_BRAKE_LINK_LOSS_DROP OFF
#endif
#if (RA_BRAKE_PROTECTION != ON && RA_BRAKE_PROTECTION != OFF) || (RA_BRAKE_LINK_LOSS_DROP != ON && RA_BRAKE_LINK_LOSS_DROP != OFF)
  #error "RA brake options must be ON or OFF"
#endif

#ifndef SWS_RA_BRAKE_PIN
  #if OPERATIONAL_MODE == WIFI && defined(RA_BRAKE_PIN)
    #define SWS_RA_BRAKE_PIN RA_BRAKE_PIN
  #else
    #define SWS_RA_BRAKE_PIN OFF
  #endif
#endif

#if SWS_RA_BRAKE_PIN != OFF
  #if AXIS2_ENCODER != OFF && AXIS2_ENCODER_A_PIN == OFF
    #error "Axis 2 encoder A is disabled: GPIO5 is mapped to RA_BRAKE_PIN"
  #endif
  #if DISPLAY_RESET_CONTROLS == FWU && SWS_RA_BRAKE_PIN == BOOT0_PIN
    #error "RA brake pin conflicts with firmware-upload controls"
  #endif
  #if AXIS1_ENCODER != OFF && (SWS_RA_BRAKE_PIN == AXIS1_ENCODER_A_PIN || SWS_RA_BRAKE_PIN == AXIS1_ENCODER_B_PIN)
    #error "RA brake pin conflicts with axis 1 encoder"
  #endif
  #if AXIS2_ENCODER != OFF && (SWS_RA_BRAKE_PIN == AXIS2_ENCODER_A_PIN || SWS_RA_BRAKE_PIN == AXIS2_ENCODER_B_PIN)
    #error "RA brake pin conflicts with axis 2 encoder"
  #endif
  #if defined(ESP32) && (SWS_RA_BRAKE_PIN == SERIAL_RX || SWS_RA_BRAKE_PIN == SERIAL_TX)
    #error "RA brake pin conflicts with OnStep serial"
  #endif
  #if defined(ESP32) && SERIAL_SWAP != OFF && (SWS_RA_BRAKE_PIN == SERIAL_SWAPPED_RX || SWS_RA_BRAKE_PIN == SERIAL_SWAPPED_TX)
    #error "RA brake pin conflicts with swapped OnStep serial"
  #endif
#endif
