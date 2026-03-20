# Casa Box: Automated Aquatic Water Quality Monitor 

An ESP32-based, fully automated system designed to monitor and regulate water parameters for aquatic life (specifically crayfish and fish). This system features a local web dashboard for live data visualization, automated partial water changes for pH control, temperature regulation, and SMS alerts for critical hardware states.

## Features

* **Automated pH Regulation:** Utilizes an analog pH sensor to monitor water chemistry. If levels fall out of the safe 7.0 - 8.5 range, the system triggers a submersible pump to execute an automated partial water change and filtration cycle.
* **Auto-Refill & Drain System:** Uses an HC-SR04 ultrasonic sensor to monitor tank depth. Automatically triggers an R385 refill pump when water is low, and drains water if overflow is imminent.
* **Temperature Control:** Monitors water temperature via a waterproof DS18B20 probe and actively engages a Peltier cooler relay if the temperature exceeds 28.0°C.
* **Live Web Dashboard:** Hosts a localized HTML/JS dashboard on the ESP32 featuring real-time, dynamic plotting via Chart.js.
* **GSM SMS Alerts:** Integrates a SIM800L module to instantly text users during critical system states (e.g., low water, overflow warnings, and refill completions).

## Hardware Requirements

* **Microcontroller:** ESP32 Development Board (38-pin used in this project)
* **Sensors:**
  * DS18B20 Waterproof Temperature Sensor (Requires 4.7k or 5k pull-up resistor)
  * Analog pH Sensor Kit (Probe + Signal Conditioning Module)
  * HC-SR04 Ultrasonic Distance Sensor (Requires 1k and 2k resistors for 5V to 3.3V logic level shifting)
* **Actuators & Modules:**
  * SIM800L GSM Module
  * 4-Channel 5V Relay Module
  * 5V Submersible Pump
  * 12V R385 Diaphragm Water Pump (Refill)
  * Peltier Thermoelectric Cooler

## Pin Configuration

| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| **DS18B20 Data (Temp)** | GPIO 14 | Safe boot pin. Requires 5k pull-up to 3.3V. |
| **Peltier Cooler Relay** | GPIO 4 | Connects to Relay IN2 |
| **Submersible Pump Relay** | GPIO 16 | Connects to Relay IN3 (Drains/Filters) |
| **Refill Pump Relay** | GPIO 21 | Connects to Relay IN4 (Refills from reservoir) |
| **Ultrasonic TRIG** | GPIO 18 | Direct 3.3V connection |
| **Ultrasonic ECHO** | GPIO 19 | **MUST** use a voltage divider (1k/2k) to step 5V down to 3.3V |
| **pH Sensor Analog In** | GPIO 34 | ADC pin |
| **SIM800L RX** | GPIO 26 | |
| **SIM800L TX** | GPIO 27 | |

## Installation & Setup

1. **Clone or Download** this repository.
2. Open the `.ino` file in the Arduino IDE.
3. **Install Required Libraries** via the Arduino Library Manager:
   * `OneWire` by Paul Stoffregen
   * `DallasTemperature` by Miles Burton
4. **Update Credentials:** At the top of the code, replace the placeholders with your actual network credentials and phone number:
   ```cpp
   const char* ssid = "YOUR_WIFI_SSID";
   const char* password = "YOUR_WIFI_PASSWORD";
   String phoneNumber = "+YOUR_PHONE_NUMBER"; // Include country code
