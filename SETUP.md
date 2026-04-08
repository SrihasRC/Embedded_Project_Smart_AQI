# ClimeScope Setup Guide

This guide helps you run the full flow:
ESP32 sensors -> Flask API -> prediction response -> ESP32 dashboard.

## 1) Prerequisites

- Linux machine with Python 3.10+
- PlatformIO (VS Code extension or CLI)
- ESP32 connected by USB
- ESP32 and laptop on the same Wi-Fi network

## 2) Hardware wiring (ESP32 + sensors)

Use the pin mapping already used in firmware:

- DHT11 data pin -> ESP32 GPIO4
- MQ135 analog output (AO) -> ESP32 GPIO34

Recommended wiring:

- DHT11 VCC -> ESP32 3V3
- DHT11 GND -> ESP32 GND
- DHT11 DATA -> ESP32 GPIO4

- MQ135 GND -> ESP32 GND
- MQ135 AO -> ESP32 GPIO34
- MQ135 VCC -> 3V3 if your module supports it

Important MQ135 safety note:

- ESP32 ADC pins are 3.3V max.
- Some MQ135 breakout boards output AO near VCC.
- If you power MQ135 at 5V, make sure AO to GPIO34 is reduced to <= 3.3V (use a voltage divider or level shifter).

If you use a bare DHT11 sensor (not a breakout board):

- Add a 10k pull-up resistor between DATA and VCC.

Pre-power checklist:

- All grounds are common (ESP32 + sensors).
- No sensor output pin exceeds 3.3V on ESP32 GPIO pins.
- USB cable is connected to ESP32 for power and flashing.

## 3) Configure ESP32 network settings in firmware

Edit Weather/src/main.cpp and set these values:

- ssid
- password
- API_ENDPOINT

Current code is set to:

- ssid: SFE
- password: 87654321
- API endpoint: http://10.231.134.57:5000/predict

Use your laptop's LAN IP in API_ENDPOINT (not localhost) whenever network changes.

## 4) Start Python backend

From project root:

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python app.py
```

Backend should run on:

- http://0.0.0.0:5000

You can open these in a browser:

- / (API status)
- /docs (how to call predict)

Quick API test in another terminal:

```bash
source .venv/bin/activate
python test_post.py
```

Expected: status code 200 and JSON with next_day_predictions.

## 5) Build/upload ESP32 firmware

Using VS Code PlatformIO:

- Open Weather folder
- Build
- Upload
- Open Serial Monitor (115200)

Or with CLI:

```bash
cd Weather
pio run -t upload
pio device monitor -b 115200
```

If upload port differs, update Weather/platformio.ini (upload_port).

## 6) Verify end-to-end

- Serial monitor should show Wi-Fi connected and IP address.
- ESP32 sends prediction request every 60 seconds.
- Open ESP32 IP in browser to view live dashboard and prediction cards.

## 7) Troubleshooting

- Error: Failed to connect Wi-Fi
  - Check ssid/password in Weather/src/main.cpp

- Error: POST request fails / timeout
  - Confirm API_ENDPOINT uses laptop LAN IP
  - Confirm Flask app.py is running on port 5000
  - Confirm ESP32 and laptop are on same network
  - Allow Python/port 5000 in firewall

- Error: Model not loaded
  - Ensure forecast_model.pkl exists in project root
  - If needed, regenerate data/model:

```bash
source .venv/bin/activate
python scripts/sensor_forecast.py
```

- Error: DHT values are NaN or always 0
  - Recheck DHT11 DATA wiring to GPIO4
  - Add pull-up resistor (10k) if using bare DHT11 sensor
  - Wait 2-3 seconds after boot for first stable read

- Error: MQ135 values always maxed or unstable
  - Recheck AO wiring to GPIO34
  - Ensure AO voltage is <= 3.3V at the ESP32 pin
  - Let MQ135 warm up for a few minutes for stable values

## 8) Optional: regenerate model/data

```bash
source .venv/bin/activate
python scripts/sensor_forecast.py
```

This updates:

- sensor_data.csv
- forecast_model.pkl
- plot PNG files
