// Capstone: ESP32 night light -> MQTT -> web dashboard
// Reliability: watchdog, offline ring buffer, backoff reconnect, last-will status.
// Power: WiFi modem sleep, slow sample rate. Secrets live in secrets.h (not committed).

#include <WiFi.h>
#include <PubSubClient.h>
#include <esp_task_wdt.h>
#include "secrets.h"

const int SENSOR_PIN = 34;
const int LED_PIN = 26;
const int THRESHOLD = 2000;                 // ESP32 ADC: 0-4095

const unsigned long SAMPLE_INTERVAL = 5000; // ms, slow = less power and traffic
const unsigned long RETRY_MIN = 2000;       // ms, first retry delay
const unsigned long RETRY_MAX = 60000;      // ms, backoff ceiling
const int WDT_SECONDS = 15;

String TOPIC_READING = String(TOPIC_BASE) + "/reading";
String TOPIC_STATUS  = String(TOPIC_BASE) + "/status";

struct Reading { unsigned long ts; int value; };
const int BUF_SIZE = 100;
Reading buffer[BUF_SIZE];
int head = 0, count = 0;

WiFiClient wifiClient;
PubSubClient client(wifiClient);

unsigned long lastSample = 0, lastAttempt = 0, retryDelay = RETRY_MIN;

void addToBuffer(unsigned long ts, int value) {
  int tail = (head + count) % BUF_SIZE;
  buffer[tail] = {ts, value};
  if (count < BUF_SIZE) count++;
  else head = (head + 1) % BUF_SIZE;        // full: drop the oldest
}

void maintainConnection(unsigned long now) {
  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastAttempt >= retryDelay) {
      lastAttempt = now;
      Serial.println("WiFi down, reconnecting...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
      retryDelay = min(retryDelay * 2, RETRY_MAX);   // exponential backoff
    }
    return;
  }
  if (!client.connected() && now - lastAttempt >= retryDelay) {
    lastAttempt = now;
    Serial.println("MQTT down, reconnecting...");
    String id = "esp32-nl-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    bool ok;
    if (strlen(MQTT_USER) > 0)
      ok = client.connect(id.c_str(), MQTT_USER, MQTT_PASS,
                          TOPIC_STATUS.c_str(), 1, true, "offline");
    else
      ok = client.connect(id.c_str(), nullptr, nullptr,
                          TOPIC_STATUS.c_str(), 1, true, "offline");
    if (ok) {
      client.publish(TOPIC_STATUS.c_str(), "online", true);  // retained
      retryDelay = RETRY_MIN;                                 // reset backoff
      Serial.println("MQTT connected");
    } else {
      retryDelay = min(retryDelay * 2, RETRY_MAX);
    }
  }
}

void flushBuffer() {
  int sent = 0;
  while (count > 0 && client.connected() && sent < 5) {
    char payload[80];
    snprintf(payload, sizeof(payload), "{\"t\":%lu,\"v\":%d}",
             buffer[head].ts, buffer[head].value);
    if (!client.publish(TOPIC_READING.c_str(), payload)) break;
    head = (head + 1) % BUF_SIZE;
    count--; sent++;
    Serial.print("Sent: "); Serial.println(payload);
  }
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(115200);

  // Watchdog: reboot if loop() ever hangs
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t wdt = { .timeout_ms = WDT_SECONDS * 1000,
                                .idle_core_mask = 0, .trigger_panic = true };
  esp_task_wdt_reconfigure(&wdt);
#else
  esp_task_wdt_init(WDT_SECONDS, true);
#endif
  esp_task_wdt_add(NULL);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);                      // modem sleep saves power
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  client.setServer(MQTT_HOST, MQTT_PORT);
}

void loop() {
  esp_task_wdt_reset();
  unsigned long now = millis();

  maintainConnection(now);
  if (client.connected()) client.loop();

  if (now - lastSample >= SAMPLE_INTERVAL) {
    lastSample = now;
    int value = analogRead(SENSOR_PIN);
    digitalWrite(LED_PIN, value < THRESHOLD ? HIGH : LOW);
    addToBuffer(now, value);
    if (!client.connected()) {
      Serial.print("Offline, buffering. Stored: ");
      Serial.println(count);
    }
  }
  flushBuffer();
}
