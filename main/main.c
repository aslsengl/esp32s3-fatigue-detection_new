#include <stdio.h>
#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

#include "wifi_manager.h"
#include "utils.h"

#include "qtr_sensor.h"
#include "fatigue_detection.h"
#include "ml_fatigue_detection.h"
#include "web_server.h"

#define APP_EMITTER_PIN         GPIO_NUM_42  // Emitter pin for QTR sensor LEDs

// LED pins for each sensor (one LED per sensor)
static const int SENSOR_LED_PINS[QTR_NUM_SENSORS_PER_ARRAY*2] = {
    GPIO_NUM_9,    // right Sensor 5 LED
    GPIO_NUM_10,   // right Sensor 6 LED
    GPIO_NUM_11,   // right Sensor 7 LED
    GPIO_NUM_12,    // right Sensor 8 LED
    GPIO_NUM_13,   // left Sensor 4 LED
    GPIO_NUM_14,   // left Sensor 3 LED
    GPIO_NUM_47,   // left Sensor 2 LED
    GPIO_NUM_48,   // left Sensor 1 LED
};

#if QTR_RIGHT_SENSOR_ACTIVE
// GPIO pins for the Left Sensor Array (must use ADC1)
static const int RIGHT_SENSOR_PINS[QTR_NUM_SENSORS_PER_ARRAY] = {
    GPIO_NUM_8, GPIO_NUM_7, GPIO_NUM_6, GPIO_NUM_5 // !!! CHANGE THESE PINS !!!
};
#endif

#if QTR_LEFT_SENSOR_ACTIVE
// GPIO pins for the Right Sensor Array (must use ADC1)
static const int LEFT_SENSOR_PINS[QTR_NUM_SENSORS_PER_ARRAY] = {
    GPIO_NUM_4, GPIO_NUM_3, GPIO_NUM_2, GPIO_NUM_1
};
#endif
// Define a tag for logging
static const char *TAG = "MAIN";

// Global detection mode: 0 = Simple, 1 = ML
static volatile uint8_t detection_mode = 0;  // Default: Simple
static fatigue_level_t current_fatigue_level = FATIGUE_LEVEL_NORMAL_DRIVING;

// Getter/Setter for detection mode (accessed from web_server)
uint8_t get_detection_mode(void) {
    return detection_mode;
}

void set_detection_mode(uint8_t mode) {
    detection_mode = (mode > 0) ? 1 : 0;
    ESP_LOGI(TAG, "Detection mode changed to: %s", mode ? "ML" : "SIMPLE");
}

