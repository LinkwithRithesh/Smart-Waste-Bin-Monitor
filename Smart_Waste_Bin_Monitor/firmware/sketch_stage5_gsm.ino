#include <WiFi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include "mbedtls/md.h"

#define TRIG_PIN 5
#define ECHO_PIN 18
#define SIM800_RX 16
#define SIM800_TX 17

LiquidCrystal_I2C lcd(0x27, 16, 2);
HardwareSerial sim800(2);
Preferences prefs;

const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;

const char* BIN_ID = "BIN01";
const char* TOPIC_TELEMETRY = "smartbin/chennai/project01/bin01";
const char* TOPIC_GSM_CMD   = "smartbin/chennai/project01/gsm/cmd/BIN01";
const char* TOPIC_GSM_RES   = "smartbin/chennai/project01/gsm/result/BIN01";
const char* TOPIC_GSM_HLTH  = "smartbin/chennai/project01/gsm/health/BIN01";

const char* SHARED_SECRET = "CHANGE_ME_SECRET_TOKEN";
const char* SMS_ALLOWLIST[] = { "+919000000001", "+919000000002" };
const int ALLOWLIST_COUNT = 2;
const int MAX_SMS_PER_HOUR = 5;
const int MAX_SMS_PER_DAY  = 20;

const float EMPTY_DISTANCE = 35.0;
const float FULL_DISTANCE  = 5.0;

WiFiClient espClient;
PubSubClient client(espClient);

struct SmsJob {
  char jobId[40];
  int recipientIndex;
  char text[161];
};
QueueHandle_t smsQueue;
String processedJobs[20];
int processedIdx = 0;

int smsCountHour = 0, smsCountDay = 0;
unsigned long lastHourReset = 0, lastDayReset = 0;
String lastSmsResult = "NONE";
bool gsmReady = false;
int csqVal = 99, cregStat = 0;
String simStatus = "UNKNOWN";

bool isTimeSynced() {
  time_t now = time(nullptr);
  return now > 1700000000; // After Nov 2023
}

bool verifyHmac(const String& payload, const char* hexToken) {
  if (!hexToken || strlen(hexToken) != 64) return false;
  byte hmac[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&ctx, (const unsigned char*)SHARED_SECRET, strlen(SHARED_SECRET));
  mbedtls_md_hmac_update(&ctx, (const unsigned char*)payload.c_str(), payload.length());
  mbedtls_md_hmac_finish(&ctx, hmac);
  mbedtls_md_free(&ctx);

  char expected[65];
  for (int i = 0; i < 32; i++) sprintf(expected + i * 2, "%02x", hmac[i]);
  expected[64] = 0;

  // Constant-time comparison
  uint8_t diff = 0;
  for (int i = 0; i < 64; i++) diff |= (uint8_t)expected[i] ^ (uint8_t)tolower(hexToken[i]);
  return diff == 0;
}

void saveNvsState() {
  prefs.begin("smartbin", false);
  prefs.putInt("hCnt", smsCountHour);
  prefs.putInt("dCnt", smsCountDay);
  prefs.putULong("hWin", lastHourReset);
  prefs.putULong("dWin", lastDayReset);
  prefs.putInt("pIdx", processedIdx);
  for (int i = 0; i < 20; i++) {
    prefs.putString(("j" + String(i)).c_str(), processedJobs[i]);
  }
  prefs.end();
}

void loadNvsState() {
  prefs.begin("smartbin", true);
  smsCountHour = prefs.getInt("hCnt", 0);
  smsCountDay = prefs.getInt("dCnt", 0);
  lastHourReset = prefs.getULong("hWin", 0);
  lastDayReset = prefs.getULong("dWin", 0);
  processedIdx = prefs.getInt("pIdx", 0);
  for (int i = 0; i < 20; i++) {
    processedJobs[i] = prefs.getString(("j" + String(i)).c_str(), "");
  }
  prefs.end();
}

bool waitAtResponse(const char* expected, unsigned long timeoutMs, String &out) {
  unsigned long start = millis();
  out = "";
  while (millis() - start < timeoutMs) {
    while (sim800.available()) {
      out += (char)sim800.read();
      if (out.indexOf(expected) != -1) return true;
      if (out.indexOf("ERROR") != -1) return false;
    }
    vTaskDelay(20 / portTICK_PERIOD_MS);
  }
  return false;
}

