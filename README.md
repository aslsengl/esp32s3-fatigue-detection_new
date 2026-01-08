# ESP32-S3 Fatigue Detection System

An embedded fatigue detection system using ESP32-S3 microcontroller and QTR reflectance sensors for real-time driver drowsiness monitoring through lane tracking analysis.

![ESP32-S3](https://img.shields.io/badge/ESP32-S3-blue)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.3-green)
![TensorFlow](https://img.shields.io/badge/TensorFlow-Lite-orange)
![License](https://img.shields.io/badge/license-MIT-blue)

## 🎯 Features

- **Dual Detection Modes**
  - **Simple Mode:** Rule-based algorithm with threshold detection
  - **ML Mode:** Neural network inference with TensorFlow Lite Micro
- **Real-time Processing:** 4Hz inference rate on ESP32-S3
- **Web Interface:** Live sensor visualization and configuration
- **WiFi Connectivity:** Station mode with web server
- **Sensor Fusion:** 8-channel QTR reflectance sensor array (2x4 configuration)
- **Auto Calibration:** NVS-based calibration storage with web-triggered calibration

## 🏗️ System Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    ESP32-S3 Main System                      │
│                                                              │
│  ┌────────────┐      ┌──────────────┐     ┌──────────────┐ │
│  │ QTR Sensor │ ───> │   Fatigue    │ ──> │ Web Server   │ │
│  │  (8 pins)  │      │  Detection   │     │ (HTTP/mDNS)  │ │
│  └────────────┘      └──────────────┘     └──────────────┘ │
│                             │                      │         │
│                      ┌──────┴───────┐             │         │
│                      │              │             │         │
│              ┌───────▼──────┐ ┌────▼──────┐      │         │
│              │ Simple Mode  │ │  ML Mode  │      │         │
│              │ (Threshold)  │ │ (TFLite)  │      │         │
│              └──────────────┘ └───────────┘      │         │
│                                                   │         │
│                                            ┌──────▼──────┐  │
│                                            │   WiFi      │  │
│                                            │  Manager    │  │
│                                            └─────────────┘  │
└─────────────────────────────────────────────────────────────┘
```

## 📊 Detection Algorithm

### Simple Mode (Rule-Based)
- **Normal Driving:** Stable lane position, low change rate
- **Lane Change:** Fast position change (> threshold)
- **Fatigue:** Slow drift while off-center

### ML Mode (Neural Network)
- **Input:** 12 sliding window features (position statistics, sensor variance, crossing rate)
- **Model:** Sequential NN (12 → 32 → 16 → 3)
- **Accuracy:** 97.5% on test set
- **Inference:** ~10-50ms on ESP32-S3

## 🔧 Hardware Requirements

- **MCU:** ESP32-S3 development board
- **Sensors:** 2× QTR-8A reflectance sensor arrays (or compatible)
- **LEDs:** 8× indicator LEDs (one per sensor)
- **Power:** USB-C or 5V external supply
- **WiFi:** 2.4GHz network for web interface

### Pin Configuration

| Component | GPIO Pins |
|-----------|-----------|
| Left Sensors (4) | GPIO 1, 2, 3, 4 |
| Right Sensors (4) | GPIO 5, 6, 7, 8 |
| Sensor LEDs (8) | GPIO 9-14, 47-48 |
| Emitter Control | GPIO 42 |

## 🚀 Getting Started

### Prerequisites

```bash
# Install ESP-IDF v5.3+
git clone -b v5.3.1 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh
. ./export.sh

# Install Python dependencies (for ML training)
pip install -r requirements.txt
```

### Building and Flashing

```bash
# Clone repository
git clone https://github.com/YOUR_USERNAME/esp32s3-fatigue-detection.git
cd esp32s3-fatigue-detection

# Configure WiFi credentials
idf.py menuconfig
# Navigate to: Project Settings → WiFi SSID / Password

# Build
idf.py build

# Flash to ESP32-S3
idf.py -p /dev/cu.SLAB_USBtoUART flash monitor
```

### First Run

1. Power on the ESP32-S3
2. Connect to WiFi (check serial monitor for IP address)
3. Open web browser: `http://esp32.local` or `http://<IP_ADDRESS>`
4. Perform sensor calibration via web interface
5. Select detection mode (Simple or ML)
6. Monitor real-time fatigue detection

## 🌐 Web Interface

Access the web interface at `http://esp32.local` (or device IP):

- **Live Sensor Values:** Real-time 8-channel visualization
- **Fatigue Status:** Current detection level (Normal / Lane Change / Fatigue)
- **Mode Selection:** Switch between Simple and ML algorithms
- **Calibration:** Trigger sensor calibration remotely
- **Statistics:** Position mean, std deviation, crossing rate

## 🧠 Machine Learning Pipeline

### 1. Data Collection

```bash
# Run ESP32 in data collection mode
# Edit main/Kconfig.projbuild: Enable CONFIG_COLLECT_DATA_ENABLED

# Collect data from ESP32
python collect_data.py
# Generates: fatigue_data_YYYYMMDD_HHMMSS.csv
```

### 2. Data Augmentation (Optional)

```bash
# Generate synthetic training data
python generate_synthetic_data.py
# Generates: fatigue_data_synthetic.csv (3000 samples)
```

### 3. Model Training

```bash
# Train TensorFlow model
python tensor.py

# Outputs:
# - fatigue_model.h5        (Keras model)
# - fatigue_model.tflite    (TFLite INT8 quantized)
# - model_data.h            (C header for ESP32)
# - scaler_params.h         (Normalization parameters)
# - training_history.png    (Training curves)
# - confusion_matrix.png    (Evaluation metrics)
```

### Model Performance

| Metric | Value |
|--------|-------|
| Test Accuracy | **97.5%** |
| Precision (avg) | 98% |
| Recall (avg) | 98% |
| F1-Score (avg) | 98% |
| Model Size | ~2KB (INT8) |
| Inference Time | 10-50ms |

### Feature Engineering

**12 Sliding Window Features (10 samples @ 4Hz):**
1. Position mean
2. Position standard deviation
3. Position trend
4. Left sensor mean
5. Left sensor std
6. Right sensor mean
7. Right sensor std
8. Total sensor variance
9. Left-right difference mean
10. Zero-crossing rate
11. Maximum deviation
12. Instantaneous left average

## 📁 Project Structure

```
esp32s3_fatigue_detection/
├── main/
│   ├── main.c                    # Application entry point
│   ├── Kconfig.projbuild         # Project configuration
│   └── CMakeLists.txt
├── components/
│   ├── qtr_sensor/               # Sensor driver
│   ├── fatigue_detection/        # Simple (rule-based) algorithm
│   ├── ml_fatigue_detection/     # ML inference (TFLite)
│   ├── wifi_manager/             # WiFi connection handler
│   ├── web_server/               # HTTP server + UI
│   └── utils/                    # Helper functions
├── managed_components/
│   ├── espressif__esp-tflite-micro/
│   └── espressif__mdns/
├── collect_data.py               # Data collection script
├── generate_synthetic_data.py    # Synthetic data generator
├── tensor.py                     # ML training pipeline
├── fatigue_model.tflite          # Trained TFLite model
├── model_data.h                  # Model embedded in C
├── scaler_params.h               # Normalization parameters
├── training_history.png          # Training curves
├── confusion_matrix.png          # Confusion matrix
└── README.md
```

## 🔬 Algorithm Details

### Simple Detection (Rule-Based)

```c
// Position change rate calculation
float rate = |position - prev_position| / time_elapsed;

// Classification rules
if (rate < SLOW_THRESHOLD && |position| > CENTER_THRESHOLD)
    → FATIGUE (slow drift while off-center)
else if (rate > FAST_THRESHOLD)
    → LANE_CHANGE (intentional maneuver)
else
    → NORMAL_DRIVING (stable)
```

### ML Detection (Neural Network)

```python
# Input: 12 windowed features
# Architecture: Dense(32) → Dropout(0.3) → Dense(16) → Dropout(0.2) → Dense(3)
# Output: Softmax probabilities [Normal, Lane Change, Fatigue]
# Quantization: INT8 for embedded deployment
```

## 📈 Results

**Confusion Matrix:**
```
              Predicted
           NORMAL  LANE_CHG  FATIGUE
Actual
NORMAL      195       3        2      (97.5%)
LANE_CHG      4     194        2      (97.0%)
FATIGUE       2       1      197      (98.5%)
```

**Training Convergence:**
- Early stopping at ~50 epochs
- No overfitting (train/val curves aligned)
- Validation accuracy: 97.7%

## 🛠️ Configuration

Edit `idf.py menuconfig` → Project Settings:

| Option | Description | Default |
|--------|-------------|---------|
| WIFI_SSID | WiFi network name | YOUR_WIFI_SSID |
| WIFI_PASSWORD | WiFi password | YOUR_WIFI_PASSWORD |
| QTR_LEFT_SENSOR_ACTIVE | Enable left sensor array | Yes |
| QTR_RIGHT_SENSOR_ACTIVE | Enable right sensor array | Yes |
| COLLECT_DATA_ENABLED | Data collection mode | No |

## 🔧 Troubleshooting

### Compilation Issues
```bash
# Clean build
idf.py fullclean
idf.py build
```

### WiFi Connection Failed
- Check SSID/password in menuconfig
- Verify 2.4GHz network (ESP32 doesn't support 5GHz)
- Check serial monitor for error messages

### Sensor Calibration Issues
- Ensure sensors are over white/black surface
- Run calibration via web interface
- Check NVS partition is not corrupted

### ML Model Not Loading
- Verify `model_data.h` and `scaler_params.h` are in `components/ml_fatigue_detection/include/`
- Check model size < available RAM
- Review TFLite Micro component version

## 📚 Documentation

- [ESP-IDF Programming Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/)
- [TensorFlow Lite Micro](https://www.tensorflow.org/lite/microcontrollers)
- [QTR Sensor Datasheet](https://www.pololu.com/category/123/pololu-qtr-reflectance-sensors)

## 🤝 Contributing

Contributions are welcome! Please:
1. Fork the repository
2. Create a feature branch (`git checkout -b feature/amazing-feature`)
3. Commit changes (`git commit -m 'Add amazing feature'`)
4. Push to branch (`git push origin feature/amazing-feature`)
5. Open a Pull Request

## 📄 License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

## 🙏 Acknowledgments

- ESP-IDF team for the excellent framework
- TensorFlow Lite Micro team for embedded ML support
- Pololu for QTR sensor documentation

## 📧 Contact

For questions or support, please open an issue on GitHub.

---

**Made with ❤️ using ESP32-S3**
