# Smart Waste Bin Monitor — Runbook

## 1. Architecture Overview
- **Device:** ESP32 DevKit C v4 ([sketch.ino](sketch.ino), [diagram.json](diagram.json))
- **Sensors & Display:**
  - HC-SR04 Ultrasonic Sensor (`TRIG`: GPIO 5, `ECHO`: GPIO 18)
  - 16×2 I2C LCD (`0x27`, `SDA`: GPIO 21, `SCL`: GPIO 22)
- **Telemetry:** Publishes JSON every 3 seconds to `broker.hivemq.com:1883` on topic `smartbin/chennai/project01/bin01`:
  ```json
  {"bin_id":"BIN01","distance":20.00,"fill":50,"status":"HALF"}
  ```
- **Dashboard:** Node-RED Dashboard 2.0 ([node-red-flow.json](node-red-flow.json))

---

## 2. Prerequisites
- **Wokwi** (online simulator or VS Code Wokwi extension) with libraries from [libraries.txt](libraries.txt):
  - `LiquidCrystal I2C`
  - `PubSubClient`
- **Node-RED** with `@flowfuse/node-red-dashboard` installed.

---

## 3. Startup Procedure

### Step 1: Start Node-RED & Import Flow
1. Start Node-RED:
   ```powershell
   node-red
   ```
2. Open the editor at `http://localhost:1880`.
3. Import `node-red-flow.json` (**☰ Menu → Import**).
4. Click **Deploy** and confirm the **Smart Bin 01 Telemetry** node shows **connected**.

### Step 2: Start ESP32 Simulation
1. Open the project in Wokwi (or upload `sketch.ino` to your ESP32).
2. Start the simulation.
3. Wait for the LCD to show:
   - `SMART WASTE BIN`
   - `Connecting MQTT` → `MQTT Connected`
   - Live `Fill: XX%` and `Status: LOW/HALF/FULL`

### Step 3: Open Dashboard
- Navigate to `http://localhost:1880/dashboard/smart-waste-bin`.
- Adjust the HC-SR04 distance slider in Wokwi (`5 cm` = `100% FULL`, `35 cm` = `0% LOW`) and verify updates appear every 3 seconds.

---

## 4. Calibration & Thresholds
Defined in `sketch.ino`:
- `EMPTY_DISTANCE = 35.0` cm (`0%` fill)
- `FULL_DISTANCE = 5.0` cm (`100%` fill)
- Valid range: `0` to `45.0` cm
- Status thresholds:
  - `FULL`: `fill >= 80%`
  - `HALF`: `50% <= fill < 80%`
  - `LOW`: `fill < 50%`

---

## 5. Troubleshooting

| Symptom | Cause | Resolution |
| --- | --- | --- |
| `Invalid sensor reading` in Serial | Distance `< 0` or `> 45.0` cm, or sensor timeout | Move object within `5–35 cm` (or adjust `45.0` limit in `sketch.ino`). |
| MQTT keeps disconnecting (`state=-2` / `-4`) | Duplicate `clientId` (`SmartBin_ESP32_01`) on public broker or network issue | Append a unique suffix/MAC address to `clientId` in `sketch.ino`. |
| Dashboard shows no data | Topic mismatch or `mqtt in` not connected | Verify topic is `smartbin/chennai/project01/bin01` and check **Raw Telemetry** debug node in Node-RED. |
| `Flows stopped due to missing node types` | Missing `@flowfuse/node-red-dashboard` | Install `@flowfuse/node-red-dashboard` via **Manage palette → Install** and restart Node-RED. |
