#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "esp_err.h"

/**
 * @brief Initializes and manages the WiFi connection.
 * 
 * It gets the settings from Kconfig (menuconfig).
 * It will retry until the connection is successful.
 */
void wifi_manager_init(void);

#endif // WIFI_MANAGER_H
