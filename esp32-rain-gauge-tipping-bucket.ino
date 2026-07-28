/*
 * ESP32 Tipping-Bucket Rain Gauge (MQTT)
 * --------------------------------------
 * Counts pulses from a tipping-bucket rain gauge and publishes rainfall to
 * MQTT on a fixed interval. A tipping-bucket gauge is just a reed switch: each
 * time the little see-saw bucket fills and tips, a magnet passes the reed and
 * closes it for a moment. Every tip corresponds to a fixed volume of rain
 * (MM_PER_TIP), so counting tips = measuring rainfall.
 *
 * Each interval this sketch publishes:
 *   - rain_mm    : rainfall accumulated during the interval just ended
 *   - rate_mm_h  : that rainfall scaled to an hourly rate (mm/h)
 *   - total_mm   : running total since boot
 *   - tips       : raw tip count during the interval (handy for calibration)
 *
 * The reed switch bounces, so tips are caught on an interrupt (falling edge)
 * and rejected in the ISR if they arrive within DEBOUNCE_MS of the last one --
 * one real bucket-tip then produces exactly one count, not a burst.
 *
 * Required libraries (install via Library Manager):
 *   - "PubSubClient" by Nick O'Leary
 *
 * Wiring (reed switch, no polarity):
 *   Rain gauge lead A -> ESP32 GPIO27
 *   Rain gauge lead B -> ESP32 GND
 *   (GPIO27 uses the internal pull-up; the switch pulls it to GND on a tip.)
 *
 * Setup:
 *   1. Copy config.h.example to config.h
 *   2. Fill in WiFi + MQTT broker details.
 *   3. Set MM_PER_TIP below to your gauge's spec (see README for how to find it).
 *   4. Flash. Open Serial Monitor at 115200.
 *
 * Sample MQTT payload:
 *   {"rain_mm":0.56,"rate_mm_h":33.53,"total_mm":4.19,"tips":2,"uptime_s":120}
 *
 * (c) 2026 Fluidwire. Released under the MIT License.
 * https://github.com/fluidwire
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"

const uint8_t  REED_PIN        = 27;

// Rainfall per bucket tip, in millimetres. This is a property of your gauge --
// common hobby gauges are 0.2794 mm/tip (0.011"). Check your datasheet or
// calibrate (see README) and set this to match, or the totals will be wrong.
const float    MM_PER_TIP      = 0.2794f;

// Reject reed-switch bounce: ignore tips arriving within this window of the
// last accepted one. A real bucket-tip is far slower than the bounce.
const uint32_t DEBOUNCE_MS     = 120UL;

// How often to publish an accumulated rainfall report.
const uint32_t PUBLISH_MS      = 60UL * 1000UL;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

// Written in the ISR, read/cleared in loop(). volatile because it crosses the
// interrupt / main-loop boundary.
volatile uint32_t tipCount     = 0;
volatile uint32_t lastTipMs    = 0;

uint32_t totalTips   = 0;       // tips since boot (for total_mm)
uint32_t lastPublish = 0;

void IRAM_ATTR onTip() {
  uint32_t now = millis();
  if (now - lastTipMs >= DEBOUNCE_MS) {
    lastTipMs = now;
    tipCount++;
  }
}

void connectWiFi() {
  Serial.print(F("[wifi] connecting to "));
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();
  Serial.print(F("[wifi] IP: "));
  Serial.println(WiFi.localIP());
}

void connectMQTT() {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  while (!mqtt.connected()) {
    Serial.print(F("[mqtt] connecting... "));
    bool ok = strlen(MQTT_USER) > 0
      ? mqtt.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD)
      : mqtt.connect(MQTT_CLIENT_ID);
    if (ok) {
      Serial.println(F("ok"));
    } else {
      Serial.print(F("failed state="));
      Serial.println(mqtt.state());
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(REED_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(REED_PIN), onTip, FALLING);
  Serial.println(F("[rain] counting tips (tip the bucket by hand to test)"));

  connectWiFi();
  lastPublish = millis();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  uint32_t now = millis();
  if (now - lastPublish < PUBLISH_MS) {
    delay(20);
    return;
  }
  uint32_t elapsedMs = now - lastPublish;
  lastPublish = now;

  // Snapshot and clear the ISR counter atomically.
  noInterrupts();
  uint32_t tips = tipCount;
  tipCount = 0;
  interrupts();

  totalTips += tips;

  float rainMm  = tips * MM_PER_TIP;
  float totalMm = totalTips * MM_PER_TIP;
  // Scale the interval's rainfall to an hourly rate.
  float rateMmH = rainMm * (3600000.0f / (float)elapsedMs);

  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"rain_mm\":%.2f,\"rate_mm_h\":%.2f,\"total_mm\":%.2f,"
           "\"tips\":%lu,\"uptime_s\":%lu}",
           rainMm, rateMmH, totalMm,
           (unsigned long)tips,
           (unsigned long)(now / 1000UL));

  Serial.print(F("[mqtt] "));
  Serial.println(buf);
  mqtt.publish(MQTT_TOPIC, buf);
}
