idf_component_register(SRCS "web_server.c"
                    INCLUDE_DIRS "include"
                    REQUIRES "esp_http_server" "esp_wifi" "nvs_flash" "qtr_sensor" "fatigue_detection" "ml_fatigue_detection")
