
# ClimeScope: ESP32 Environmental Monitoring Dashboard

## Project Title
Real-Time IoT-Based Environmental Monitoring and Predictive Purifier Control

## Overview
ClimeScope is an end-to-end embedded and ML project that monitors local indoor conditions and recommends purifier action.

The system combines:
- ESP32 sensor node for live data capture
- Flask backend for inference
- Forecast model for next-day prediction
- Smart-AQI model for short-horizon risk estimation
- Lightweight dashboard served directly from ESP32

## Current Features
- Real-time temperature, humidity, and AQI proxy monitoring (DHT11 + MQ135)
- Periodic prediction call from ESP32 to Flask API (`/predict` every 60 seconds)
- Live dashboard updates through in-place polling (`/api/data` every 3.5 seconds)
- Canvas-based charts (no external chart CDN)
- Purifier decision logic based on current AQI, predicted AQI, and risk score
- External LED actuator demo for purifier ON status
- Demo mode controls in dashboard:
  - `Demo High Risk ON`
  - `Demo High Risk OFF`

## Architecture Summary
1. ESP32 reads DHT11 and MQ135 values.
2. ESP32 publishes live telemetry to the dashboard.
3. ESP32 sends current readings to Flask `/predict`.
4. Flask returns next-day predictions and Smart-AQI output.
5. Firmware computes purifier state and drives status LED.
6. Dashboard shows metrics, trends, and actuator state.

## Hardware
- ESP32 development board
- DHT11 temperature/humidity sensor
- MQ135 air-quality sensor (analog output)
- External LED + 220 ohm resistor for demo actuator output

## Software Stack
- PlatformIO (ESP32 firmware)
- Arduino framework (C++)
- Python 3.x
- Flask, Flask-CORS
- NumPy, Pandas, scikit-learn, joblib
- HTML/CSS/JavaScript dashboard

## Repository Structure
```text
.
|- app.py
|- test_post.py
|- sensor_data.csv
|- forecast_model.pkl
|- smart_aqi_model.pkl
|- scripts/
|  |- sensor_forecast.py
|  |- sensor_forecast_chennai.py
|  |- train_smart_aqi.py
|- Weather/
|  |- platformio.ini
|  |- src/
|  |  |- main.cpp
|  |- include/
|  |- lib/
|  |- test/
|- SETUP.md
|- report.md
```

## Quick Start

### 1) Backend (Flask)
From project root:
```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python app.py
```

### 2) Firmware (ESP32)
Using PlatformIO:
1. Open `Weather` folder in VS Code.
2. Build and upload firmware.
3. Open Serial Monitor at 115200 baud.
4. Open ESP32 IP address in browser.

## Demo LED and Simulation Mode
- External status LED pin is configured in `Weather/src/main.cpp` as `STATUS_LED_PIN`.
- Current pin is set to GPIO27.

Recommended wiring:
- GPIO27 -> 220 ohm resistor -> LED anode (+)
- LED cathode (-) -> GND

Dashboard demo controls:
- `Demo High Risk ON`: forces high risk, purifier ON, LED ON.
- `Demo High Risk OFF`: returns to sensor/prediction-based logic.

Related endpoints:
- `GET /api/data`
- `GET /api/demo/high-risk/set?value=on`
- `GET /api/demo/high-risk/set?value=off`
- `GET /api/demo/high-risk/toggle`

## Notes
- Ensure ESP32 and backend machine are on the same network.
- Update Wi-Fi credentials and `API_ENDPOINT` in `Weather/src/main.cpp` if network changes.
- MQ135 analog output must not exceed 3.3V at ESP32 ADC pin.

## Documentation
- Setup guide: `SETUP.md`
- Project report: `report.md`
- Diagram prompts: `diagram_prompts.md`

## License
This project is distributed under the terms in `LICENSE`.
