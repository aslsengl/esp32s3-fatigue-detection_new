#ifndef FATIGUE_DETECTION_ML_H
#define FATIGUE_DETECTION_ML_H

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief ML model driver state prediction (3-class)
 */
typedef enum {
    ML_FATIGUE_NORMAL_DRIVING = 0,
    ML_FATIGUE_LANE_CHANGE = 1,
    ML_FATIGUE_FATIGUE = 2
} ml_fatigue_level_t;

/**
 * @brief Model için input features (12 windowed features)
 * 
 * Zaman pencereli özellikler (son 10 örnek üzerinden):
 * 1. position_mean     - Ortalama pozisyon
 * 2. position_std      - Pozisyon standart sapması
 * 3. position_trend    - Pozisyon değişim trendi
 * 4. left_mean         - Sol sensör ortalaması
 * 5. left_std          - Sol sensör std
 * 6. right_mean        - Sağ sensör ortalaması
 * 7. right_std         - Sağ sensör std
 * 8. total_std         - Toplam sensör std
 * 9. lr_diff_mean      - Sol-sağ fark ortalaması
 * 10. crossing_rate    - Merkez geçiş oranı
 * 11. max_deviation    - Maksimum sapma
 * 12. left_avg         - Anlık sol ortalama
 */
typedef struct {
    float position_mean;
    float position_std;
    float position_trend;
    float left_mean;
    float left_std;
    float right_mean;
    float right_std;
    float total_std;
    float lr_diff_mean;
    float crossing_rate;
    float max_deviation;
    float left_avg;
} ml_input_t;

/**
 * @brief TensorFlow Lite model'i başlat
 */
esp_err_t ml_fatigue_init(void);

/**
 * @brief Model inference yap
 */
ml_fatigue_level_t ml_fatigue_predict(const ml_input_t* input);

/**
 * @brief Modeli temizle
 */
void ml_fatigue_deinit(void);

#ifdef __cplusplus
}
#endif

#endif // FATIGUE_DETECTION_ML_H
