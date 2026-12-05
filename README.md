# Smart Waste Bin Monitor

An IoT-based Smart Waste Bin Monitoring System built with **ESP32**, **HC-SR04 Ultrasonic Sensor**, **16×2 I2C LCD**, **MQTT**, and **Node-RED Dashboard 2.0**, with planned **GSM SMS alert** integration.

---

## Features

- **Real-time Fill-Level Sensing:** Measures bin fill percentage using an HC-SR04 ultrasonic sensor (`5 cm` = `100% FULL`, `35 cm` = `0% LOW`).
- **On-Device Status Display:** Shows live fill percentage and bin status (`LOW`, `HALF`, `FULL`) on a 16×2 I2C LCD (`0x27`).
- **MQTT Telemetry:** Publishes JSON payloads every 3 seconds to `broker.hivemq.com:1883` on topic `smartbin/chennai/project01/bin01`.
- **Web Dashboard:** Visualizes live fill levels, status, and telemetry in Node-RED Dashboard 2.0 (`@flowfuse/node-red-dashboard`).
- **Wokwi Simulation Ready:** Includes `diagram.json` and `wokwi-project.txt` for browser/VS Code simulation without physical hardware.
- **GSM SMS Alerts (Stage 5):** Includes `sketch_stage5_gsm.ino` for SMS alert integration.

---

## Project Structure

```text
Smart-Waste-Bin-Monitor/
├── README.md
├── LICENSE
├── Smart_Waste_Bin_Monitor/
│   ├── docs/
│   │   └── RUNBOOK.md
│   ├── firmware/
│   │   ├── sketch.ino
│   │   ├── sketch_stage5_gsm.ino
│   │   ├── diagram.json
│   │   ├── libraries.txt
│   │   └── wokwi-project.txt
│   └── nodered/
│       ├── node-red-stage5-flow.json
│       └── archive/
├── firmware/
├── simulation/
├── dashboard/
└── documentation/
```

---

## Hardware & Pinout

| Component | Pin / Address | ESP32 GPIO |
| --- | --- | --- |
| HC-SR04 Ultrasonic Sensor | `TRIG` | GPIO 5 |
| HC-SR04 Ultrasonic Sensor | `ECHO` | GPIO 18 |
| 16×2 I2C LCD (`0x27`) | `SDA` | GPIO 21 |
| 16×2 I2C LCD (`0x27`) | `SCL` | GPIO 22 |

---

## Telemetry & Thresholds

- **MQTT Broker:** `broker.hivemq.com:1883`
- **Topic:** `smartbin/chennai/project01/bin01`
- **Sample Payload:**
  ```json
  {"bin_id":"BIN01","distance":20.00,"fill":50,"status":"HALF"}
  ```
- **Calibration:**
  - `EMPTY_DISTANCE`: `35.0 cm` (`0%` fill)
  - `FULL_DISTANCE`: `5.0 cm` (`100%` fill)
  - `LOW`: `fill < 50%`
  - `HALF`: `50% <= fill < 80%`
  - `FULL`: `fill >= 80%`

---

## Quick Start

1. **Start Node-RED**
   ```powershell
   node-red
   ```
   Open `http://localhost:1880`, import the Node-RED flow JSON, and click **Deploy**.

2. **Run Simulation or Upload Firmware**
   - Open `Smart_Waste_Bin_Monitor/firmware/diagram.json` and `sketch.ino` in **Wokwi** (with `LiquidCrystal I2C` and `PubSubClient` from `libraries.txt`), or flash `sketch.ino` to your ESP32.

3. **View Dashboard**
   - Open `http://localhost:1880/dashboard/smart-waste-bin` and adjust the HC-SR04 distance slider to see live updates every 3 seconds.

For detailed setup, calibration, and troubleshooting, see [RUNBOOK.md](Smart_Waste_Bin_Monitor/docs/RUNBOOK.md).

---

## License

This project is licensed under the terms of the [LICENSE](LICENSE) file.
