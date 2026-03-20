#include <OneWire.h>
#include <DallasTemperature.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <WebServer.h>

// --- System Credentials (CHANGE THESE BEFORE UPLOADING) ---
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
String phoneNumber = "+YOUR_PHONE_NUMBER"; // Include country code, e.g., +1234567890

// --- Pin Definitions ---
const int tempSensorPin = 14;      // DS18B20 on safe GPIO 14
const int relayTempPin = 4;        // Channel 2 (IN2): Peltier Cooler
const int relaySubPumpPin = 16;    // Channel 3 (IN3): Submersible Pump (Dual Purpose)
const int relayRefillPumpPin = 21; // Channel 4 (IN4): R385 REFILL Pump
const int trigPin = 18;            
const int echoPin = 19;            
const int phPin = 34;        
const int gsmRxPin = 26;
const int gsmTxPin = 27;

// --- Thresholds ---
const float safeTempLowerLimit = 24.0;
const float safeTempUpperLimit = 28.0;
const float phSafeLowerLimit = 7.0;    
const float phSafeUpperLimit = 8.5;    
const float lowWaterDistanceCm = 18.0;     
const float refillResetDistanceCm = 13.0;  
const float criticalHighWaterDist = 12.0;   

// --- Global Data Variables ---
float currentTemp = 0.0;
float currentPh = 0.0;
float currentDistance = 0.0;
bool tempError = false;

// String states for Web Dashboard
String tempStatusStr = "OFF";
String subPumpStatusStr = "OFF";
String refillStatusStr = "OFF";
String waterStatusStr = "SAFE";

// --- SMS & State Flags ---
bool lowWaterSmsSent = false;
bool highWaterSmsSent = false;
bool isRefilling = false; 

// --- Instances ---
OneWire oneWire(tempSensorPin);
DallasTemperature sensors(&oneWire);
HardwareSerial sim800l(2);
WebServer server(80); 

// --- pH Calibration Variables ---
// Note: Perform a two-point calibration to find your specific RAW values
int RAW_NEUTRAL = 1303;
float PH_NEUTRAL = 7.4;
int RAW_ACID = 2254;
float PH_ACID = 2.5;
float pH_slope;
float pH_intercept;

// Timers
unsigned long previousMillis = 0;
const long interval = 2000;

