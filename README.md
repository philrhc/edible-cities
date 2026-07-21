# Edible Cities — Sensors

Firmware for the battery-powered soil sensors used in the Edible Cities
project. There are two independent sensor builds, each in its own folder with
its own README:

- **[ESP32](ESP32/README.md)** — Soil-voltage and temperature sensor on a
  Seeed XIAO ESP32-S3 with the XIAO Expansion Board (OLED, button, LiPo).
  Arduino/PlatformIO firmware; wakes periodically, pushes readings to Blynk,
  then deep-sleeps.
- **[XIAO_Soil_Sensor](XIAO_Soil_Sensor/README.md)** — Capacitive
  soil-moisture probe on a Seeed XIAO ESP32-C6 (XIAO Soil Moisture Sensor
  carrier), running ESPHome. Wakes hourly, pushes one reading to Blynk, then
  deep-sleeps. Two production devices (compost A/B) plus a debug build.

See each folder's README for hardware details, wiring, and flashing
instructions.