void publishSmsResult(const char* jobId, const char* state, const char* cmsRef, const char* err) {
  StaticJsonDocument<256> doc;
  doc["job_id"] = jobId;
  doc["bin_id"] = BIN_ID;
  doc["state"] = state;
  doc["cms_ref"] = cmsRef;
  doc["error"] = err;
  doc["ts"] = (unsigned long)time(nullptr);
  char buf[256];
  serializeJson(doc, buf);
  client.publish(TOPIC_GSM_RES, buf);
  lastSmsResult = String(state);
}

void gsmTask(void *pvParameters) {
  String resp;
  sim800.begin(9600, SERIAL_8N1, SIM800_RX, SIM800_TX);
  vTaskDelay(2000 / portTICK_PERIOD_MS);
  sim800.println("AT"); waitAtResponse("OK", 2000, resp);
  sim800.println("ATE0"); waitAtResponse("OK", 2000, resp);
  sim800.println("AT+CMGF=1"); waitAtResponse("OK", 2000, resp);

  SmsJob job;
  for (;;) {
    sim800.println("AT+CPIN?");
    simStatus = waitAtResponse("READY", 2000, resp) ? "READY" : "NOT_READY";
    sim800.println("AT+CREG?");
    if (waitAtResponse("+CREG:", 2000, resp)) {
      int idx = resp.indexOf(",");
      if (idx != -1) cregStat = resp.substring(idx + 1).toInt();
    }
    sim800.println("AT+CSQ");
    if (waitAtResponse("+CSQ:", 2000, resp)) {
      int idx = resp.indexOf(":");
      if (idx != -1) csqVal = resp.substring(idx + 1).toInt();
    }
    gsmReady = (simStatus == "READY") && (cregStat == 1 || cregStat == 5);

    if (xQueueReceive(smsQueue, &job, 500 / portTICK_PERIOD_MS) == pdTRUE) {
      unsigned long nowSec = (unsigned long)time(nullptr);
      if (nowSec - lastHourReset > 3600UL) { smsCountHour = 0; lastHourReset = nowSec; }
      if (nowSec - lastDayReset > 86400UL) { smsCountDay = 0; lastDayReset = nowSec; }

      if (smsCountHour >= MAX_SMS_PER_HOUR || smsCountDay >= MAX_SMS_PER_DAY) {
        publishSmsResult(job.jobId, "FAILED", "", "Rate limit reached");
        continue;
      }

      bool sent = false;
      for (int attempt = 1; attempt <= 3 && !sent; attempt++) {
        publishSmsResult(job.jobId, "SENDING", "", "");
        sim800.print("AT+CMGS=\"");
        sim800.print(SMS_ALLOWLIST[job.recipientIndex]);
        sim800.println("\"");
        if (waitAtResponse(">", 5000, resp)) {
          sim800.print(job.text);
          sim800.write(0x1A);
          if (waitAtResponse("+CMGS:", 30000, resp)) {
            smsCountHour++;
            smsCountDay++;
            saveNvsState();
            publishSmsResult(job.jobId, "SENT", "OK", "");
            sent = true;
          }
        }
        if (!sent) vTaskDelay((attempt * 3000) / portTICK_PERIOD_MS);
      }
      if (!sent) publishSmsResult(job.jobId, "FAILED", "", "Modem timeout or error");
    }
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (String(topic) != TOPIC_GSM_CMD) return;
  if (!isTimeSynced()) return;

  StaticJsonDocument<384> doc;
  if (deserializeJson(doc, payload, length)) return;

  const char* jobId = doc["job_id"] | "";
  int recIdx = doc["recipient_index"] | -1;
  const char* type = doc["type"] | "";
  long ts = doc["timestamp"] | 0;
  const char* token = doc["token"] | "";

  long nowSec = (long)time(nullptr);
  if (ts <= 0 || (nowSec - ts) > 60 || (ts - nowSec) > 30) return; // Replay/stale check
  if (strlen(jobId) == 0 || recIdx < 0 || recIdx >= ALLOWLIST_COUNT) return;

  String signStr = String(jobId) + "|" + String(recIdx) + "|" + String(type) + "|" + String(ts);
  if (!verifyHmac(signStr, token)) return;

  for (int i = 0; i < 20; i++) if (processedJobs[i] == String(jobId)) return;
  processedJobs[processedIdx] = String(jobId);
  processedIdx = (processedIdx + 1) % 20;
  saveNvsState();

  // Build SMS text on ESP32 (ignore any payload text)
  const char* bName = doc["bin_name"] | BIN_ID;
  int fill = doc["fill"] | 0;
  const char* lbl = doc["label"] | "";
  String smsText = String(type) == "TEST"
    ? "SMARTBIN: Test SMS OK."
    : ("SMARTBIN: " + String(bName) + " FULL at " + String(fill) + "%. " + String(lbl)).substring(0, 160);

  SmsJob job;
  strncpy(job.jobId, jobId, sizeof(job.jobId) - 1);
  job.recipientIndex = recIdx;
  strncpy(job.text, smsText.c_str(), sizeof(job.text) - 1);
  job.text[160] = '\0';
  xQueueSend(smsQueue, &job, 0);
}

float getDistance() {
  digitalWrite(TRIG_PIN, LOW); delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long dur = pulseIn(ECHO_PIN, HIGH, 30000);
  return dur == 0 ? -1 : dur * 0.0343 / 2.0;
}

void setup() {
  Serial.begin(115200);
  loadNvsState();
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  Wire.begin(21, 22);
  lcd.init(); lcd.backlight();
  lcd.print("SMART WASTE BIN");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password, 6);
  while (WiFi.status() != WL_CONNECTED) delay(500);

  configTime(19800, 0, "pool.ntp.org", "time.nist.gov"); // Asia/Kolkata (+5:30)
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);

  smsQueue = xQueueCreate(10, sizeof(SmsJob));
  xTaskCreatePinnedToCore(gsmTask, "GSMTask", 4096, NULL, 1, NULL, 1);
}

