#include <WiFi.h>
#include <HTTPClient.h>
#include "DHT.h"

#define DHTPIN 4
#define DHTTYPE DHT11
#define MQ135PIN 34
#define STATUS_LED_PIN 27

const char* API_ENDPOINT = "http://10.231.134.57:5000/predict";
const unsigned long API_INTERVAL = 60000;

DHT dht(DHTPIN, DHTTYPE);

const char* ssid = "SFE";
const char* password = "87654321";

WiFiServer server(80);

float predictedAQI = 0;
float predictedHumidity = 0;
float predictedTemperature = 0;
bool predictionAvailable = false;
bool demoHighRiskMode = false;

void connectToWiFi() {
  Serial.printf("Connecting to WiFi SSID: %s\n", ssid);
  WiFi.begin(ssid, password);

  int retryCount = 0;
  while (WiFi.status() != WL_CONNECTED && retryCount < 20) {
    delay(1000);
    Serial.print(".");
    retryCount++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected.");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    server.begin();
  } else {
    Serial.println("\nFailed to connect to WiFi.");
  }
}

const char* interpretAirQuality(float raw) {
  if (raw < 150) return "Excellent";
  else if (raw < 300) return "Good";
  else if (raw < 450) return "Fair";
  else if (raw < 600) return "Poor";
  else return "Very Poor";
}

const char* purifierReason(int raw, bool hasPrediction, float predAQI) {
  if (raw >= 180) return "Current AQI is elevated now.";
  if (hasPrediction && predAQI >= 140) return "Predicted AQI indicates a near-future rise.";
  if (hasPrediction && (predAQI - raw) >= 20) return "Trend analysis suggests an upcoming spike.";
  return "Air quality is currently stable.";
}

