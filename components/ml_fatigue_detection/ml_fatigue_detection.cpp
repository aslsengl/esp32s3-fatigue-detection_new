#include "ml_fatigue_detection.h"
#include "model_data.h"
#include "esp_log.h"

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"

// C linkage for C compatibility
extern "C" {

static const char *TAG = "ML_FATIGUE";

// TFLite globals
static const tflite::Model* model = nullptr;
static tflite::MicroInterpreter* interpreter = nullptr;
static TfLiteTensor* input_tensor = nullptr;
static TfLiteTensor* output_tensor = nullptr;

// Memory arena for TFLite
constexpr int kTensorArenaSize = 10 * 1024; // 10KB
static uint8_t tensor_arena[kTensorArenaSize];

// Scaler parameters for 12 features (will be updated after new training)
// 8 sensors + 4 calculated features
static const float scaler_mean[12] = {
    // s0-s7 (placeholder values - update after training)
    500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f,
    // lane_dep_count, lane_dep_dur, slalom_score, lane_cross_count
    0.0f, 0.0f, 0.0f, 0.0f
};

static const float scaler_scale[12] = {
    // s0-s7 (placeholder values - update after training)
    500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f, 500.0f,
    // lane_dep_count, lane_dep_dur, slalom_score, lane_cross_count
    1.0f, 1000.0f, 1.0f, 1.0f
};

esp_err_t ml_fatigue_init(void)
{
    ESP_LOGI(TAG, "Initializing TensorFlow Lite Micro...");

    // Load model
    model = tflite::GetModel(fatigue_model_tflite);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        ESP_LOGE(TAG, "Model schema version mismatch!");
        return ESP_FAIL;
    }

    // Setup ops resolver (add only ops used in your model)
    static tflite::MicroMutableOpResolver<5> resolver;
    resolver.AddFullyConnected();
    resolver.AddSoftmax();
    resolver.AddRelu();
    resolver.AddQuantize();
    resolver.AddDequantize();

    // Build interpreter
    static tflite::MicroInterpreter static_interpreter(
        model, resolver, tensor_arena, kTensorArenaSize
    );
    interpreter = &static_interpreter;

    // Allocate tensors
    TfLiteStatus allocate_status = interpreter->AllocateTensors();
    if (allocate_status != kTfLiteOk) {
        ESP_LOGE(TAG, "AllocateTensors() failed!");
        return ESP_FAIL;
    }

    // Get input/output tensors
    input_tensor = interpreter->input(0);
    output_tensor = interpreter->output(0);

    ESP_LOGI(TAG, "Model loaded successfully!");
    ESP_LOGI(TAG, "Input shape: [%d, %d]", input_tensor->dims->size, input_tensor->dims->data[1]);
    ESP_LOGI(TAG, "Output shape: [%d, %d]", output_tensor->dims->size, output_tensor->dims->data[1]);
    ESP_LOGI(TAG, "Arena used: %d / %d bytes", interpreter->arena_used_bytes(), kTensorArenaSize);

    return ESP_OK;
}

ml_fatigue_level_t ml_fatigue_predict(const ml_input_t* input)
{
    if (!interpreter || !input_tensor || !output_tensor) {
        ESP_LOGE(TAG, "Model not initialized!");
        return ML_FATIGUE_NORMAL_DRIVING;
    }

    // Get quantization parameters
    float input_scale = input_tensor->params.scale;
    int input_zero_point = input_tensor->params.zero_point;

    // Normalize input features (12 windowed features)
    float normalized[12];
    
    // Extract features in same order as training
    float features[12] = {
        input->position_mean,
        input->position_std,
        input->position_trend,
        input->left_mean,
        input->left_std,
        input->right_mean,
        input->right_std,
        input->total_std,
        input->lr_diff_mean,
        input->crossing_rate,
        input->max_deviation,
        input->left_avg
    };
    
    // Normalize each feature
    for (int i = 0; i < 12; i++) {
        normalized[i] = (features[i] - scaler_mean[i]) / scaler_scale[i];
    }

    // Quantize to INT8
    for (int i = 0; i < 12; i++) {
        int8_t quantized = (int8_t)(normalized[i] / input_scale + input_zero_point);
        input_tensor->data.int8[i] = quantized;
    }

    // Run inference
    TfLiteStatus invoke_status = interpreter->Invoke();
    if (invoke_status != kTfLiteOk) {
        ESP_LOGE(TAG, "Invoke failed!");
        return ML_FATIGUE_NORMAL_DRIVING;
    }

    // Get quantization parameters for output
    float output_scale = output_tensor->params.scale;
    int output_zero_point = output_tensor->params.zero_point;

    // Dequantize INT8 output to float probabilities
    float output[3];
    for (int i = 0; i < 3; i++) {
        output[i] = (output_tensor->data.int8[i] - output_zero_point) * output_scale;
    }
    
    // Find max probability
    int prediction = 0;
    float max_prob = output[0];
    for (int i = 1; i < 3; i++) {
        if (output[i] > max_prob) {
            max_prob = output[i];
            prediction = i;
        }
    }

    ESP_LOGI(TAG, "Prediction: %d (confidence: %.2f%%)", prediction, max_prob * 100);
    ESP_LOGI(TAG, "Probs: NORMAL=%.2f%%, MILD=%.2f%%, MODERATE=%.2f%%", 
             output[0]*100, output[1]*100, output[2]*100);

    return (ml_fatigue_level_t)prediction;
}

void ml_fatigue_deinit(void)
{
    interpreter = nullptr;
    input_tensor = nullptr;
    output_tensor = nullptr;
    ESP_LOGI(TAG, "Model deinitialized");
}

}  // extern "C"