unsigned long lastTelemetry = 0, lastHealth = 0;

void loop() {
  if (!client.connected()) {
    String cid = "SmartBin_" + String(BIN_ID) + "_" + String((uint32_t)ESP.getEfuseMac(), HEX);
    if (client.connect(cid.c_str())) client.subscribe(TOPIC_GSM_CMD);
  }
  client.loop();

  unsigned long now = millis();
  if (now - lastTelemetry >= 3000) {
    lastTelemetry = now;
    float d = getDistance();
    if (d >= 0 && d <= 45.0) {
      int fill = constrain((int)round((EMPTY_DISTANCE - d) / (EMPTY_DISTANCE - FULL_DISTANCE) * 100.0), 0, 100);
      const char* st = fill >= 80 ? "FULL" : (fill >= 50 ? "HALF" : "LOW");
      char buf[160];
      snprintf(buf, sizeof(buf), "{\"bin_id\":\"%s\",\"distance\":%.2f,\"fill\":%d,\"status\":\"%s\"}", BIN_ID, d, fill, st);
      client.publish(TOPIC_TELEMETRY, buf);

      lcd.setCursor(0, 0); lcd.print("Fill:"); lcd.print(fill); lcd.print("% "); lcd.print(st); lcd.print("   ");
      lcd.setCursor(0, 1); lcd.print(gsmReady ? "GSM OK          " : "GSM FAIL        ");
    }
  }

  if (now - lastHealth >= 30000) {
    lastHealth = now;
    int dbm = (csqVal == 99) ? -113 : (-113 + 2 * csqVal);
    int bars = (csqVal == 99) ? 0 : (csqVal >= 20 ? 4 : (csqVal >= 15 ? 3 : (csqVal >= 10 ? 2 : 1)));
    char hbuf[256];
    snprintf(hbuf, sizeof(hbuf), "{\"bin_id\":\"%s\",\"wifi_rssi\":%d,\"creg\":%d,\"csq_dbm\":%d,\"csq_bars\":%d,\"sim\":\"%s\",\"time_synced\":%s,\"last_sms\":\"%s\",\"uptime_s\":%lu}",
      BIN_ID, WiFi.RSSI(), cregStat, dbm, bars, simStatus.c_str(), isTimeSynced() ? "true" : "false", lastSmsResult.c_str(), now / 1000);
    client.publish(TOPIC_GSM_HLTH, hbuf);
  }
}
