#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "fatigue_detection.h"

static const char *TAG = "FATIGUE";

// ============================================================================
// CONFIGURATION - Position Change Detection
// ============================================================================
// NORMAL: Position stable near center
// LANE_CHANGE: Position changing quickly (any direction)
// FATIGUE: Position changing slowly while off-center

#define FAST_CHANGE_THRESHOLD 0.05f   // >0.05 change per sample = fast
#define SLOW_CHANGE_THRESHOLD 0.01f   // <0.01 change but off-center = slow drift
#define CENTER_THRESHOLD 0.08f        // Position < this = considered centered
#define DRIFT_RESET_TIME_MS 5000

#define HISTORY_SIZE 5

// ============================================================================
// STATE
// ============================================================================
static float position_history[HISTORY_SIZE];
static uint8_t hist_idx = 0;
static uint8_t hist_count = 0;

static float current_position = 0.0f;
static float prev_position = 0.0f;
static float instant_change = 0.0f;
static uint16_t drift_count = 0;
static uint32_t last_normal_time = 0;

static fatigue_features_t features = {0};

// ============================================================================
// HELPERS
// ============================================================================
static uint16_t avg4(uint16_t *s) {
    return (s[0] + s[1] + s[2] + s[3]) / 4;
}

static float calc_position(uint16_t *left, uint16_t *right) {
    float l = avg4(left);
    float r = avg4(right);
    float pos = (r - l) / 1000.0f;
    if (pos > 1.0f) pos = 1.0f;
    if (pos < -1.0f) pos = -1.0f;
    return pos;
}

// ============================================================================
// PUBLIC
// ============================================================================
void fatigue_detection_init(void) {
    memset(position_history, 0, sizeof(position_history));
    hist_idx = 0;
    hist_count = 0;
    current_position = 0.0f;
    prev_position = 0.0f;
    instant_change = 0.0f;
    drift_count = 0;
    last_normal_time = 0;
    memset(&features, 0, sizeof(features));
    
    ESP_LOGI(TAG, "Init: FAST>%.2f SLOW<%.2f CENTER<%.2f", 
             FAST_CHANGE_THRESHOLD, SLOW_CHANGE_THRESHOLD, CENTER_THRESHOLD);
}

fatigue_level_t fatigue_detection_update_with_sensors(uint16_t *left, uint16_t *right) {
    uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
    
    // Calculate position
    prev_position = current_position;
    current_position = calc_position(left, right);
    
    // Instant change (per sample)
    instant_change = fabsf(current_position - prev_position);
    
    // Add to history for smoothing
    position_history[hist_idx] = current_position;
    hist_idx = (hist_idx + 1) % HISTORY_SIZE;
    if (hist_count < HISTORY_SIZE) hist_count++;
    
    // Check if centered
    bool is_centered = fabsf(current_position) < CENTER_THRESHOLD;
    
    // Determine state
    fatigue_level_t level = FATIGUE_LEVEL_NORMAL_DRIVING;
    
    if (instant_change >= FAST_CHANGE_THRESHOLD) {
        // Fast movement = lane change
        level = FATIGUE_LEVEL_LANE_CHANGE;
    } else if (!is_centered) {
        // Off center (slow movement or stationary) = fatigue/drift
        level = FATIGUE_LEVEL_FATIGUE;
        if (instant_change < SLOW_CHANGE_THRESHOLD) {
            drift_count++;  // Count slow drifts
        }
    }
    // Else: either centered or no movement = NORMAL
    
    // Reset drift after normal period
    if (level == FATIGUE_LEVEL_NORMAL_DRIVING) {
        if (last_normal_time == 0) {
            last_normal_time = now;
        } else if ((now - last_normal_time) > DRIFT_RESET_TIME_MS && drift_count > 0) {
            drift_count = 0;
            ESP_LOGI(TAG, "Drift reset");
        }
    } else {
        last_normal_time = 0;
    }
    
    // Update features
    features.position = current_position;
    features.rate = instant_change;
    features.drift_count = drift_count;
    features.slalom_score = instant_change;
    features.lane_departure_duration_ms = drift_count;
    features.currently_outside_lane = !is_centered;
    features.departure_side = (current_position < -0.1f) ? 1 : (current_position > 0.1f) ? 2 : 0;
    
    // Log
    const char* state[] = {"NORMAL", "LANE_CHG", "FATIGUE"};
    ESP_LOGI(TAG, "Pos:%.2f Chg:%.3f Dft:%d -> %s",
             current_position, instant_change, drift_count, state[level]);
    
    return level;
}

fatigue_level_t fatigue_detection_update(float line_pos) {
    features.line_position_mean = line_pos;
    return FATIGUE_LEVEL_NORMAL_DRIVING;
}

fatigue_features_t fatigue_detection_get_features(void) {
    return features;
}

void fatigue_detection_reset(void) {
    memset(&features, 0, sizeof(features));
    memset(position_history, 0, sizeof(position_history));
    hist_count = 0;
    hist_idx = 0;
    drift_count = 0;
    last_normal_time = 0;
    current_position = 0.0f;
    prev_position = 0.0f;
    instant_change = 0.0f;
    ESP_LOGI(TAG, "Reset");
}