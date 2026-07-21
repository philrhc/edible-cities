#include <Arduino.h>
#include <U8x8lib.h>
#include <Wire.h>
#include <AHT20.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "secrets.h"

U8X8_SSD1306_128X64_NONAME_HW_I2C u8x8(/* reset=*/ U8X8_PIN_NONE);
AHT20 aht;

// --- Blynk (HTTP external API) ---
// We push via plain HTTPS GETs to the Blynk cloud rather than the Blynk
// Arduino library, matching the ESPHome compost sensors in this repo. No
// template ID needed; the device is identified solely by BLYNK_TOKEN.
// Datastream mapping (compost_sensor_a's template): V0=soil voltage,
// V2=temperature C.
const char *BLYNK_HOST = "fra1.blynk.cloud";

// --- Deep sleep config ---
// The device wakes on a timer to read + push, then sleeps again. This is the
// big battery win: instead of an always-on loop (~100 mA) we draw ~15 uA while
// asleep and are only awake a few seconds per half hour. See the button wake source
// below for the on-demand "show me a reading" path.
const uint64_t SLEEP_MINUTES = 30;
const uint32_t DISPLAY_WINDOW_MS = 8000; // Keep OLED on this long after a wake.

// Define the pin used to power the nails dynamically
const int POWER_PIN = D7; // GPIO44 (UART RX). Switched power to nail 2 via the UART Grove port's YELLOW wire.
                          // NOTE: the A0/D0 Grove port's white wire is NOT connected to any GPIO on this board.

// User button on the XIAO Expansion Board (D1 = GPIO2). Active-low: idle HIGH,
// pressed LOW. Doubles as a deep-sleep wake source (GPIO2 is RTC-capable).
const int BUTTON_PIN = D1;
const gpio_num_t BUTTON_GPIO = GPIO_NUM_2;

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

// Draw the two reading rows.
void drawDisplay(float temp, float soilVolts) {
  u8x8.clear();
  u8x8.setCursor(0, 0);
  u8x8.print("T: "); u8x8.print(temp, 1); u8x8.print(" C");
  u8x8.setCursor(0, 2);
  u8x8.print("V: "); u8x8.print(soilVolts, 2); u8x8.print(" V");
}

// Power down the OLED, arm the wake sources, and enter deep sleep. Does not
// return — the chip resets and runs setup() again on the next wake.
void goToSleep() {
  u8x8.setPowerSave(1); // OLED off.

  // Wake on the half-hourly timer...
  esp_sleep_enable_timer_wakeup(SLEEP_MINUTES * 60ULL * 1000000ULL);

  // ...or when the button pulls GPIO2 low. Hold the internal pull-up through
  // sleep so the line idles HIGH and a press is a clean falling edge.
  rtc_gpio_pullup_en(BUTTON_GPIO);
  rtc_gpio_pulldown_dis(BUTTON_GPIO);
  esp_sleep_enable_ext1_wakeup(1ULL << BUTTON_GPIO, ESP_EXT1_WAKEUP_ANY_LOW);

  Serial.printf("Sleeping for %llu min (or until button press)...\n", SLEEP_MINUTES);
  Serial.flush();
  esp_deep_sleep_start();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin();

  // Initialize the dynamic power pin
  pinMode(POWER_PIN, OUTPUT);
  digitalWrite(POWER_PIN, LOW); // Keep sensor unpowered by default

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  u8x8.begin();
  u8x8.setFlipMode(1);
  u8x8.setFont(u8x8_font_chroma48medium8_r);

  // Why did we wake? Timer/first-boot pushes to the cloud; a button press just
  // shows a fresh reading on the OLED (no push, to avoid Blynk spam on mashing).
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  bool buttonWake = (cause == ESP_SLEEP_WAKEUP_EXT1);
  bool shouldPush = !buttonWake; // timer wake or cold boot

  // --- Read sensors ---
  aht.begin();
  float humi = 0.0f, temp = 0.0f;
  aht.getSensor(&humi, &temp); // AHT20 reports both; only temp is used.

  digitalWrite(POWER_PIN, HIGH); // Turn power on to Nail 2
  delay(10);                     // Let voltage settle briefly
  int rawSoil = analogRead(A0);  // Read voltage from Nail 1
  digitalWrite(POWER_PIN, LOW);  // Turn power off instantly to stop corrosion

  float soilVolts = rawSoil * 3.3f / 4095.0f;

  Serial.printf("Wake: %s | Temp: %.1f C  Soil: %.2f V (ADC %d)\n",
                buttonWake ? "button" : "timer/boot", temp, soilVolts, rawSoil);

  drawDisplay(temp, soilVolts);

  // --- Push to Blynk (timer/boot only) ---
  if (shouldPush) {
    ensureWiFi();
    if (WiFi.status() == WL_CONNECTED) {
      blynkUpdate("V0", soilVolts);
      blynkUpdate("V2", temp);
      Serial.println("Pushed readings to Blynk.");
    }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF); // Radio off before sleeping.
  }

  // Keep the reading visible long enough to read, then sleep.
  delay(DISPLAY_WINDOW_MS);
  goToSleep();
}

void loop() {
  // Unused: all work happens in setup(), which ends in deep sleep.
}
