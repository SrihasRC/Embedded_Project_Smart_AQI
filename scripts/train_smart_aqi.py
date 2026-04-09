import os
import math
import joblib
import numpy as np
import pandas as pd
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import accuracy_score, precision_score, recall_score, f1_score, roc_auc_score


BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSV_PATH = os.path.join(BASE_DIR, "sensor_data.csv")
MODEL_PATH = os.path.join(BASE_DIR, "smart_aqi_model.pkl")

HORIZON_STEPS = 6  # 6 * 5 min = 30 min
SPIKE_DELTA = 10
ABS_SPIKE_AQI = 120


def build_dataset(df: pd.DataFrame) -> tuple[pd.DataFrame, pd.Series]:
    df = df.sort_values("timestamp").reset_index(drop=True).copy()

    future_max = []
    aqi_vals = df["aqi"].to_numpy(dtype=float)
    n = len(df)
    for i in range(n):
        end = min(n, i + HORIZON_STEPS + 1)
        if i + 1 >= end:
            future_max.append(np.nan)
        else:
            future_max.append(float(np.max(aqi_vals[i + 1:end])))

    df["future_max_aqi_30m"] = future_max
    df = df.dropna().reset_index(drop=True)

    # Label a spike if future AQI jumps significantly or crosses a hazardous absolute level.
    df["spike_next_30m"] = (
        (df["future_max_aqi_30m"] >= (df["aqi"] + SPIKE_DELTA))
        | (df["future_max_aqi_30m"] >= ABS_SPIKE_AQI)
    ).astype(int)

    df["aqi_x_temp"] = df["aqi"] * df["temperature_c"]
    df["aqi_x_humidity"] = df["aqi"] * df["humidity_pct"]
    df["aqi_minus_humidity"] = df["aqi"] - df["humidity_pct"]

    feature_names = [
        "temperature_c",
        "humidity_pct",
        "aqi",
        "aqi_x_temp",
        "aqi_x_humidity",
        "aqi_minus_humidity",
    ]

    X = df[feature_names]
    y = df["spike_next_30m"]
    return X, y


def main() -> None:
    if not os.path.exists(CSV_PATH):
        raise FileNotFoundError(f"sensor_data.csv not found at {CSV_PATH}")

    df = pd.read_csv(CSV_PATH)
    if "timestamp" not in df.columns:
        raise ValueError("sensor_data.csv must include a timestamp column")

    X, y = build_dataset(df)

    split_index = int(len(X) * 0.8)
    X_train, X_test = X.iloc[:split_index], X.iloc[split_index:]
    y_train, y_test = y.iloc[:split_index], y.iloc[split_index:]

    model = RandomForestClassifier(
        n_estimators=240,
        random_state=42,
        class_weight="balanced",
        max_depth=10,
    )
    model.fit(X_train, y_train)

    y_pred = model.predict(X_test)
    y_prob = model.predict_proba(X_test)[:, 1]

    metrics = {
        "accuracy": accuracy_score(y_test, y_pred),
        "precision": precision_score(y_test, y_pred, zero_division=0),
        "recall": recall_score(y_test, y_pred, zero_division=0),
        "f1": f1_score(y_test, y_pred, zero_division=0),
        "roc_auc": roc_auc_score(y_test, y_prob) if len(np.unique(y_test)) > 1 else float("nan"),
    }

    payload = {
        "model": model,
        "feature_names": list(X.columns),
        "threshold_probability": 0.55,
        "metadata": {
            "horizon_steps": HORIZON_STEPS,
            "spike_delta": SPIKE_DELTA,
            "abs_spike_aqi": ABS_SPIKE_AQI,
            "metrics": metrics,
        },
    }

    joblib.dump(payload, MODEL_PATH)

    print(f"Saved Smart-AQI model to {MODEL_PATH}")
    print("Evaluation metrics:")
    for key, value in metrics.items():
        if isinstance(value, float) and math.isnan(value):
            print(f"  {key}: nan")
        else:
            print(f"  {key}: {value:.4f}")


if __name__ == "__main__":
    main()
