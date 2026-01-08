#include <string.h>
#include "qtr_sensor.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <driver/gpio.h>
#include <esp_adc/adc_oneshot.h>
#include "nvs.h"

static const char *TAG = "qtr_sensor";

// NVS Constants
#define NVS_NAMESPACE "qtr_cal"
#define NVS_KEY_MIN "cal_min"
#define NVS_KEY_MAX "cal_max"
#define NVS_KEY_THRESHOLD "cal_thresh"


// --- Component-Internal (Static) Global Variables ---
static adc_oneshot_unit_handle_t adc1_handle;
static adc_oneshot_unit_handle_t adc2_handle;

static adc_unit_t sensor_units[QTR_TOTAL_SENSORS];
static adc_channel_t sensor_channels[QTR_TOTAL_SENSORS];

// Calibration values (0-4095 for 12-bit ADC)
// Initialize with default full range. This allows read_calibrated to work without running calibrate().
static uint16_t cal_min[QTR_TOTAL_SENSORS] = {0};
static uint16_t cal_max[QTR_TOTAL_SENSORS] = {[0 ... (QTR_TOTAL_SENSORS - 1)] = 4095};

static int emitter_pin = -1; // Emitter pin for controlling sensor LEDs
static int led_pins[QTR_TOTAL_SENSORS] = {-1}; // LED pins for each sensor (8 total)
static bool led_enabled = false; // Flag to check if LEDs are configured
static bool is_initialized = false;
static uint16_t cal_threshold = QTR_LED_THRESHOLD_DEFAULT; // Dynamic threshold from calibration
static uint16_t cal_threshold_left = QTR_LED_THRESHOLD_DEFAULT; // Left sensors threshold
static uint16_t cal_threshold_right = QTR_LED_THRESHOLD_DEFAULT; // Right sensors threshold
static bool is_calibrating = false; // Calibration in progress flag
static bool stop_led_effect = false; // Flag to stop LED effect

/**
 * @brief Internal function: Scales a single raw ADC value to the 0-1000 range
 */
static uint16_t scale_value(int raw_value, int sensor_index)
{
    uint16_t scaled_value = 0;
    uint16_t range = cal_max[sensor_index] - cal_min[sensor_index];

    // Clamp the value to the calibration range
    if (raw_value < cal_min[sensor_index]) {
        raw_value = cal_min[sensor_index];
    } else if (raw_value > cal_max[sensor_index]) {
        raw_value = cal_max[sensor_index];
    }

    // Prevent division by zero and scale the value
    if (range > 0) {
        // Note: We multiply by 1000.0 first to avoid losing precision in integer division
        scaled_value = (uint16_t)(((double)(raw_value - cal_min[sensor_index]) * 1000.0) / range);
    }
    
    // White = 0 (low voltage), Black = 1000 (high voltage)
    return scaled_value;
}

// LED effect task function
static void led_effect_task(void* param)
{
    while (!stop_led_effect) {
        // Forward
        for (int i = 0; i < QTR_TOTAL_SENSORS && !stop_led_effect; i++) {
            gpio_set_level(led_pins[i], 1);
            vTaskDelay(pdMS_TO_TICKS(50));
            gpio_set_level(led_pins[i], 0);
        }
        // Backward
        for (int i = QTR_TOTAL_SENSORS - 2; i > 0 && !stop_led_effect; i--) {
            gpio_set_level(led_pins[i], 1);
            vTaskDelay(pdMS_TO_TICKS(50));
            gpio_set_level(led_pins[i], 0);
        }
    }
    // Turn all LEDs back on
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        gpio_set_level(led_pins[i], 1);
    }
    vTaskDelete(NULL);
}


// --- Interface Functions ---

