#include <Arduino.h>
#include <U8x8lib.h>
#include <Wire.h>
#include <AHT20.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "secrets.h"

U8X8_SSD1306_128X64_NONAME_HW_I2C u8x8(/* reset=*/ U8X8_PIN_NONE);
AHT20 aht;

// --- Blynk (HTTP external API) ---
// We push via plain HTTPS GETs to the Blynk cloud rather than the Blynk
// Arduino library, matching the ESPHome compost sensors in this repo. No
// template ID needed; the device is identified solely by BLYNK_TOKEN.
// Datastream mapping (compost_sensor_a's template): V0=soil voltage,
// V2=temperature C, V3=humidity %.
const char *BLYNK_HOST = "fra1.blynk.cloud";

// Push to Blynk no more often than this. The display/serial loop runs every
// second, but Blynk rate-limits and there's no point spamming the cloud.
const unsigned long BLYNK_PUSH_INTERVAL_MS = 60UL * 60UL * 1000UL; // 60 minutes
unsigned long lastBlynkPush = 0;

// Connect (or reconnect) to Wi-Fi without blocking the loop forever.
void ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Connecting to Wi-Fi \"%s\"", WIFI_SSID);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(250);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf(" connected, IP %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println(" failed (will retry next cycle)");
  }
}

// Send one virtual-pin value to Blynk. Returns true on HTTP 200.
bool blynkUpdate(const char *vpin, float value) {
  WiFiClientSecure client;
  client.setInsecure(); // Skip cert validation — no root CA bundle on device.
  HTTPClient http;
  String url = String("https://") + BLYNK_HOST +
               "/external/api/update?token=" + BLYNK_TOKEN +
               "&" + vpin + "=" + String(value, 2);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  http.end();
  if (code != 200) {
    Serial.printf("Blynk %s update failed (HTTP %d)\n", vpin, code);
  }
  return code == 200;
}

// Define the pin used to power the nails dynamically
const int POWER_PIN = D7; // GPIO44 (UART RX). Switched power to nail 2 via the UART Grove port's YELLOW wire.
                          // NOTE: the A0/D0 Grove port's white wire is NOT connected to any GPIO on this board.

void scanI2C() {
  Serial.println("--- I2C scan ---");
  byte count = 0;
  for (byte addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  Found device at 0x%02X\n", addr);
      count++;
    }
  }
  Serial.printf("--- %d device(s) found ---\n", count);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin();

  // Initialize the dynamic power pin
  pinMode(POWER_PIN, OUTPUT);
  digitalWrite(POWER_PIN, LOW); // Keep sensor unpowered by default

  u8x8.begin();
  u8x8.setFlipMode(1);
  u8x8.setFont(u8x8_font_chroma48medium8_r);

  scanI2C();
  aht.begin();

  ensureWiFi();
}

// Calibration: Update these after seeing your raw dry/wet volts on the OLED!
const float SOIL_DRY_V = 0.0f;
const float SOIL_WET_V = 3.3f; 

void loop() {
  float humi = 0.0f, temp = 0.0f;
  aht.getSensor(&humi, &temp);
  humi *= 100.0f;

  // --- Dynamic Sensor Power Sequence ---
  digitalWrite(POWER_PIN, HIGH); // Turn power on to Nail 2
  delay(10);                     // Let voltage settle briefly
  
  int rawSoil = analogRead(A0);  // Read voltage from Nail 1
  
  digitalWrite(POWER_PIN, LOW);  // Turn power off instantly to stop corrosion
  // --------------------------------------

  // Convert raw 12-bit ADC value (0-4095) to Voltage (0 - 3.3V)
  float soilVolts = rawSoil * 3.3f / 4095.0f;
  
  int moistPct = constrain(
      (int)((soilVolts - SOIL_DRY_V) * 100.0f / (SOIL_WET_V - SOIL_DRY_V)),
      0, 100);

  Serial.printf("Temp: %.1f C  Humidity: %.1f%%  Soil: %d%% (%.2f V, ADC %d)\n",
                temp, humi, moistPct, soilVolts, rawSoil);

  u8x8.clear();
  u8x8.setCursor(0, 0);
  u8x8.print("T: "); u8x8.print(temp, 1); u8x8.print(" C");
  u8x8.setCursor(0, 2);
  u8x8.print("H: "); u8x8.print(humi, 1); u8x8.print(" %");
  u8x8.setCursor(0, 4);
  u8x8.print("V: "); u8x8.print(soilVolts, 2); u8x8.print(" V");

  // --- Push to Blynk (throttled) ---
  if (millis() - lastBlynkPush >= BLYNK_PUSH_INTERVAL_MS) {
    lastBlynkPush = millis();
    ensureWiFi();
    if (WiFi.status() == WL_CONNECTED) {
      blynkUpdate("V0", soilVolts);
      blynkUpdate("V2", temp);
      blynkUpdate("V3", humi);
      Serial.println("Pushed readings to Blynk.");
    }
  }

  delay(1000);
}