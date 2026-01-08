import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from sklearn.model_selection import train_test_split
from sklearn.preprocessing import StandardScaler
import tensorflow as tf
from tensorflow import keras
from tensorflow.keras import layers

# 1. Veriyi Yükle
print("📂 CSV dosyasını yüklüyor...")
df = pd.read_csv('fatigue_data_synthetic.csv')

print("📊 Dataset Info:")
print(f"Total samples: {len(df)}")
print(f"\nFatigue level distribution:")
print(df['fatigue_level'].value_counts())

# 2. Feature Engineering - Zaman Pencereli Özellikler
WINDOW_SIZE = 10  # Son 10 örnek (~2.5 saniye @ 4Hz)
SENSOR_COLS = ['s0', 's1', 's2', 's3', 's4', 's5', 's6', 's7']

print(f"\n🔄 Zaman pencereli özellikler hesaplanıyor (window={WINDOW_SIZE})...")

# Pozisyon hesapla (sağ - sol)
df['left_avg'] = df[['s0', 's1', 's2', 's3']].mean(axis=1)
df['right_avg'] = df[['s4', 's5', 's6', 's7']].mean(axis=1)
df['position'] = (df['right_avg'] - df['left_avg']) / 1000.0

# Rolling window özellikleri
df['position_mean'] = df['position'].rolling(WINDOW_SIZE, min_periods=1).mean()
df['position_std'] = df['position'].rolling(WINDOW_SIZE, min_periods=1).std().fillna(0)
df['position_trend'] = df['position'].diff(WINDOW_SIZE).fillna(0)  # 10 örnek öncesine göre değişim

# Sol sensörler için rolling stats
df['left_mean'] = df['left_avg'].rolling(WINDOW_SIZE, min_periods=1).mean()
df['left_std'] = df['left_avg'].rolling(WINDOW_SIZE, min_periods=1).std().fillna(0)

# Sağ sensörler için rolling stats
df['right_mean'] = df['right_avg'].rolling(WINDOW_SIZE, min_periods=1).mean()
df['right_std'] = df['right_avg'].rolling(WINDOW_SIZE, min_periods=1).std().fillna(0)

# Toplam sensör varyansı
df['total_std'] = df[SENSOR_COLS].std(axis=1)

# Sol-sağ fark ortalaması
df['lr_diff_mean'] = (df['right_avg'] - df['left_avg']).rolling(WINDOW_SIZE, min_periods=1).mean()

# Merkez geçiş sayısı (son 10 örnekte pozisyonun işaret değiştirme sayısı)
df['sign_change'] = (df['position'].shift(1) * df['position'] < 0).astype(int)
df['crossing_rate'] = df['sign_change'].rolling(WINDOW_SIZE, min_periods=1).sum()

# Max sapma (son 10 örnekte)
df['max_deviation'] = df['position'].abs().rolling(WINDOW_SIZE, min_periods=1).max()

# İlk WINDOW_SIZE satırı at (rolling için)
df = df.iloc[WINDOW_SIZE:].reset_index(drop=True)

# Feature columns (12 features)
WINDOW_FEATURES = [
    'position_mean',    # 1. Ortalama pozisyon
    'position_std',     # 2. Pozisyon varyansı (kararsızlık)
    'position_trend',   # 3. Pozisyon değişim trendi
    'left_mean',        # 4. Sol sensör ortalaması
    'left_std',         # 5. Sol sensör varyansı
    'right_mean',       # 6. Sağ sensör ortalaması
    'right_std',        # 7. Sağ sensör varyansı
    'total_std',        # 8. Toplam sensör varyansı
    'lr_diff_mean',     # 9. Sol-sağ fark ortalaması
    'crossing_rate',    # 10. Merkez geçiş oranı
    'max_deviation',    # 11. Maksimum sapma
    'left_avg',         # 12. Anlık sol ortalama (ek bilgi)
]

print(f"\n📐 Kullanılan feature'lar ({len(WINDOW_FEATURES)} adet):")
for i, f in enumerate(WINDOW_FEATURES):
    print(f"   {i+1}. {f}")

X = df[WINDOW_FEATURES].values
y = df['fatigue_level'].values

print(f"\n📐 Feature shape: {X.shape}")
print(f"📊 Label shape: {y.shape}")

# 3. Train/Test Split
X_train, X_test, y_train, y_test = train_test_split(
    X, y, test_size=0.2, random_state=42, stratify=y
)

# 4. Normalization
scaler = StandardScaler()
X_train = scaler.fit_transform(X_train)
X_test = scaler.transform(X_test)

print(f"\n✅ Train samples: {len(X_train)}")
print(f"✅ Test samples: {len(X_test)}")

# 5. Model (12 feature input)
n_features = X_train.shape[1]
print(f"\n🧠 Model input size: {n_features}")