fatigue_level_t get_current_fatigue_level(void) {
    return current_fatigue_level;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Application Starting...");

    // 1. Initialize Non-Volatile Storage (NVS) (required for WiFi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Initialize WiFi using the WiFi Manager component
    wifi_manager_init();

    // 3. Set up sensor configuration
    qtr_config_t qtr_config = {
        #if QTR_LEFT_SENSOR_ACTIVE
            .left_sensor_pins = LEFT_SENSOR_PINS,
        #endif
        #if QTR_RIGHT_SENSOR_ACTIVE
            .right_sensor_pins = RIGHT_SENSOR_PINS,
        #endif
        .emitter_pin = APP_EMITTER_PIN,
        .led_pins = SENSOR_LED_PINS  // Add LED pins
    };

    // 4. Initialize the QTR Sensor component
    ESP_LOGI(TAG, "Initializing QTR Sensor component...");
    ESP_ERROR_CHECK(qtr_sensor_init(&qtr_config));

    // 5. Initialize fatigue detection
    ESP_LOGI(TAG, "Initializing Fatigue Detection...");
    fatigue_detection_init();

    // 6. Calibrate the sensors only if no saved calibration exists
    // Note: The init function already tries to load from NVS
    // We can check by attempting to read - if NVS load failed, we should calibrate
    ESP_LOGI(TAG, "Checking for saved calibration...");
    // For simplicity, we'll check if calibration button is pressed or force first-time calibration
    // In production, you'd check NVS status or add a GPIO button
    // For now, let's skip auto-calibration and let user trigger via web

    // 7. Start web server to visualize sensors
    ESP_LOGI(TAG, "Starting web server...");
    ESP_ERROR_CHECK(start_webserver());

    // Buffers to store the values
#if QTR_LEFT_SENSOR_ACTIVE
    uint16_t left_values[QTR_NUM_SENSORS_PER_ARRAY];
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    uint16_t right_values[QTR_NUM_SENSORS_PER_ARRAY];
#endif

    
#ifdef CONFIG_COLLECT_DATA_ENABLED    
    while (1) {
        // 4. Read the calibrated values
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
        esp_err_t err = qtr_sensor_read_calibrated(left_values, right_values);
#elif QTR_LEFT_SENSOR_ACTIVE
        esp_err_t err = qtr_sensor_read_calibrated(left_values, NULL);
#elif QTR_RIGHT_SENSOR_ACTIVE
        esp_err_t err = qtr_sensor_read_calibrated(NULL, right_values);
#endif

        if (err == ESP_OK) {
            // 5. Visualize the line
            printf("|");
            for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
                uint16_t val = (i < QTR_NUM_SENSORS_PER_ARRAY) ? left_values[i] : right_values[i - QTR_NUM_SENSORS_PER_ARRAY];
#elif QTR_LEFT_SENSOR_ACTIVE
                uint16_t val = left_values[i];
#elif QTR_RIGHT_SENSOR_ACTIVE
                uint16_t val = right_values[i];
#endif
                if (val > 800) {
                    printf("█"); // Strong detection (black)
                } else {
                    printf("o"); // Medium detection (edge/gray)
                }
            }
            printf("|");

            // 6. Get and print the calculated line position
            float line_pos = 0.0f;
            qtr_read_line(&line_pos);
            printf("  Line Position: %+.2f\n", line_pos);

            #if QTR_LEFT_SENSOR_ACTIVE
                // Optional: Print raw values for debugging
                // printf("  LEFT: [ ");
                // for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) { printf("%4u ", left_values[i]); }
                // printf("]\n");
            #endif
            
            fflush(stdout);
                        // Update fatigue detection
            fatigue_level_t fatigue_level = fatigue_detection_update(line_pos);
            
            // Get features
            fatigue_features_t features = fatigue_detection_get_features();
            
            // Log fatigue status
            const char* level_str[] = {"NORMAL", "MILD", "MODERATE"};
            ESP_LOGI(TAG, "Line: %.3f | Fatigue: %s | StdDev: %.3f | Changes: %.0f | Crossings: %.2f Hz", 
                     line_pos, 
                     level_str[fatigue_level],
                     features.line_position_stddev,
                     features.sudden_change_count,
                     features.crossing_frequency);

            // Alarm for moderate fatigue
            if (fatigue_level == FATIGUE_LEVEL_MODERATE) {
                ESP_LOGW(TAG, "⚠️  MODERATE FATIGUE DETECTED! TAKE A BREAK!");
            }
        } else {
            ESP_LOGE("MAIN", "Sensor read error: %s", esp_err_to_name(err));
        }
        // Use the utility function
        print_heap_size();
        vTaskDelay(50 / portTICK_PERIOD_MS); // Slow down the reading
    }