esp_err_t qtr_sensor_init(const qtr_config_t* config)
{
    if (!config) {
        ESP_LOGE(TAG, "Config is NULL.");
        return ESP_ERR_INVALID_ARG;
    }
#if QTR_LEFT_SENSOR_ACTIVE
    if (!config->left_sensor_pins) { ESP_LOGE(TAG, "Left sensor pins array is NULL."); return ESP_ERR_INVALID_ARG; }
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    if (!config->right_sensor_pins) { ESP_LOGE(TAG, "Right sensor pins array is NULL."); return ESP_ERR_INVALID_ARG; }
#endif
    
    emitter_pin = config->emitter_pin;

    // Initialize emitter pin if valid
    if (emitter_pin != -1) {
        gpio_reset_pin(emitter_pin);
        gpio_set_direction(emitter_pin, GPIO_MODE_OUTPUT);
        gpio_set_level(emitter_pin, 0); // Start with LEDs off
        ESP_LOGI(TAG, "Emitter pin configured on GPIO %d", emitter_pin);
    }

    // Initialize LED pins if provided
    if (config->led_pins != NULL) {
        led_enabled = true;
        for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
            led_pins[i] = config->led_pins[i];
            gpio_reset_pin(led_pins[i]);
            gpio_set_direction(led_pins[i], GPIO_MODE_OUTPUT);
            gpio_set_level(led_pins[i], 1); // Turn ON at startup
            ESP_LOGI(TAG, "LED %d configured on GPIO %d (ON at startup)", i, led_pins[i]);
        }
    } else {
        led_enabled = false;
        ESP_LOGI(TAG, "No LED pins configured");
    }

    // 1. Initialize ADC Units
    adc_oneshot_unit_init_cfg_t init_config1 = {.unit_id = ADC_UNIT_1};
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    adc_oneshot_unit_init_cfg_t init_config2 = {.unit_id = ADC_UNIT_2};
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config2, &adc2_handle));

    // 2. Configure ADC Channels
    adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,     // To read the full 0-3.3V (or ~3.1V) range
        .bitwidth = ADC_BITWIDTH_12 // 12-bit (0-4095) for ESP32-S3
    };

#if QTR_LEFT_SENSOR_ACTIVE
    // Left sensor pins (ADC1)
    for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) {
        int pin = config->left_sensor_pins[i];
        ESP_ERROR_CHECK(adc_oneshot_io_to_channel(pin, &sensor_units[i], &sensor_channels[i]));
        ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, sensor_channels[i], &channel_config));
    }
#endif

#if QTR_RIGHT_SENSOR_ACTIVE
    // Right sensor pins (also use ADC1)
    for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) {
        int pin = config->right_sensor_pins[i];
        #if QTR_LEFT_SENSOR_ACTIVE
            int index = i + QTR_NUM_SENSORS_PER_ARRAY;
        #else
            int index = i;
        #endif
        ESP_ERROR_CHECK(adc_oneshot_io_to_channel(pin, &sensor_units[index], &sensor_channels[index]));
        // Use ADC1 for right sensors as well
        ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, sensor_channels[index], &channel_config));
    }
#endif
    ESP_LOGI(TAG, "QTR Sensor component initialized with %d ADC channels.", QTR_TOTAL_SENSORS);
    is_initialized = true;

    // Try to load calibration data from NVS
    esp_err_t load_err = qtr_sensor_load_calibration_from_nvs();
    if (load_err == ESP_OK) {
        ESP_LOGI(TAG, "Successfully loaded calibration data from NVS.");
    } else if (load_err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG, "No calibration data found in NVS. Please calibrate the sensor.");
    } else {
        ESP_LOGE(TAG, "Error loading calibration data from NVS: %s", esp_err_to_name(load_err));
    }
    
    return ESP_OK;
}