model = keras.Sequential([
    layers.Input(shape=(n_features,)),
    layers.Dense(32, activation='relu'),
    layers.Dropout(0.3),
    layers.Dense(16, activation='relu'),
    layers.Dropout(0.2),
    layers.Dense(3, activation='softmax')
])

model.compile(
    optimizer='adam',
    loss='sparse_categorical_crossentropy',
    metrics=['accuracy']
)

model.summary()

# 6. Training
early_stop = keras.callbacks.EarlyStopping(
    monitor='val_loss', patience=10, restore_best_weights=True
)

history = model.fit(
    X_train, y_train,
    validation_split=0.2,
    epochs=100,
    batch_size=32,
    callbacks=[early_stop],
    verbose=1
)

# 7. Evaluation
test_loss, test_acc = model.evaluate(X_test, y_test)
print(f"\n✅ Test Accuracy: {test_acc:.4f}")
print(f"✅ Test Loss: {test_loss:.4f}")

# 8. Training History Plot
plt.figure(figsize=(12, 4))
plt.subplot(1, 2, 1)
plt.plot(history.history['loss'], label='Train')
plt.plot(history.history['val_loss'], label='Val')
plt.title('Model Loss')
plt.legend()

plt.subplot(1, 2, 2)
plt.plot(history.history['accuracy'], label='Train')
plt.plot(history.history['val_accuracy'], label='Val')
plt.title('Model Accuracy')
plt.legend()
plt.savefig('training_history.png')
print("✅ Saved: training_history.png")

# 9. Confusion Matrix
from sklearn.metrics import confusion_matrix, classification_report
import seaborn as sns

y_pred = model.predict(X_test)
y_pred_classes = np.argmax(y_pred, axis=1)

cm = confusion_matrix(y_test, y_pred_classes)
plt.figure(figsize=(8, 6))
sns.heatmap(cm, annot=True, fmt='d', cmap='Blues',
            xticklabels=['NORMAL', 'LANE_CHG', 'FATIGUE'],
            yticklabels=['NORMAL', 'LANE_CHG', 'FATIGUE'])
plt.title('Confusion Matrix')
plt.ylabel('True Label')
plt.xlabel('Predicted Label')
plt.savefig('confusion_matrix.png')
print("✅ Saved: confusion_matrix.png")

print("\n📊 Classification Report:")
print(classification_report(y_test, y_pred_classes, 
      target_names=['NORMAL', 'LANE_CHG', 'FATIGUE']))

# 10. Model kaydet
model.save('fatigue_model.h5')
print("✅ Saved: fatigue_model.h5")

# 11. TensorFlow Lite conversion
converter = tf.lite.TFLiteConverter.from_keras_model(model)
converter.optimizations = [tf.lite.Optimize.DEFAULT]
converter.target_spec.supported_types = [tf.int8]
converter.inference_input_type = tf.int8
converter.inference_output_type = tf.int8

def representative_dataset():
    for i in range(min(100, len(X_train))):
        yield [X_train[i:i+1].astype(np.float32)]

converter.representative_dataset = representative_dataset
tflite_model = converter.convert()

with open('fatigue_model.tflite', 'wb') as f:
    f.write(tflite_model)
print("✅ Saved: fatigue_model.tflite (INT8)")

# 12. C header oluştur
model_array = ', '.join([f'0x{b:02x}' for b in tflite_model])
header_content = f'''#ifndef MODEL_DATA_H
#define MODEL_DATA_H

// Auto-generated TensorFlow Lite model
// Features: {WINDOW_FEATURES}

const unsigned char fatigue_model_tflite[] = {{
    {model_array}
}};

const unsigned int fatigue_model_tflite_len = {len(tflite_model)};

#endif // MODEL_DATA_H
'''

with open('model_data.h', 'w') as f:
    f.write(header_content)
print("✅ Saved: model_data.h")

# 13. Scaler parametrelerini kaydet
scaler_header = f'''#ifndef SCALER_PARAMS_H
#define SCALER_PARAMS_H

// Windowed Features Scaler Parameters
// Features: {WINDOW_FEATURES}

const float scaler_mean[{n_features}] = {{
    {', '.join([f'{m:.6f}f' for m in scaler.mean_])}
}};

const float scaler_scale[{n_features}] = {{
    {', '.join([f'{s:.6f}f' for s in scaler.scale_])}
}};

#endif // SCALER_PARAMS_H
'''

with open('scaler_params.h', 'w') as f:
    f.write(scaler_header)
print("✅ Saved: scaler_params.h")

print(f"""
==================================================
🎉 Windowed Feature ML Model Training Complete!
   Window Size: {WINDOW_SIZE} samples
   Features: {n_features}
   Test accuracy: {test_acc*100:.2f}%
==================================================
""")