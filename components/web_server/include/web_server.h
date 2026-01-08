#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include "esp_err.h"
#include "fatigue_detection.h"
#include "ml_fatigue_detection.h"

esp_err_t start_webserver(void);
esp_err_t stop_webserver(void);

// Update predictions for web display
void web_server_update_predictions(fatigue_level_t simple, ml_fatigue_level_t ml);

#endif // WEB_SERVER_H