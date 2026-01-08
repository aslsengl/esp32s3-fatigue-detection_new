#ifndef QTR_SENSOR_H
#define QTR_SENSOR_H

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Set to 1 to enable the left sensor array, 0 to disable.
 */
#define QTR_LEFT_SENSOR_ACTIVE 1

/**
 * @brief Set to 1 to enable the right sensor array, 0 to disable.
 */
#define QTR_RIGHT_SENSOR_ACTIVE 1

/**
 * @brief Number of sensors per array (8 for QTR-8A).
 */
#define QTR_NUM_SENSORS_PER_ARRAY 4

/**
 * @brief LED threshold - LED turns on when sensor value < this threshold
 * Note: This is dynamically calculated from calibration data.
 * Use qtr_sensor_get_threshold() to retrieve the current threshold.
 */
#define QTR_LED_THRESHOLD_DEFAULT 500

/**
 * @brief Total number of sensors.
 */
#if (QTR_LEFT_SENSOR_ACTIVE && QTR_RIGHT_SENSOR_ACTIVE)
    #define QTR_TOTAL_SENSORS (QTR_NUM_SENSORS_PER_ARRAY * 2)
#elif (QTR_LEFT_SENSOR_ACTIVE || QTR_RIGHT_SENSOR_ACTIVE)
    #define QTR_TOTAL_SENSORS QTR_NUM_SENSORS_PER_ARRAY
#else
    #define QTR_TOTAL_SENSORS 0
#endif

/**
 * @brief Configuration struct for initializing the QTR sensor component.
 */
typedef struct {
#if QTR_LEFT_SENSOR_ACTIVE
    const int* left_sensor_pins;  /**< Array of GPIO pin numbers for the left 8 sensors. Only available if QTR_LEFT_SENSOR_ACTIVE is 1. */
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    const int* right_sensor_pins; /**< Array of GPIO pin numbers for the right 8 sensors. Only available if QTR_RIGHT_SENSOR_ACTIVE is 1. */
#endif
    int emitter_pin;              /**< GPIO number of the emitter pin to control sensor LEDs. Use -1 to disable. */
    const int* led_pins;          /**< Array of GPIO pin numbers for 8 indicator LEDs (one per sensor). Use NULL to disable. */
} qtr_config_t;

/**
 * @brief Initializes the QTR sensors (ADC1 and ADC2).
 *
 * This function configures the ADC channels for the pins provided in qtr_config_t.
 * It must be called before other functions.
 *
 * @param config Configuration containing the sensor pins and the LED pin.
 * @return 
 * - ESP_OK: Success
 * - ESP_ERR_INVALID_ARG: If config or pin arrays are NULL
 * - ESP_FAIL: If the ADC driver cannot be initialized
 */
esp_err_t qtr_sensor_init(const qtr_config_t* config);

/**
 * @brief Starts the sensor calibration routine.
 *
 * Reads the sensors for 10 seconds (blocking) to find the min (white) and max (black)
 * values. It turns on the LED pin from the configuration during calibration.
 *
 * @return 
 * - ESP_OK: Success
 * - ESP_ERR_INVALID_STATE: If the component is not initialized (qtr_sensor_init not called)
 */
esp_err_t qtr_sensor_calibrate(void);

/**
 * @brief Reads calibrated values from all sensors (0-1000).
 *
 * 0 = White (maximum reflection)
 * 1000 = Black (minimum reflection)
 *
 * @param[out] left_values An 8-element uint16_t array where the read values will be written.
 * @param[out] right_values An 8-element uint16_t array where the read values will be written.
 * @return 
 * - ESP_OK: Success
 * - ESP_ERR_INVALID_STATE: If the component is not initialized
 * - ESP_ERR_INVALID_ARG: If the output arrays (left_values/right_values) are NULL
 */
esp_err_t qtr_sensor_read_calibrated(uint16_t* left_values, uint16_t* right_values);

/**
 * @brief Reads the sensor values and calculates the line position.
 *
 * This function uses a weighted average of the sensor readings to determine the line's position.
 *
 * @param[out] line_position Pointer to a float where the calculated line position will be stored.
 *                           The range is typically -1.0 (far left) to +1.0 (far right).
 *                           If the line is not detected, this will be 0.
 * @return
 * - ESP_OK: Success
 * - ESP_ERR_INVALID_STATE: If the component is not initialized.
 */
esp_err_t qtr_read_line(float* line_position);

/**
 * @brief Saves the current sensor calibration data to Non-Volatile Storage (NVS).
 *
 * @return
 * - ESP_OK: Success
 * - ESP_ERR_NVS_BASE: If there is an error with the NVS operation.
 * - ESP_ERR_INVALID_STATE: If the component is not initialized.
 */
esp_err_t qtr_sensor_save_calibration_to_nvs(void);

/**
 * @brief Loads sensor calibration data from Non-Volatile Storage (NVS).
 *
 * @return
 * - ESP_OK: If calibration data was successfully loaded.
 * - ESP_ERR_NVS_NOT_FOUND: If no calibration data is found in NVS.
 * - ESP_ERR_NVS_BASE: If there is an error with the NVS operation.
 */
esp_err_t qtr_sensor_load_calibration_from_nvs(void);

/**
 * @brief Performs a "Knight Rider" style animation on the sensor LEDs.
 *
 * This is a blocking function that will animate the LEDs for a short period.
 *
 * @return ESP_OK on success.
 */
esp_err_t qtr_knight_rider_effect(void);

/**
 * @brief Gets the dynamic threshold calculated from calibration data.
 *
 * The threshold is calculated as the midpoint between average min and max values.
 * This is used for LED control and line detection.
 *
 * @return uint16_t The calculated threshold (0-1000 range)
 */
uint16_t qtr_sensor_get_threshold(void);

/**
 * @brief Gets the left sensors threshold.
 *
 * @return uint16_t The left threshold (0-1000 range)
 */
uint16_t qtr_sensor_get_left_threshold(void);

/**
 * @brief Gets the right sensors threshold.
 *
 * @return uint16_t The right threshold (0-1000 range)
 */
uint16_t qtr_sensor_get_right_threshold(void);

/**
 * @brief Starts calibration in a separate FreeRTOS task (non-blocking).
 *
 * This function is useful for triggering calibration from web interface.
 * The calibration runs in the background and saves results to NVS when complete.
 *
 * @return ESP_OK if task is created successfully, ESP_FAIL otherwise.
 */
esp_err_t qtr_sensor_start_calibration_async(void);

/**
 * @brief Checks if calibration is currently in progress.
 *
 * @return true if calibration is running, false otherwise.
 */
bool qtr_sensor_is_calibrating(void);

/**
 * @brief Updates sensor LEDs based on current readings.
 * 
 * LED turns ON when sensor reads LOW value (white surface).
 * LED turns OFF when sensor reads HIGH value (black/line).
 * Uses calibration threshold to determine on/off state.
 * 
 * @param left_values Left sensor array values (can be NULL)
 * @param right_values Right sensor array values (can be NULL)
 */
void qtr_sensor_update_leds(uint16_t* left_values, uint16_t* right_values);

#endif // QTR_SENSOR_H

