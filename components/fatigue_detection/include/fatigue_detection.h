#ifndef FATIGUE_DETECTION_H
#define FATIGUE_DETECTION_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Simple detection features based on position change rate
 * 
 * NORMAL_DRIVING: Stable position, low rate
 * LANE_CHANGE: Fast rate (intentional maneuver)
 * FATIGUE: Slow rate while drifting (drowsy)
 */
typedef struct {
    // Core metrics
    float position;           // Current position: -1.0 (left) to +1.0 (right)
    float rate;               // Position change rate per second
    uint16_t drift_count;     // Number of slow drifts detected
    
    // Legacy fields for compatibility
    uint16_t lane_departure_count;
    uint32_t lane_departure_duration_ms;
    bool currently_outside_lane;
    uint8_t departure_side;
    float slalom_score;       // Used as rate for web display
    uint16_t lane_crossing_count;
    float line_position_mean;
} fatigue_features_t;

/**
 * @brief Driver state labels (3-class system)
 */
typedef enum {
    FATIGUE_LEVEL_NORMAL_DRIVING = 0,  // Stable driving, low rate
    FATIGUE_LEVEL_LANE_CHANGE = 1,     // Fast rate - intentional maneuver
    FATIGUE_LEVEL_FATIGUE = 2,         // Slow rate while drifting - drowsy
} fatigue_level_t;

/**
 * @brief Initialize fatigue detection
 */
void fatigue_detection_init(void);

/**
 * @brief Update with sensor values
 * @param left_sensors Left 4 sensors (0-1000)
 * @param right_sensors Right 4 sensors (0-1000)
 * @return Current driver state
 */
fatigue_level_t fatigue_detection_update_with_sensors(uint16_t *left_sensors, uint16_t *right_sensors);

/**
 * @brief Legacy update function
 */
fatigue_level_t fatigue_detection_update(float line_pos);

/**
 * @brief Get current features
 */
fatigue_features_t fatigue_detection_get_features(void);

/**
 * @brief Reset statistics
 */
void fatigue_detection_reset(void);

#endif // FATIGUE_DETECTION_H