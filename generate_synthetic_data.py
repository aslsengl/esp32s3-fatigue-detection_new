import numpy as np
import pandas as pd

# Gerçek loglardan gözlemlenen değerler:
# - NORMAL: Pos ~ -0.08 to +0.08, Chg < 0.05
# - LANE_CHG: Chg > 0.05 (hızlı hareket)
# - FATIGUE: |Pos| > 0.08, Chg < 0.05 (merkez dışı + yavaş)
# Sensör değerleri: ~400-600 merkez, fark 0-300 arası

np.random.seed(42)
N_PER_CLASS = 1000

def generate_sensors(left_base, right_base, noise=10):
    """8 sensör değeri üret"""
    left = np.clip(left_base + np.random.randn(4) * noise, 0, 1000).astype(int)
    right = np.clip(right_base + np.random.randn(4) * noise, 0, 1000).astype(int)
    return list(left) + list(right)

data = []
timestamp = 0

print("🔄 Generating NORMAL data (centered, stable)...")
for i in range(N_PER_CLASS):
    # Merkez: left ≈ right, küçük fark (|Pos| < 0.08 -> |diff| < 80)
    base = 450 + np.random.randint(-30, 30)
    diff = np.random.randint(-40, 40)  # -0.04 to +0.04 position
    sensors = generate_sensors(base, base + diff, noise=10)
    
    data.append({
        'timestamp': timestamp,
        's0': sensors[0], 's1': sensors[1], 's2': sensors[2], 's3': sensors[3],
        's4': sensors[4], 's5': sensors[5], 's6': sensors[6], 's7': sensors[7],
        'lane_dep_count': 0,
        'lane_dep_dur': 0,
        'slalom_score': np.random.uniform(0, 0.1),
        'lane_cross_count': 0,
        'fatigue_level': 0
    })
    timestamp += 250

print("🔄 Generating LANE CHANGE data (fast movement)...")
for i in range(N_PER_CLASS):
    # Hızlı hareket: büyük anlık değişim (hareket yönüne göre)
    base = 450
    # Büyük sol-sağ farkı (şerit değişimi simülasyonu)
    if i % 2 == 0:
        diff = np.random.randint(150, 350)  # Sağa geçiş
    else:
        diff = np.random.randint(-350, -150)  # Sola geçiş
    sensors = generate_sensors(base, base + diff, noise=20)
    
    data.append({
        'timestamp': timestamp,
        's0': sensors[0], 's1': sensors[1], 's2': sensors[2], 's3': sensors[3],
        's4': sensors[4], 's5': sensors[5], 's6': sensors[6], 's7': sensors[7],
        'lane_dep_count': np.random.randint(0, 2),
        'lane_dep_dur': np.random.randint(0, 200),
        'slalom_score': np.random.uniform(0.2, 0.5),
        'lane_cross_count': np.random.randint(1, 3),
        'fatigue_level': 1
    })
    timestamp += 250

print("🔄 Generating FATIGUE data (off-center, stable)...")
for i in range(N_PER_CLASS):
    # Merkez dışı + stabil: sabit kayık pozisyon
    base = 450
    # Sabit kayma (|Pos| > 0.08 -> |diff| > 80)
    if i % 2 == 0:
        diff = np.random.randint(100, 250)  # Sağa kayık
    else:
        diff = np.random.randint(-250, -100)  # Sola kayık
    sensors = generate_sensors(base, base + diff, noise=8)  # Düşük noise = stabil
    
    data.append({
        'timestamp': timestamp,
        's0': sensors[0], 's1': sensors[1], 's2': sensors[2], 's3': sensors[3],
        's4': sensors[4], 's5': sensors[5], 's6': sensors[6], 's7': sensors[7],
        'lane_dep_count': np.random.randint(1, 4),
        'lane_dep_dur': np.random.randint(500, 2000),
        'slalom_score': np.random.uniform(0.05, 0.2),
        'lane_cross_count': 0,
        'fatigue_level': 2
    })
    timestamp += 250

df = pd.DataFrame(data)
df = df.sample(frac=1, random_state=42).reset_index(drop=True)

filename = 'fatigue_data_synthetic.csv'
df.to_csv(filename, index=False)

# Verify
df['left_avg'] = df[['s0', 's1', 's2', 's3']].mean(axis=1)
df['right_avg'] = df[['s4', 's5', 's6', 's7']].mean(axis=1)
df['position'] = (df['right_avg'] - df['left_avg']) / 1000.0

print(f"\n✅ Generated: {filename}")
print(f"   Total: {len(df)} samples")

print("\n📊 Position stats by class:")
for label, name in [(0, 'NORMAL'), (1, 'LANE_CHG'), (2, 'FATIGUE')]:
    subset = df[df['fatigue_level'] == label]
    pos = subset['position']
    print(f"   {name}: min={pos.min():.3f}, max={pos.max():.3f}, mean={pos.mean():.3f}, std={pos.std():.3f}")
