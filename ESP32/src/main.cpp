#include <Arduino.h>
#include <U8x8lib.h>
#include <Wire.h>
#include <AHT20.h>

U8X8_SSD1306_128X64_NONAME_HW_I2C u8x8(/* reset=*/ U8X8_PIN_NONE);
AHT20 aht;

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

  u8x8.begin();
  u8x8.setFlipMode(1);
  u8x8.setFont(u8x8_font_chroma48medium8_r);

  scanI2C();
  aht.begin();
}

// Calibrate by reading the voltage in dry air vs a glass of water
const float SOIL_DRY_V = 0.0f;
const float SOIL_WET_V = 1.6f;

void loop() {
  float humi = 0.0f, temp = 0.0f;
  aht.getSensor(&humi, &temp);
  humi *= 100.0f;

  int rawSoil = analogRead(A0);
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

  delay(1000);
}