#else
     // Initialize ML model
    ESP_LOGI(TAG, "Initializing ML model...");
    ESP_ERROR_CHECK(ml_fatigue_init());

    fatigue_features_t features = {0};
    
    while (1) {
        // Read sensors
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
        ESP_ERROR_CHECK(qtr_sensor_read_calibrated(left_values, right_values));
        qtr_sensor_update_leds(left_values, right_values);
#elif QTR_LEFT_SENSOR_ACTIVE
        ESP_ERROR_CHECK(qtr_sensor_read_calibrated(left_values, NULL));
        qtr_sensor_update_leds(left_values, NULL);
#elif QTR_RIGHT_SENSOR_ACTIVE
        ESP_ERROR_CHECK(qtr_sensor_read_calibrated(NULL, right_values));
        qtr_sensor_update_leds(NULL, right_values);
#endif
        
        // Get line position
        float line_pos;
        qtr_read_line(&line_pos);
        
        // Get features from rule-based detector
        features = fatigue_detection_get_features();
        
        // ============================================================
        // SLIDING WINDOW FEATURE CALCULATION (12 features)
        // ============================================================
        #define WINDOW_SIZE 10
        
        static float position_history[WINDOW_SIZE] = {0};
        static float left_avg_history[WINDOW_SIZE] = {0};
        static float right_avg_history[WINDOW_SIZE] = {0};
        static int window_idx = 0;
        static int window_count = 0;
        
        // Calculate current averages
        float left_avg = 0, right_avg = 0;
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
        for (int i = 0; i < 4; i++) {
            left_avg += left_values[i];
            right_avg += right_values[i];
        }
        left_avg /= 4.0f;
        right_avg /= 4.0f;
#endif
        float position = (right_avg - left_avg) / 1000.0f;
        
        // Store in history
        float old_position = position_history[window_idx];
        position_history[window_idx] = position;
        left_avg_history[window_idx] = left_avg;
        right_avg_history[window_idx] = right_avg;
        window_idx = (window_idx + 1) % WINDOW_SIZE;
        if (window_count < WINDOW_SIZE) window_count++;
        
        // Calculate windowed statistics
        float pos_sum = 0, left_sum = 0, right_sum = 0;
        float pos_max = -1000, crossing_count = 0;
        float prev_pos = 0;
        
        for (int i = 0; i < window_count; i++) {
            pos_sum += position_history[i];
            left_sum += left_avg_history[i];
            right_sum += right_avg_history[i];
            if (fabsf(position_history[i]) > pos_max) pos_max = fabsf(position_history[i]);
            
            // Count zero crossings
            if (i > 0 && position_history[i] * prev_pos < 0) crossing_count++;
            prev_pos = position_history[i];
        }
        
        float pos_mean = pos_sum / window_count;
        float left_mean = left_sum / window_count;
        float right_mean = right_sum / window_count;
        
        // Calculate std deviations
        float pos_var = 0, left_var = 0, right_var = 0;
        for (int i = 0; i < window_count; i++) {
            pos_var += (position_history[i] - pos_mean) * (position_history[i] - pos_mean);
            left_var += (left_avg_history[i] - left_mean) * (left_avg_history[i] - left_mean);
            right_var += (right_avg_history[i] - right_mean) * (right_avg_history[i] - right_mean);
        }
        float pos_std = sqrtf(pos_var / window_count);
        float left_std = sqrtf(left_var / window_count);
        float right_std = sqrtf(right_var / window_count);
        
        // Total std (across all 8 sensors)
        float total_std = 0;
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
        float sensor_mean = (left_avg + right_avg) / 2.0f;
        for (int i = 0; i < 4; i++) {
            total_std += (left_values[i] - sensor_mean) * (left_values[i] - sensor_mean);
            total_std += (right_values[i] - sensor_mean) * (right_values[i] - sensor_mean);
        }
        total_std = sqrtf(total_std / 8.0f);
#endif
        
        // Position trend (current - oldest in window)
        int oldest_idx = (window_idx + WINDOW_SIZE - window_count) % WINDOW_SIZE;
        float pos_trend = position - position_history[oldest_idx];
        
        // LR diff mean
        float lr_diff_mean = right_mean - left_mean;
        
        // Prepare ML input (12 windowed features)
        ml_input_t ml_input = {
            .position_mean = pos_mean,
            .position_std = pos_std,
            .position_trend = pos_trend,
            .left_mean = left_mean,
            .left_std = left_std,
            .right_mean = right_mean,
            .right_std = right_std,
            .total_std = total_std,
            .lr_diff_mean = lr_diff_mean,
            .crossing_rate = crossing_count,
            .max_deviation = pos_max,
            .left_avg = left_avg
        };
        
        // Simple Fatigue Detection (sensor-based)
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
        fatigue_level_t simple_fatigue = fatigue_detection_update_with_sensors(left_values, right_values);
#else
        fatigue_level_t simple_fatigue = FATIGUE_LEVEL_NORMAL_DRIVING;
#endif
        
        // ML Prediction - only when ML mode is active to avoid delay
        ml_fatigue_level_t ml_prediction = ML_FATIGUE_NORMAL_DRIVING;
        if (detection_mode == 1) {
            ml_prediction = ml_fatigue_predict(&ml_input);
        }
        
        // Update web server with both predictions
        web_server_update_predictions(simple_fatigue, ml_prediction);
        
        // Select based on mode
        if (detection_mode == 0) {
            // Simple mode
            current_fatigue_level = simple_fatigue;
        } else {
            // ML mode
            current_fatigue_level = (fatigue_level_t)ml_prediction;
        }
        
        // Log results - show BOTH predictions, highlight active one
        const char* level_str[] = {"NORMAL", "LANE CHG", "FATIGUE"};
        
        if (detection_mode == 0) {
            // Simple mode active
            ESP_LOGI(TAG, "====== SIMPLE MODE ======");
            ESP_LOGI(TAG, ">>> SIMPLE: %s <<< (ACTIVE)", level_str[simple_fatigue]);
            ESP_LOGI(TAG, "    ML:     %s     (inactive)", level_str[ml_prediction]);
        } else {
            // ML mode active
            ESP_LOGI(TAG, "======== ML MODE ========");
            ESP_LOGI(TAG, "    Simple: %s     (inactive)", level_str[simple_fatigue]);
            ESP_LOGI(TAG, ">>> ML:     %s <<< (ACTIVE)", level_str[ml_prediction]);
        }
        ESP_LOGI(TAG, "Pos: %.2f | Rate: %.2f | Drifts: %lu",
                 features.slalom_score,  // Using as change rate
                 features.slalom_score,
                 (unsigned long)features.lane_departure_duration_ms);  // Using as slow_drift_count
        ESP_LOGI(TAG, "=========================");
        
        // Alarm for fatigue
        if (current_fatigue_level == FATIGUE_LEVEL_FATIGUE) {
            ESP_LOGW(TAG, "🚨 FATIGUE DETECTED! Slow drift pattern!");
        }
        
        vTaskDelay(pdMS_TO_TICKS(250)); // 4Hz
    }
#endif

}