esp_err_t qtr_sensor_calibrate(void)
{
    if (!is_initialized) {
        ESP_LOGE(TAG, "Component not initialized. Call qtr_sensor_init first.");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "--- Starting Calibration (10s) ---");
    ESP_LOGI(TAG, "Please move the vehicle over the track (black and white)...");
    
    // Start Knight Rider effect in background if LEDs are enabled
    stop_led_effect = false;
    TaskHandle_t led_task_handle = NULL;
    if (led_enabled) {
        xTaskCreate(
            led_effect_task,
            "knight_rider",
            2048,
            NULL,
            5,
            &led_task_handle
        );
    }


    // Set min values to maximum, max values to minimum
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        cal_min[i] = 4095;
        cal_max[i] = 0;
    }

    int raw_value;
    uint32_t start_time = esp_log_timestamp();
    while (esp_log_timestamp() - start_time < 10000) { // 10000 ms = 10 seconds
        // Turn on emitter
        if (emitter_pin != -1) gpio_set_level(emitter_pin, 1);
        vTaskDelay(1 / portTICK_PERIOD_MS); // Small delay for LEDs to stabilize

        for (int j = 0; j < QTR_TOTAL_SENSORS; j++) {
            adc_oneshot_unit_handle_t handle = (sensor_units[j] == ADC_UNIT_1) ? adc1_handle : adc2_handle;
            ESP_ERROR_CHECK(adc_oneshot_read(handle, sensor_channels[j], &raw_value));
            
            if (raw_value < cal_min[j]) cal_min[j] = raw_value;
            if (raw_value > cal_max[j]) cal_max[j] = raw_value;
        }

        // Turn off emitter
        if (emitter_pin != -1) gpio_set_level(emitter_pin, 0);
        
        vTaskDelay(25 / portTICK_PERIOD_MS);
    }

    ESP_LOGI(TAG, "--- Calibration Complete ---");
    
    // Stop LED effect
    stop_led_effect = true;
    vTaskDelay(pdMS_TO_TICKS(200)); // Wait for LED task to finish

    // Calculate dynamic threshold for LEFT sensors (0-3)
    uint32_t left_min_sum = 0, left_max_sum = 0;
    for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) {
        left_min_sum += cal_min[i];
        left_max_sum += cal_max[i];
    }
    uint16_t left_avg_min = left_min_sum / QTR_NUM_SENSORS_PER_ARRAY;
    uint16_t left_avg_max = left_max_sum / QTR_NUM_SENSORS_PER_ARRAY;
    uint16_t left_raw_threshold = (left_avg_min + left_avg_max) / 2;
    cal_threshold_left = (uint16_t)(((double)(left_raw_threshold - left_avg_min) * 1000.0) / (left_avg_max - left_avg_min));
    
    // Calculate dynamic threshold for RIGHT sensors (4-7)
    uint32_t right_min_sum = 0, right_max_sum = 0;
    for (int i = QTR_NUM_SENSORS_PER_ARRAY; i < QTR_TOTAL_SENSORS; i++) {
        right_min_sum += cal_min[i];
        right_max_sum += cal_max[i];
    }
    uint16_t right_avg_min = right_min_sum / QTR_NUM_SENSORS_PER_ARRAY;
    uint16_t right_avg_max = right_max_sum / QTR_NUM_SENSORS_PER_ARRAY;
    uint16_t right_raw_threshold = (right_avg_min + right_avg_max) / 2;
    cal_threshold_right = (uint16_t)(((double)(right_raw_threshold - right_avg_min) * 1000.0) / (right_avg_max - right_avg_min));
    
    // Overall threshold (average of both)
    cal_threshold = (cal_threshold_left + cal_threshold_right) / 2;
    
    ESP_LOGI(TAG, "Left threshold: %u, Right threshold: %u, Overall: %u", 
             cal_threshold_left, cal_threshold_right, cal_threshold);

    // Print calibration results for debugging
    printf("CAL_MIN: [ ");
    for(int i=0; i<QTR_TOTAL_SENSORS; i++) { printf("%u\t", cal_min[i]); }
    printf("]\nCAL_MAX: [ ");
    for(int i=0; i<QTR_TOTAL_SENSORS; i++) { printf("%u\t", cal_max[i]); }
    printf("]\n");

    // Save the new calibration data to NVS
    esp_err_t save_err = qtr_sensor_save_calibration_to_nvs();
    if (save_err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save calibration data to NVS: %s", esp_err_to_name(save_err));
    } else {
        ESP_LOGI(TAG, "Successfully saved calibration data to NVS.");
    }

    return ESP_OK;
}

esp_err_t qtr_sensor_read_calibrated(uint16_t* left_values, uint16_t* right_values)
{
    if (!is_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
#if QTR_LEFT_SENSOR_ACTIVE
    if (!left_values) { return ESP_ERR_INVALID_ARG; }
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    if (!right_values) { return ESP_ERR_INVALID_ARG; }
#endif

    // Turn on emitter
    if (emitter_pin != -1) gpio_set_level(emitter_pin, 1);
    vTaskDelay(1 / portTICK_PERIOD_MS); // Small delay for LEDs to stabilize

    int raw_value;
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        adc_oneshot_unit_handle_t handle = (sensor_units[i] == ADC_UNIT_1) ? adc1_handle : adc2_handle;
        adc_oneshot_read(handle, sensor_channels[i], &raw_value);

        uint16_t scaled = scale_value(raw_value, i);

#if QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE
        if (i < QTR_NUM_SENSORS_PER_ARRAY) {
            left_values[i] = scaled;
        } else {
            right_values[i - QTR_NUM_SENSORS_PER_ARRAY] = scaled;
        }
#elif QTR_LEFT_SENSOR_ACTIVE
        left_values[i] = scaled;
        
        // Update LED state based on sensor value with dynamic threshold
        if (led_enabled && i < QTR_TOTAL_SENSORS) {
            // Determine which threshold to use
            uint16_t threshold = (i < QTR_NUM_SENSORS_PER_ARRAY) ? cal_threshold_left : cal_threshold_right;
            // LED ON if sensor value < threshold (NOT detecting line - on white)
            gpio_set_level(led_pins[i], (scaled < threshold) ? 1 : 0);
        }
#elif QTR_RIGHT_SENSOR_ACTIVE
        right_values[i] = scaled;
#else
        return ESP_ERR_INVALID_ARG;
#endif
    }

    // Turn off emitter
    if (emitter_pin != -1) gpio_set_level(emitter_pin, 0);

    return ESP_OK;
}

