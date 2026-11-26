#pragma once
#include "sf.h"

#ifdef __cplusplus
extern "C" {
#endif

// Starts the native 320x240 ILI9341V IPS color dashboard + FT6336G capacitive touch UI
// on the Freenove FNK0104B / LCDWIKI ES3C28P 2.8" ESP32-S3 display board.
void sf_tft_start(const sf_settings_t *s);

// Reads the latest ESP32-S3 internal silicon temperature (in Celsius) and session peak.
bool sf_esp_temp_get(float *temp_c, float *peak_c);

#ifdef __cplusplus
}
#endif
