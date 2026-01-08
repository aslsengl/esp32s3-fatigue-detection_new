import requests
import time
import csv
from datetime import datetime

# ESP32 IP adresi
ESP32_IP = "192.168.1.14"
URL = f"http://{ESP32_IP}/sensors_raw"

# CSV dosyası
filename = f"fatigue_data_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"

# 12 Feature + Label header
with open(filename, 'w', newline='') as f:
    writer = csv.writer(f)
    writer.writerow([
        'timestamp',
        # 8 sensör
        's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7',
        # 4 hesaplanan feature
        'lane_dep_count', 'lane_dep_dur', 'slalom_score', 'lane_cross_count',
        # Label
        'fatigue_level'
    ])

print("="*60)
print("    🚗 DRIVER STATE DATA COLLECTION (AUTO LABEL) 🚗")
print("="*60)
print("\nUsing ESP32's Simple Detection label automatically")
print("  [0] NORMAL_DRIVING - stable in lane")
print("  [1] LANE_CHANGE    - fast movement")
print("  [2] FATIGUE        - slow drift")
print("="*60)
print("\nPress ENTER to start collecting...")
print("Press Ctrl+C to stop")
print("="*60)
input()

try:
    sample_count = 0
    counts = {0: 0, 1: 0, 2: 0}
    label_names = ['NORMAL', 'LANE_CHG', 'FATIGUE']
    
    while True:
        try:
            response = requests.get(URL, timeout=1)
            if response.status_code == 200:
                data = response.text.strip()
                parts = data.split(',')
                
                # Use ESP32's label directly (last column)
                if len(parts) >= 14:
                    esp_label = int(parts[-1])
                    
                    with open(filename, 'a') as f:
                        f.write(data + '\n')
                    
                    sample_count += 1
                    if esp_label in counts:
                        counts[esp_label] += 1
                    
                    if sample_count % 20 == 0:
                        print(f"📊 Total: {sample_count} | "
                              f"Normal: {counts[0]} | "
                              f"LaneChg: {counts[1]} | "
                              f"Fatigue: {counts[2]} | "
                              f"Current: {label_names[esp_label]}")
            else:
                print(f"❌ HTTP {response.status_code}")
        except Exception as e:
            print(f"⚠️  Connection error: {e}")
        
        time.sleep(0.05)  # 50ms = 20Hz
        
except KeyboardInterrupt:
    pass

print(f"\n{'='*60}")
print(f"🎉 COLLECTION COMPLETE!")
print(f"   Total samples: {sample_count}")
print(f"   NORMAL:    {counts[0]} ({100*counts[0]/max(1,sample_count):.1f}%)")
print(f"   LANE_CHG:  {counts[1]} ({100*counts[1]/max(1,sample_count):.1f}%)")
print(f"   FATIGUE:   {counts[2]} ({100*counts[2]/max(1,sample_count):.1f}%)")
print(f"📁 File: {filename}")
print(f"{'='*60}")