// ==========================================
// HTML & CSS DESIGN (Stored in Program Memory)
// ==========================================
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Water Quality Monitor</title>
  <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
  <style>
    body { font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; background-color: #f4f7f6; color: #2c3e50; margin: 0; padding: 20px; }
    h1 { text-align: center; color: #2c3e50; margin-bottom: 25px; font-weight: 600;}
    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 20px; max-width: 1000px; margin: 0 auto; }
    .card { background: white; padding: 20px; border-radius: 12px; box-shadow: 0 4px 10px rgba(0,0,0,0.04); text-align: center; border-top: 4px solid #ccc; transition: transform 0.2s;}
    .card:hover { transform: translateY(-2px); }
    .chart-card { grid-column: 1 / -1; padding: 15px 20px; }
    h3 { margin-top: 0; color: #7f8c8d; font-weight: 500; font-size: 1.1em; line-height: 1.4; }
    .safe-range-text { font-size: 0.75em; font-weight: normal; color: #95a5a6; display: block;}
    .value { font-size: 2.2em; font-weight: bold; margin: 10px 0; color: #2c3e50; }
    .relay-status { font-size: 0.85em; color: #555; background: #f8f9fa; padding: 6px 12px; border-radius: 6px; display: inline-block; margin-top: 5px;}
    .state-badge { font-size: 1.1em; font-weight: bold; padding: 10px 20px; border-radius: 8px; display: inline-block; margin-top: 5px; width: 80%;}
    .safe { background-color: #d4edda; color: #155724; border: 1px solid #c3e6cb;}
    .active { background-color: #cce5ff; color: #004085; border: 1px solid #b8daff;}
    .danger { background-color: #f8d7da; color: #721c24; border: 1px solid #f5c6cb;}
    .error { color: #e74c3c; }
    canvas { max-height: 250px; }
  </style>
</head>
<body>
  <h1>Live Water Dashboard</h1>
  <div class="grid">
    <div class="card" style="border-top-color: #e67e22;">
      <h3>Temperature <span class="safe-range-text">(Safe: 24.0 - 28.0 &deg;C)</span></h3>
      <div class="value" id="tempVal">-- &deg;C</div>
      <div class="relay-status" id="tempStat">Cooler: --</div>
    </div>
    <div class="card" style="border-top-color: #9b59b6;">
      <h3>pH Level <span class="safe-range-text">(Safe: 7.0 - 8.5)</span></h3>
      <div class="value" id="phVal">--</div>
      <div class="relay-status" id="phStat">Sub. Pump: --</div>
    </div>
    <div class="card" style="border-top-color: #3498db;">
      <h3>Water Level <span class="safe-range-text">(Safe: 12.0 - 18.0 cm)</span></h3>
      <div class="value" id="waterVal">-- cm</div>
      <div class="relay-status" id="waterStat">Refill: --</div>
    </div>
    
    <div class="card chart-card">
       <canvas id="tempChart"></canvas>
    </div>
    <div class="card chart-card">
       <canvas id="phChart"></canvas>
    </div>

    <div class="card" style="border-top-color: #2ecc71; grid-column: 1 / -1;">
      <h3>System State</h3>
      <div class="state-badge safe" id="sysState">LOADING...</div>
    </div>
  </div>

  <script>
    const maxDataPoints = 30; 
    
    const tempCtx = document.getElementById('tempChart').getContext('2d');
    const tempChart = new Chart(tempCtx, {
        type: 'line',
        data: { labels: [], datasets: [{ label: 'Temperature (C)', data: [], borderColor: '#e67e22', backgroundColor: 'rgba(230, 126, 34, 0.1)', borderWidth: 2, tension: 0.4, fill: true, pointRadius: 2 }] },
        options: { responsive: true, maintainAspectRatio: false, scales: { y: { suggestedMin: 20, suggestedMax: 32 } }, animation: { duration: 0 } }
    });

    const phCtx = document.getElementById('phChart').getContext('2d');
    const phChart = new Chart(phCtx, {
        type: 'line',
        data: { labels: [], datasets: [{ label: 'pH Level', data: [], borderColor: '#9b59b6', backgroundColor: 'rgba(155, 89, 182, 0.1)', borderWidth: 2, tension: 0.4, fill: true, pointRadius: 2 }] },
        options: { responsive: true, maintainAspectRatio: false, scales: { y: { suggestedMin: 5, suggestedMax: 9 } }, animation: { duration: 0 } }
    });

    setInterval(function() {
      fetch('/data').then(response => response.json()).then(data => {
        let now = new Date().toLocaleTimeString([], {hour: '2-digit', minute:'2-digit', second:'2-digit'});

        if(data.temp === "ERROR") {
           document.getElementById('tempVal').innerHTML = '<span class="error">ERROR</span>';
        } else {
           document.getElementById('tempVal').innerHTML = data.temp + ' &deg;C';
           
           if(tempChart.data.labels.length > maxDataPoints) {
               tempChart.data.labels.shift();
               tempChart.data.datasets[0].data.shift();
           }
           tempChart.data.labels.push(now);
           tempChart.data.datasets[0].data.push(parseFloat(data.temp));
           tempChart.update();
        }
        
        document.getElementById('phVal').innerHTML = data.ph;
        document.getElementById('waterVal').innerHTML = data.water + ' cm';
        
        if(phChart.data.labels.length > maxDataPoints) {
            phChart.data.labels.shift();
            phChart.data.datasets[0].data.shift();
        }
        phChart.data.labels.push(""); 
        phChart.data.datasets[0].data.push(parseFloat(data.ph));
        phChart.update();

        document.getElementById('tempStat').innerHTML = 'Cooler: <b>' + data.tempStat + '</b>';
        document.getElementById('phStat').innerHTML = 'Sub. Pump: <b>' + data.phStat + '</b>';
        document.getElementById('waterStat').innerHTML = 'Refill Pump: <b>' + data.refillStat + '</b>';
        
        let sysStateEl = document.getElementById('sysState');
        sysStateEl.innerHTML = data.waterState;
        
        if(data.waterState.includes("SAFE")) { 
            sysStateEl.className = "state-badge safe"; 
        } else if(data.waterState.includes("ACTIVE") || data.waterState.includes("REFILLING")) { 
            sysStateEl.className = "state-badge active"; 
        } else { 
            sysStateEl.className = "state-badge danger"; 
        }
      }).catch(err => console.log(err));
    }, 2000); 
  </script>
</body>
</html>
)rawliteral";

// ==========================================
// WEB SERVER HANDLERS & SETUP
// ==========================================
void handleRoot() { server.send(200, "text/html", index_html); }

void handleData() {
  String json = "{";
  if(tempError) { json += "\"temp\":\"ERROR\","; } 
  else { json += "\"temp\":\"" + String(currentTemp, 1) + "\","; }
  json += "\"tempStat\":\"" + tempStatusStr + "\",";
  json += "\"ph\":\"" + String(currentPh, 2) + "\",";
  json += "\"phStat\":\"" + subPumpStatusStr + "\",";
  json += "\"water\":\"" + String(currentDistance, 1) + "\",";
  json += "\"refillStat\":\"" + refillStatusStr + "\",";
  json += "\"waterState\":\"" + waterStatusStr + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void sendSMS(String message) {
  Serial.println("\n>>> INITIATING GSM COMMUNICATION <<<");
  sim800l.println("AT+CMGF=1");
  delay(1000);
  sim800l.print("AT+CMGS=\"");
  sim800l.print(phoneNumber);
  sim800l.println("\"");
  delay(1000);
  sim800l.print(message);
  delay(100);
  sim800l.write(26);
  delay(3000);      
  Serial.println(">>> SMS COMMAND SENT! <<<\n");
}

void setup() {
  Serial.begin(115200);
  sim800l.begin(9600, SERIAL_8N1, gsmRxPin, gsmTxPin);
  pinMode(relayTempPin, OUTPUT); pinMode(relaySubPumpPin, OUTPUT); pinMode(relayRefillPumpPin, OUTPUT);
  pinMode(trigPin, OUTPUT); pinMode(echoPin, INPUT);
  digitalWrite(relayTempPin, HIGH); digitalWrite(relaySubPumpPin, HIGH); digitalWrite(relayRefillPumpPin, HIGH);
  sensors.begin();
  
  pH_slope = (PH_NEUTRAL - PH_ACID) / (float)(RAW_NEUTRAL - RAW_ACID);  
  pH_intercept = PH_NEUTRAL - (pH_slope * RAW_NEUTRAL);

  Serial.println("\n--- Water Quality Monitor Starting ---");
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Hotspot: ");
  int wifiAttempts = 0;
  while (WiFi.status() != WL_CONNECTED && wifiAttempts < 20) { delay(500); Serial.print("."); wifiAttempts++; }
  
  if(WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi Connected!");
    Serial.print(">>> OPEN YOUR BROWSER AND GO TO: http://"); Serial.println(WiFi.localIP()); Serial.println("<<<");
  } else { Serial.println("\nWiFi Connection Failed. Continuing offline mode..."); }

  server.on("/", handleRoot); server.on("/data", handleData); server.begin();
  Serial.println("Initializing GSM Module... Please wait 3 seconds.");
  delay(3000); sim800l.println("AT"); Serial.println("System Ready. Starting Live Monitor...\n");
}

void loop() {
  server.handleClient();
  unsigned long currentMillis = millis();
  
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    digitalWrite(trigPin, LOW); delayMicroseconds(2); digitalWrite(trigPin, HIGH); delayMicroseconds(10); digitalWrite(trigPin, LOW);
    long duration = pulseIn(echoPin, HIGH, 30000);
    currentDistance = (duration == 0) ? 999.0 : duration * 0.034 / 2;

    sensors.requestTemperatures();
    currentTemp = sensors.getTempCByIndex(0);
    tempError = (currentTemp == DEVICE_DISCONNECTED_C);
    
    long total = 0;
    for(int i=0; i<10; i++) { total += analogRead(phPin); delay(10); }
    currentPh = (pH_slope * (total / 10.0)) + pH_intercept;

    tempStatusStr = "OFF (Temp safe)"; subPumpStatusStr = "OFF (Standby)"; refillStatusStr = "OFF (Standby)"; waterStatusStr = "SAFE (Normal Operation)";

    if (currentDistance > lowWaterDistanceCm) {
      isRefilling = true; waterStatusStr = "CRITICAL LOW (Auto-Refilling...)";
      digitalWrite(relaySubPumpPin, HIGH); digitalWrite(relayRefillPumpPin, LOW);   
      subPumpStatusStr = "BLOCKED (Water too low)"; refillStatusStr = "ON (Refilling tank)";
      
      if (!lowWaterSmsSent) {
        sendSMS("SYSTEM ALERT: Water level is LOW. Auto-refill activated. Temp: " + String(currentTemp, 1) + "C, pH: " + String(currentPh, 2));
        lowWaterSmsSent = true;
      }
    } else if (currentDistance < criticalHighWaterDist) {
      isRefilling = false; waterStatusStr = "CRITICAL HIGH (Auto-Draining...)";
      digitalWrite(relayRefillPumpPin, HIGH); digitalWrite(relaySubPumpPin, LOW);     
      subPumpStatusStr = "ON (Draining overflow)"; refillStatusStr = "BLOCKED (Overflow danger)";
      
      if (!highWaterSmsSent) {
        sendSMS("SYSTEM ALERT: Tank is overflowing! Submersible pump activated to drain.");
        highWaterSmsSent = true;
      }
    } else {
      highWaterSmsSent = false;
      if (currentDistance <= refillResetDistanceCm) {
        if (isRefilling) { sendSMS("SYSTEM UPDATE: Refill complete. Water level is back to normal."); }
        isRefilling = false; lowWaterSmsSent = false; 
      }

      if (isRefilling) {
        waterStatusStr = "REFILLING (Awaiting target level)...";
        digitalWrite(relayRefillPumpPin, LOW); digitalWrite(relaySubPumpPin, HIGH);   
        subPumpStatusStr = "BLOCKED (Refill in progress)"; refillStatusStr = "ON (Refilling tank)";
      } else {
        digitalWrite(relayRefillPumpPin, HIGH); refillStatusStr = "OFF (Standby)";
        if (currentPh < phSafeLowerLimit || currentPh > phSafeUpperLimit) {
          digitalWrite(relaySubPumpPin, LOW); subPumpStatusStr = "ON (Filtering pH)"; waterStatusStr = "ACTIVE (Adjusting pH)"; 
        } else {
          digitalWrite(relaySubPumpPin, HIGH); subPumpStatusStr = "OFF (Standby)"; waterStatusStr = "SAFE (Normal Operation)";
        }
      }
    }

    if (!tempError && currentTemp > safeTempUpperLimit) {
      digitalWrite(relayTempPin, LOW); tempStatusStr = "ON (Cooling down)";
    } else {
      digitalWrite(relayTempPin, HIGH); tempStatusStr = "OFF (Temp safe)";
    }

    Serial.println("===============================================================");
    Serial.print("[TEMP]   "); if(tempError) Serial.print("ERROR"); else { Serial.print(currentTemp, 1); Serial.print(" C"); }
    Serial.println("\t (Safe: 24.0-28.0 C)   -> Cooler: " + tempStatusStr);
    
    Serial.print("[ pH ]   "); Serial.print(currentPh, 2); 
    Serial.println("\t (Safe: 7.0-8.5)       -> Sub Pump: " + subPumpStatusStr);
    
    Serial.print("[WATER]  "); Serial.print(currentDistance, 1); 
    Serial.println(" cm\t (Safe: 12.0-18.0 cm)  -> Refill: " + refillStatusStr);
    
    Serial.print("         State: "); Serial.println(waterStatusStr);
    Serial.println("===============================================================\n");
  }
}