esp_err_t qtr_read_line(float* line_position)
{
    if (!is_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t sensor_values[QTR_TOTAL_SENSORS];
    long avg = 0;
    long sum = 0;
    bool on_line = false;

#if QTR_LEFT_SENSOR_ACTIVE
    qtr_sensor_read_calibrated(sensor_values, NULL);
#elif QTR_RIGHT_SENSOR_ACTIVE
    qtr_sensor_read_calibrated(NULL, sensor_values);
#else
    return ESP_OK; // No sensors active
#endif
    // Turn on emitter
    if (emitter_pin != -1) gpio_set_level(emitter_pin, 1);
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        uint16_t value = sensor_values[i];

        // Consider values above a threshold (e.g., 250) as being on the line
        if (value > 250) {
            on_line = true;
        }

        // Only use values above a lower threshold for the weighted average
        if (value > 50) {
            // Calculate weighted average: (sensor_index * 1000 * value)
            // Sensor indices are from 0 to (N-1), so we multiply by 1000
            avg += (long)value * (i * 1000);
            sum += value;
        }
    }

    if (!on_line) {
        *line_position = 0.0f; // Or a special value indicating line is lost
    } else {
        // Normalize the position to be between -1.0 and 1.0
        // Center position is (QTR_TOTAL_SENSORS - 1) / 2.0
        float center = (QTR_TOTAL_SENSORS - 1) / 2.0;
        float current_pos = (float)avg / sum / 1000.0;
        *line_position = (current_pos - center) / center;
    }

    return ESP_OK;
}

esp_err_t qtr_sensor_save_calibration_to_nvs(void) {
    if (!is_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error opening NVS handle: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_blob(nvs_handle, NVS_KEY_MIN, cal_min, sizeof(cal_min));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write cal_min to NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }

    err = nvs_set_blob(nvs_handle, NVS_KEY_MAX, cal_max, sizeof(cal_max));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write cal_max to NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }

    err = nvs_set_u16(nvs_handle, NVS_KEY_THRESHOLD, cal_threshold);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write threshold to NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }
    
    err = nvs_set_u16(nvs_handle, "cal_thresh_l", cal_threshold_left);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write left threshold to NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }
    
    err = nvs_set_u16(nvs_handle, "cal_thresh_r", cal_threshold_right);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write right threshold to NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }

    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to commit NVS changes: %s", esp_err_to_name(err));
    }

cleanup:
    nvs_close(nvs_handle);
    return err;
}

esp_err_t qtr_sensor_load_calibration_from_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            // This is okay, means it's the first run
        } else {
            ESP_LOGE(TAG, "Error opening NVS handle: %s", esp_err_to_name(err));
        }
        return err;
    }

    size_t required_size = sizeof(cal_min);
    err = nvs_get_blob(nvs_handle, NVS_KEY_MIN, cal_min, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read cal_min from NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }

    required_size = sizeof(cal_max);
    err = nvs_get_blob(nvs_handle, NVS_KEY_MAX, cal_max, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read cal_max from NVS: %s", esp_err_to_name(err));
        goto cleanup;
    }

    err = nvs_get_u16(nvs_handle, NVS_KEY_THRESHOLD, &cal_threshold);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read threshold from NVS, using default: %s", esp_err_to_name(err));
        cal_threshold = QTR_LED_THRESHOLD_DEFAULT;
        err = ESP_OK; // Don't fail if only threshold is missing
    } else {
        ESP_LOGI(TAG, "Loaded threshold from NVS: %u", cal_threshold);
    }
    
    // Load left threshold
    err = nvs_get_u16(nvs_handle, "cal_thresh_l", &cal_threshold_left);
    if (err != ESP_OK) {
        cal_threshold_left = QTR_LED_THRESHOLD_DEFAULT;
    }
    
    // Load right threshold
    err = nvs_get_u16(nvs_handle, "cal_thresh_r", &cal_threshold_right);
    if (err != ESP_OK) {
        cal_threshold_right = QTR_LED_THRESHOLD_DEFAULT;
    }
    
    ESP_LOGI(TAG, "Thresholds - Left: %u, Right: %u, Overall: %u", 
             cal_threshold_left, cal_threshold_right, cal_threshold);
    err = ESP_OK;

