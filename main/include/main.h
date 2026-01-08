#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>
#include "fatigue_detection.h"

// Get current detection mode (0 = Simple, 1 = ML)
uint8_t get_detection_mode(void);

// Set detection mode (0 = Simple, 1 = ML)
void set_detection_mode(uint8_t mode);

// Get current fatigue level
fatigue_level_t get_current_fatigue_level(void);

#endif // MAIN_H
