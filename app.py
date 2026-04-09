from flask import Flask, request, jsonify
from flask_cors import CORS
import joblib
import os
import numpy as np
import pandas as pd


app = Flask(__name__)
CORS(app)  # Enable CORS for all routes

# Project root paths (this file is located at the repository root)
BASE_DIR = os.path.dirname(os.path.abspath(__file__))
MODEL_PATH = os.path.join(BASE_DIR, "forecast_model.pkl")
SMART_MODEL_PATH = os.path.join(BASE_DIR, "smart_aqi_model.pkl")
CSV_PATH = os.path.join(BASE_DIR, "sensor_data.csv")

# Try to load the trained RandomForest model
try:
    model = joblib.load(MODEL_PATH)
    print(f"✅ Loaded model from {MODEL_PATH}")
except FileNotFoundError:
    print(f"❌ Error: forecast_model.pkl not found at {MODEL_PATH}")
    model = None
except Exception as e:
    print(f"❌ Error loading model: {e}")
    model = None


try:
    smart_payload = joblib.load(SMART_MODEL_PATH)
    smart_model = smart_payload["model"] if isinstance(smart_payload, dict) else smart_payload
    smart_feature_names = smart_payload.get(
        "feature_names",
        ["temperature_c", "humidity_pct", "aqi", "aqi_x_temp", "aqi_x_humidity", "aqi_minus_humidity"],
    ) if isinstance(smart_payload, dict) else ["temperature_c", "humidity_pct", "aqi", "aqi_x_temp", "aqi_x_humidity", "aqi_minus_humidity"]
    smart_threshold = smart_payload.get("threshold_probability", 0.55) if isinstance(smart_payload, dict) else 0.55
    print(f"✅ Loaded Smart-AQI model from {SMART_MODEL_PATH}")
except FileNotFoundError:
    print(f"⚠ Smart-AQI model not found at {SMART_MODEL_PATH}")
    smart_model = None
    smart_feature_names = []
    smart_threshold = 0.55
except Exception as e:
    print(f"⚠ Error loading Smart-AQI model: {e}")
    smart_model = None
    smart_feature_names = []
    smart_threshold = 0.55


def smart_aqi_inference(temperature: float, humidity: float, aqi: float):
    if smart_model is None:
        return {
            "available": False,
            "message": "Smart-AQI model unavailable",
        }

    feature_map = {
        "temperature_c": temperature,
        "humidity_pct": humidity,
        "aqi": aqi,
        "aqi_x_temp": aqi * temperature,
        "aqi_x_humidity": aqi * humidity,
        "aqi_minus_humidity": aqi - humidity,
    }
    values = [feature_map.get(name, 0.0) for name in smart_feature_names]
    X = pd.DataFrame([values], columns=smart_feature_names)

    if hasattr(smart_model, "predict_proba"):
        spike_probability = float(smart_model.predict_proba(X)[0][1])
    else:
        spike_probability = float(smart_model.predict(X)[0])

    purifier_on = spike_probability >= smart_threshold or aqi >= 160

    if spike_probability >= 0.75:
        risk_band = "high"
    elif spike_probability >= 0.5:
        risk_band = "medium"
    else:
        risk_band = "low"

    return {
        "available": True,
        "spike_probability": round(spike_probability, 3),
        "risk_band": risk_band,
        "threshold": round(float(smart_threshold), 2),
        "purifier_action": "ON" if purifier_on else "STANDBY",
    }


@app.route('/', methods=['GET'])
def index():
    return jsonify({
        'service': 'ClimeScope Weather API',
        'status': 'running',
        'endpoints': {
            'docs': '/docs',
            'predict': {
                'method': 'POST',
                'path': '/predict',
                'json_body': {'temperature': 28.5, 'humidity': 65.0, 'aqi': 150.0}
            }
        }
    })


@app.route('/docs', methods=['GET'])
def docs():
    return jsonify({
        'predict_endpoint': '/predict',
        'smart_aqi_endpoint': '/smart-aqi/predict',
        'method': 'POST',
        'headers': {'Content-Type': 'application/json'},
        'example_body': {'temperature': 28.5, 'humidity': 65.0, 'aqi': 150.0},
        'note': 'Opening /predict in browser with GET will show usage instructions.'
    })


@app.route('/predict', methods=['GET', 'POST'])
def predict():
    if request.method == 'GET':
        return jsonify({
            'message': 'Use POST on /predict with JSON body: temperature, humidity, aqi.'
        }), 200

    if model is None:
        return jsonify({'error': 'Model not loaded'}), 500
    try:
        data = request.get_json(force=True)
        temperature = float(data.get('temperature'))
        humidity = float(data.get('humidity'))
        aqi = float(data.get('aqi'))

        # load last 3 days of averages
        df = pd.read_csv(CSV_PATH)
        df["timestamp"] = pd.to_datetime(df["timestamp"])
        daily = df.groupby(df["timestamp"].dt.date).agg(
            temp_mean=("temperature_c", "mean"),
            hum_mean=("humidity_pct", "mean"),
            aqi_mean=("aqi", "mean")
        ).tail(3)

        # flatten to [t-1_temp, t-1_hum, t-1_aqi, ...]
        features = []
        for _, row in daily.iterrows():
            features += [row["temp_mean"], row["hum_mean"], row["aqi_mean"]]

        # append today's live reading as the most recent point
        features += [temperature, humidity, aqi]

        X_pred = np.array(features[-9:]).reshape(1, -1)
        y_pred = model.predict(X_pred)[0]
        smart_aqi = smart_aqi_inference(temperature, humidity, aqi)

        return jsonify({
            "next_day_predictions": {
                "temperature": round(float(y_pred[0]), 2),
                "humidity": round(float(y_pred[1]), 2),
                "aqi": round(float(y_pred[2]), 2)
            },
            "smart_aqi": smart_aqi
        })

    except Exception as e:
        return jsonify({'error': f'Prediction error: {str(e)}'}), 500


@app.route('/smart-aqi/predict', methods=['POST'])
def smart_aqi_predict():
    try:
        data = request.get_json(force=True)
        temperature = float(data.get('temperature'))
        humidity = float(data.get('humidity'))
        aqi = float(data.get('aqi'))
        return jsonify({"smart_aqi": smart_aqi_inference(temperature, humidity, aqi)})
    except Exception as e:
        return jsonify({'error': f'Smart-AQI prediction error: {str(e)}'}), 500


if __name__ == '__main__':
    print("🚀 Flask Weather API running on http://localhost:5000")
    app.run(host='0.0.0.0', port=5000)