void handleClient(WiFiClient& client) {
  String request = "";
  unsigned long timeout = millis() + 2000;

  while (client.connected() && millis() < timeout) {
    while (client.available()) {
      char c = client.read();
      request += c;
      if (request.endsWith("\r\n\r\n")) {
        timeout = 0;
        break;
      }
    }
    delay(1);
  }

  bool isApiRequest = request.startsWith("GET /api/data");
  bool isFavicon = request.startsWith("GET /favicon.ico");
  bool isDemoToggleRequest = request.startsWith("GET /api/demo/high-risk/toggle");
  bool isDemoSetRequest = request.startsWith("GET /api/demo/high-risk/set");

  if (isFavicon) {
    client.println("HTTP/1.1 204 No Content");
    client.println("Connection: close");
    client.println();
    client.stop();
    return;
  }

  if (isDemoToggleRequest) {
    demoHighRiskMode = !demoHighRiskMode;

    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: application/json; charset=UTF-8");
    client.println("Cache-Control: no-store");
    client.println("Connection: close");
    client.println();
    client.print("{\"demo_high_risk\":");
    client.print(demoHighRiskMode ? "true" : "false");
    client.print("}");

    delay(1);
    client.stop();
    return;
  }

  if (isDemoSetRequest) {
    if (request.indexOf("value=on") != -1) {
      demoHighRiskMode = true;
    } else if (request.indexOf("value=off") != -1) {
      demoHighRiskMode = false;
    }

    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: application/json; charset=UTF-8");
    client.println("Cache-Control: no-store");
    client.println("Connection: close");
    client.println();
    client.print("{\"demo_high_risk\":");
    client.print(demoHighRiskMode ? "true" : "false");
    client.print("}");

    delay(1);
    client.stop();
    return;
  }

  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();
  int mq135Raw = analogRead(MQ135PIN);
  float mq135Voltage = mq135Raw * (3.3f / 4095.0f);

  if (isnan(humidity) || isnan(temperature)) {
    humidity = 0;
    temperature = 0;
  }

  const char* currentAqiLabel = interpretAirQuality(mq135Raw);
  float baseRisk = (mq135Raw - 130.0f) / 170.0f;
  float predictionBoost = predictionAvailable ? (predictedAQI - mq135Raw) / 80.0f : 0.0f;
  float riskScore = (0.7f * baseRisk) + (0.3f * predictionBoost);
  if (riskScore < 0) riskScore = 0;
  if (riskScore > 1) riskScore = 1;

  bool purifierOn = (mq135Raw >= 180) || (predictionAvailable && predictedAQI >= 140) || (riskScore >= 0.55f);

  if (demoHighRiskMode) {
    riskScore = 0.95f;
    purifierOn = true;
  }

  digitalWrite(STATUS_LED_PIN, purifierOn ? HIGH : LOW);

  const char* purifierState = purifierOn ? "ON" : "STANDBY";
  const char* reason = demoHighRiskMode
    ? "Demo mode enabled: simulated high-risk event."
    : purifierReason(mq135Raw, predictionAvailable, predictedAQI);

  if (isApiRequest) {
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: application/json; charset=UTF-8");
    client.println("Cache-Control: no-store");
    client.println("Connection: close");
    client.println();

    client.print("{\"temperature\":");
    client.print(temperature, 2);
    client.print(",\"humidity\":");
    client.print(humidity, 2);
    client.print(",\"aqi_raw\":");
    client.print(mq135Raw);
    client.print(",\"aqi_voltage\":");
    client.print(mq135Voltage, 3);
    client.print(",\"aqi_label\":\"");
    client.print(currentAqiLabel);
    client.print("\",");
    client.print("\"prediction_available\":");
    client.print(predictionAvailable ? "true" : "false");
    client.print(",\"predicted_temperature\":");
    client.print(predictedTemperature, 2);
    client.print(",\"predicted_humidity\":");
    client.print(predictedHumidity, 2);
    client.print(",\"predicted_aqi\":");
    client.print(predictedAQI, 2);
    client.print(",\"purifier_state\":\"");
    client.print(purifierState);
    client.print("\",");
    client.print("\"purifier_reason\":\"");
    client.print(reason);
    client.print("\",");
    client.print("\"risk_score\":");
    client.print(riskScore, 2);
    client.print(",\"demo_high_risk\":");
    client.print(demoHighRiskMode ? "true" : "false");
    client.print(",\"led_on\":");
    client.print(purifierOn ? "true" : "false");
    client.print("}");

    delay(1);
    client.stop();
    return;
  }

  Serial.println("Dashboard page requested");

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html; charset=UTF-8");
  client.println("Connection: close");
  client.println();

  client.println(R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>ClimeScope Dashboard</title>
<style>
:root {
  --bg: #f4f4f5;
  --surface: #ffffff;
  --ink: #18181b;
  --muted: #71717a;
  --line: #e4e4e7;
  --accent: #3b82f6;
  --ok: #10b981;
  --bad: #ef4444;
  --shadow: 0 4px 6px -4px rgba(0, 0, 0, 0.05), 0 10px 15px -3px rgba(0, 0, 0, 0.05);
  --radius: 12px;
}
* { box-sizing: border-box; }
body { 
  margin: 0; padding: 12px; background: var(--bg); color: var(--ink); 
  font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; 
  height: 100vh; overflow: hidden; display: flex; align-items: center; justify-content: center;
  -webkit-font-smoothing: antialiased;
}
.wrap { 
  width: 100%; max-width: 1400px; height: 100%; 
  display: flex; flex-direction: column; gap: 12px; 
}
.card {
  background: var(--surface); border-radius: var(--radius);
  box-shadow: var(--shadow); border: 1px solid rgba(0,0,0,0.03);
}
.header {
  padding: 16px 20px; display: flex; justify-content: space-between; align-items: center; flex-shrink: 0;
}
.h-title { font-size: 18px; font-weight: 800; margin: 0; letter-spacing: -0.02em; }
.h-sub { margin: 2px 0 0 0; color: var(--muted); font-size: 12px; font-weight: 500; }
.h-right { font-size: 12px; font-weight: 600; color: var(--muted); display: flex; align-items: center; gap: 8px; }
.dot { display: inline-block; width: 8px; height: 8px; border-radius: 50%; }
.dot.ok { background: var(--ok); box-shadow: 0 0 6px var(--ok); }
.dot.bad { background: var(--bad); box-shadow: 0 0 6px var(--bad); }

.dash { display: grid; grid-template-columns: 320px 1fr; gap: 12px; flex: 1; min-height: 0; }
.pane { display: flex; flex-direction: column; gap: 12px; min-height: 0; overflow-y: auto; padding-right: 4px; }
.pane::-webkit-scrollbar { width: 4px; }
.pane::-webkit-scrollbar-thumb { background: #cbd5e1; border-radius: 4px; }

.info-card {
  background: #eff6ff; border-left: 4px solid var(--accent);
  padding: 16px; border-radius: 6px var(--radius) var(--radius) 6px;
  flex-shrink: 0; box-shadow: var(--shadow);
}
.label { color: var(--muted); font-size: 10px; font-weight: 700; text-transform: uppercase; letter-spacing: 0.08em; margin-bottom: 4px; }
.info-text { font-size: 13px; color: #1e3a8a; margin: 0 0 4px 0; line-height: 1.4; }
.info-text.highlight { font-weight: 700; margin-bottom: 0; color: #1d4ed8; margin-top: 8px; }
.demo-controls { margin-top: 10px; display: flex; gap: 8px; align-items: center; }
.demo-btn {
  border: 1px solid #93c5fd;
  background: #ffffff;
  color: #1d4ed8;
  padding: 6px 10px;
  font-size: 11px;
  font-weight: 700;
  border-radius: 8px;
  cursor: pointer;
}
.demo-btn:active { transform: translateY(1px); }
.demo-btn.off {
  border-color: #cbd5e1;
  color: #334155;
}
.demo-pill {
  display: inline-block;
  padding: 6px 8px;
  background: #e2e8f0;
  color: #334155;
  border-radius: 8px;
  font-size: 11px;
  font-weight: 700;
}
.demo-pill.on {
  background: #dcfce7;
  color: #166534;
}

.metrics { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; flex-shrink: 0; }
.metric { padding: 14px; display: flex; flex-direction: column; justify-content: center; }
.metric .v { font-size: 24px; font-weight: 800; line-height: 1; margin-top: 4px; color: #0f172a; }
.metric .u { font-size: 13px; font-weight: 600; color: var(--muted); margin-left: 1px; }

.chart-card { flex: 1; display: flex; flex-direction: column; padding: 14px 16px; min-height: 140px; }
.chart-title { margin: 0 0 8px 0; font-weight: 700; font-size: 13px; color: #1e293b; text-transform: uppercase; letter-spacing: 0.05em; }
.canvas-wrap { flex: 1; position: relative; min-height: 0; }
canvas { position: absolute; top: 0; left: 0; width: 100%; height: 100%; }

.footer { font-size: 11px; color: var(--muted); text-align: center; margin-top: auto; padding: 8px 0; flex-shrink: 0; opacity: 0.7; }

@media (max-width: 800px) {
  body { height: auto; overflow: auto; padding: 8px; }
  .wrap { height: auto; }
  .dash { grid-template-columns: 1fr; }
  .pane { overflow: visible; }
  .chart-card { min-height: 200px; }
}
</style>
</head>
<body>
<div class="wrap">
  <div class="header card">
    <div>
      <h1 class="h-title">ClimeScope Monitor</h1>
      <p class="h-sub">Environment & Purifier Telemetry</p>
    </div>
    <div class="h-right">
      <span id="statusDot" class="dot ok"></span><span id="statusText">Live</span>
    </div>
  </div>

  <div class="dash">
    <!-- Left Sidebar: Metrics & Info -->
    <div class="pane">
      <div class="info-card">
        <div class="label">Live Insights</div>
        <p id="storyNow" class="info-text">Waiting for sensor data...</p>
        <p id="storyAction" class="info-text highlight">Purifier Action: --</p>
        <div class="demo-controls">
          <button id="demoOnBtn" class="demo-btn" type="button" onclick="setDemoHighRisk(true)">Demo High Risk ON</button>
          <button id="demoOffBtn" class="demo-btn off" type="button" onclick="setDemoHighRisk(false)">Demo High Risk OFF</button>
        </div>
        <div class="demo-controls">
          <span id="demoBadge" class="demo-pill">Demo Mode: OFF</span>
          <span id="ledBadge" class="demo-pill">LED: OFF</span>
        </div>
      </div>

      <div class="metrics">
        <div class="metric card"><div class="label">Temp</div><div class="v"><span id="tempNow">--</span><span class="u">&deg;C</span></div></div>
        <div class="metric card"><div class="label">Humidity</div><div class="v"><span id="humNow">--</span><span class="u">%</span></div></div>
        <div class="metric card"><div class="label">AQI Raw</div><div class="v"><span id="aqiNow">--</span></div></div>
        <div class="metric card"><div class="label">AQI Label</div><div class="v" style="font-size:18px; padding-top:4px"><span id="aqiLabel">--</span></div></div>
        <div class="metric card"><div class="label">Pred Temp</div><div class="v"><span id="tempPred">--</span><span class="u">&deg;C</span></div></div>
        <div class="metric card"><div class="label">Pred Hum</div><div class="v"><span id="humPred">--</span><span class="u">%</span></div></div>
        <div class="metric card" style="grid-column: span 2"><div class="label">Predicted AQI</div><div class="v"><span id="aqiPred">--</span></div></div>
        <div class="metric card" style="grid-column: span 2; background: #fafafa; border: 1px solid #e2e8f0;"><div class="label">Purifier State</div><div class="v" style="color: var(--accent);"><span id="purifierState">--</span></div></div>
      </div>
      
      <div class="footer">Polling: 3.5s &bull; Prediction: 60s <br> <span id="lastUpdate">Updated: --</span></div>
    </div>

    <!-- Right Pane: Charts -->
    <div class="pane">
      <div class="chart-card card"><p class="chart-title">Temperature Trend</p><div class="canvas-wrap"><canvas id="tempChart"></canvas></div></div>
      <div class="chart-card card"><p class="chart-title">Humidity Trend</p><div class="canvas-wrap"><canvas id="humChart"></canvas></div></div>
      <div class="chart-card card"><p class="chart-title">Air Quality (AQI) Trend</p><div class="canvas-wrap"><canvas id="aqiChart"></canvas></div></div>
    </div>
  </div>
</div>

<script>
const MAX_POINTS = 40;
const charts = { temp: [], hum: [], aqi: [] };
let pollBusy = false;
let demoHighRiskEnabled = false;

function setText(id, text) { document.getElementById(id).textContent = text; }

function getTrend() {
  if(charts.aqi.length < 2) return "stable";
  const d = charts.aqi[charts.aqi.length-1] - charts.aqi[charts.aqi.length-2];
  return d > 8 ? "rising" : (d < -8 ? "falling" : "stable");
}

function pushData(arr, val) {
  arr.push(val);
  if (arr.length > MAX_POINTS) arr.shift();
}

function drawGrid(ctx, w, h, left, top, right, bottom) {
  const rows = 3;
  ctx.strokeStyle = "#f1f5f9";
  ctx.lineWidth = 1;
  for (let i = 0; i <= rows; i++) {
    const y = top + ((bottom - top) * i) / rows;
    ctx.beginPath(); ctx.moveTo(left, y); ctx.lineTo(right, y); ctx.stroke();
  }
}

function drawSeries(canvasId, data, color) {
  const canvas = document.getElementById(canvasId);
  const wrap = canvas.parentElement;
  
  // Resize canvas to match its CSS dimensions crisp rendering
  if (canvas.width !== wrap.clientWidth || canvas.height !== wrap.clientHeight) {
    canvas.width = wrap.clientWidth;
    canvas.height = wrap.clientHeight;
  }
  
  const ctx = canvas.getContext("2d");
  const w = canvas.width;
  const h = canvas.height;
  const left = 28;
  const right = w - 4;
  const top = 10;
  const bottom = h - 16;

  ctx.clearRect(0, 0, w, h);
  drawGrid(ctx, w, h, left, top, right, bottom);

  if (data.length < 2) return;

  let min = Math.min(...data), max = Math.max(...data);
  if (max - min < 1) max = min + 1;
  const pad = (max - min) * 0.15;
  min -= pad; max += pad;

  ctx.fillStyle = "#94a3b8";
  ctx.font = "500 10px system-ui";
  ctx.fillText(max.toFixed(1), 0, top + 4);
  ctx.fillText(min.toFixed(1), 0, bottom + 4);

  ctx.strokeStyle = color;
  ctx.lineWidth = 2.5;
  ctx.lineCap = "round";
  ctx.lineJoin = "round";
  ctx.beginPath();

  for (let i = 0; i < data.length; i++) {
    const x = left + ((right - left) * i) / (data.length - 1);
    const y = bottom - ((data[i] - min) / (max - min)) * (bottom - top);
    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  }
  ctx.stroke();
}

function renderCharts() {
  drawSeries("tempChart", charts.temp, "#f97316"); // Orange
  drawSeries("humChart", charts.hum, "#0ea5e9");   // Blue
  drawSeries("aqiChart", charts.aqi, "#8b5cf6");   // Purple
}

function updateDemoUI(d) {
  demoHighRiskEnabled = !!d.demo_high_risk;

  setText("demoBadge", "Demo Mode: " + (demoHighRiskEnabled ? "ON" : "OFF"));
  document.getElementById("demoBadge").className = demoHighRiskEnabled ? "demo-pill on" : "demo-pill";

  const ledOn = !!d.led_on;
  setText("ledBadge", "LED: " + (ledOn ? "ON" : "OFF"));
  document.getElementById("ledBadge").className = ledOn ? "demo-pill on" : "demo-pill";
}

function updateInsights(d) {
  setText("storyNow", `Environment is currently measuring ${d.temperature.toFixed(1)}\xB0C / ${d.humidity.toFixed(1)}% humidity. AQI is categorized as ${d.aqi_label} (${d.aqi_raw}) with a ${getTrend()} trend.`);
  setText("storyAction", `Purifier: ${d.purifier_state} \u2014 ${d.purifier_reason} (Risk: ${d.risk_score.toFixed(2)})`);
}

async function setDemoHighRisk(enable) {
  try {
    const mode = enable ? "on" : "off";
    const res = await fetch("/api/demo/high-risk/set?value=" + mode + "&ts=" + Date.now(), { cache: "no-store" });
    if (!res.ok) return;
    await refresh();
  } catch (err) {
    // Keep UI responsive even if toggle request fails.
  }
}

async function refresh() {
  if (pollBusy) return;
  pollBusy = true;
  try {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 2500);
    const res = await fetch("/api/data?ts=" + Date.now(), { signal: ctrl.signal, cache: "no-store" });
    clearTimeout(timer);

    const d = await res.json();
    setText("tempNow", d.temperature.toFixed(1));
    setText("humNow", d.humidity.toFixed(1));
    setText("aqiNow", String(d.aqi_raw));
    setText("aqiLabel", d.aqi_label);
    setText("purifierState", d.purifier_state);

    if (d.prediction_available) {
      setText("tempPred", d.predicted_temperature.toFixed(1));
      setText("humPred", d.predicted_humidity.toFixed(1));
      setText("aqiPred", Math.round(d.predicted_aqi));
    }

    pushData(charts.temp, d.temperature);
    pushData(charts.hum, d.humidity);
    pushData(charts.aqi, d.aqi_raw);
    renderCharts();
    updateInsights(d);
    updateDemoUI(d);

    document.getElementById("statusDot").className = "dot ok";
    setText("statusText", "Live");
    setText("lastUpdate", "Updated: " + new Date().toLocaleTimeString());
  } catch (err) {
    document.getElementById("statusDot").className = "dot bad";
    setText("statusText", "Disconnected");
  }
  pollBusy = false;
}

// Window resize handler to instantly re-render canvas sizes
window.addEventListener('resize', renderCharts);

refresh();
setInterval(refresh, 3500);
</script>
</body>
</html>
)rawliteral");

  delay(1);
  client.stop();
}

void getPredictions() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected. Skipping prediction request.");
    return;
  }

  HTTPClient http;
  http.begin(API_ENDPOINT);
  http.addHeader("Content-Type", "application/json");

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();
  int mq135Raw = analogRead(MQ135PIN);

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("Failed to read from DHT sensor! Skipping prediction request.");
    http.end();
    return;
  }

  char jsonBuffer[128];
  snprintf(jsonBuffer, sizeof(jsonBuffer),
           "{\"temperature\": %.2f, \"humidity\": %.2f, \"aqi\": %d}",
           temperature, humidity, mq135Raw);

  int httpResponseCode = http.POST(jsonBuffer);

  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.println("\n--- Prediction Results ---");
    Serial.println(response);
    Serial.println("------------------------");

    int predStart = response.indexOf("\"next_day_predictions\":");
    if (predStart != -1) {
      String predSection = response.substring(predStart);

      int aqiIndex = predSection.indexOf("\"aqi\":");
      int humidityIndex = predSection.indexOf("\"humidity\":");
      int temperatureIndex = predSection.indexOf("\"temperature\":");

      if (aqiIndex != -1 && humidityIndex != -1 && temperatureIndex != -1) {
        int aqiStart = aqiIndex + 6;
        int aqiEnd = predSection.indexOf(",", aqiStart);
        if (aqiEnd == -1) aqiEnd = predSection.indexOf("}", aqiStart);
        String aqiStr = predSection.substring(aqiStart, aqiEnd);
        aqiStr.trim();
        predictedAQI = aqiStr.toFloat();

        int humStart = humidityIndex + 11;
        int humEnd = predSection.indexOf(",", humStart);
        if (humEnd == -1) humEnd = predSection.indexOf("}", humStart);
        String humStr = predSection.substring(humStart, humEnd);
        humStr.trim();
        predictedHumidity = humStr.toFloat();

        int tempStart = temperatureIndex + 14;
        int tempEnd = predSection.indexOf("}", tempStart);
        if (tempEnd == -1) tempEnd = predSection.indexOf(",", tempStart);
        String tempStr = predSection.substring(tempStart, tempEnd);
        tempStr.trim();
        predictedTemperature = tempStr.toFloat();

        predictionAvailable = true;

        Serial.println("Predictions parsed successfully:");
        Serial.printf("  Predicted Temperature: %.2f C\n", predictedTemperature);
        Serial.printf("  Predicted Humidity: %.2f %%\n", predictedHumidity);
        Serial.printf("  Predicted AQI: %.2f\n", predictedAQI);
      } else {
        Serial.println("Failed to find prediction fields in response");
      }
    } else {
      Serial.println("Failed to find 'next_day_predictions' in response");
    }
  } else {
    Serial.printf("Error on sending POST: %s\n", http.errorToString(httpResponseCode).c_str());
  }

  http.end();
}

void setup() {
  Serial.begin(115200);

  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);

  Serial.println("Initializing sensors...");
  dht.begin();
  delay(2000);

  float initHumidity = dht.readHumidity();
  float initTemp = dht.readTemperature();
  if (!isnan(initHumidity) && !isnan(initTemp)) {
    Serial.printf("Initial Temperature: %.1f C\n", initTemp);
    Serial.printf("Initial Humidity: %.1f %%\n", initHumidity);
  } else {
    Serial.println("Initial sensor read failed.");
  }

  connectToWiFi();
  getPredictions();
}

void loop() {
  static unsigned long lastPredictionTime = 0;
  unsigned long currentMillis = millis();

  WiFiClient client = server.available();
  if (client) {
    handleClient(client);
  }

  if (currentMillis - lastPredictionTime >= API_INTERVAL) {
    getPredictions();
    lastPredictionTime = currentMillis;
  }
}