cleanup:
    nvs_close(nvs_handle);
    return err;
}

esp_err_t qtr_knight_rider_effect(void) {
    if (!led_enabled) {
        ESP_LOGW(TAG, "Knight Rider effect called, but LEDs are not configured.");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Starting Knight Rider LED effect.");

    // Turn all LEDs off initially
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        gpio_set_level(led_pins[i], 0);
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    // Two full cycles of the animation
    for (int cycle = 0; cycle < 2; cycle++) {
        // Forward
        for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
            gpio_set_level(led_pins[i], 1);
            vTaskDelay(pdMS_TO_TICKS(50));
            gpio_set_level(led_pins[i], 0);
        }
        // Backward
        for (int i = QTR_TOTAL_SENSORS - 2; i > 0; i--) {
            gpio_set_level(led_pins[i], 1);
            vTaskDelay(pdMS_TO_TICKS(50));
            gpio_set_level(led_pins[i], 0);
        }
    }
    
    // Turn all LEDs back on as they were
    for (int i = 0; i < QTR_TOTAL_SENSORS; i++) {
        gpio_set_level(led_pins[i], 1);
    }

    ESP_LOGI(TAG, "Knight Rider LED effect finished.");
    return ESP_OK;
}

uint16_t qtr_sensor_get_threshold(void) {
    return cal_threshold;
}

uint16_t qtr_sensor_get_left_threshold(void) {
    return cal_threshold_left;
}

uint16_t qtr_sensor_get_right_threshold(void) {
    return cal_threshold_right;
}

// Calibration task for async operation
static void calibration_task(void *pvParameters) {
    is_calibrating = true;
    ESP_LOGI(TAG, "Async calibration started");
    
    esp_err_t result = qtr_sensor_calibrate();
    
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Async calibration completed successfully");
    } else {
        ESP_LOGE(TAG, "Async calibration failed: %s", esp_err_to_name(result));
    }
    
    is_calibrating = false;
    vTaskDelete(NULL);
}

esp_err_t qtr_sensor_start_calibration_async(void) {
    if (is_calibrating) {
        ESP_LOGW(TAG, "Calibration already in progress");
        return ESP_ERR_INVALID_STATE;
    }
    
    BaseType_t result = xTaskCreate(
        calibration_task,
        "qtr_calibration",
        4096,
        NULL,
        5,
        NULL
    );
    
    if (result != pdPASS) {
        ESP_LOGE(TAG, "Failed to create calibration task");
        return ESP_FAIL;
    }
    
    return ESP_OK;
}

bool qtr_sensor_is_calibrating(void) {
    return is_calibrating;
}

void qtr_sensor_update_leds(uint16_t* left_values, uint16_t* right_values) {
    if (!led_enabled) return;
    
    // Left sensors (0-3): LED ON when sensor value < threshold (white surface)
#if QTR_LEFT_SENSOR_ACTIVE
    if (left_values) {
        for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) {
            // LED ON (1) when sensor sees white (low value), OFF (0) when sees black (high value)
            bool on_white = (left_values[i] < cal_threshold_left);
            gpio_set_level(led_pins[i], on_white ? 1 : 0);
        }
    }
#endif

    // Right sensors (4-7): LED ON when sensor value < threshold (white surface)
#if QTR_RIGHT_SENSOR_ACTIVE
    if (right_values) {
        for (int i = 0; i < QTR_NUM_SENSORS_PER_ARRAY; i++) {
            int led_idx = i + QTR_NUM_SENSORS_PER_ARRAY;
            bool on_white = (right_values[i] < cal_threshold_right);
            gpio_set_level(led_pins[led_idx], on_white ? 1 : 0);
        }
    }
#endif
}
