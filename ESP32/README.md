# Edible Cities — ESP32 Soil & Temperature Sensor

Battery-powered soil-voltage and temperature sensor for the Edible Cities
project. Built on a **Seeed XIAO ESP32-S3** on the **Seeed XIAO Expansion
Board**, it wakes periodically, takes a reading, pushes it to the Blynk cloud,
shows it on the onboard OLED, then deep-sleeps to preserve battery.

## Hardware

| Part | Notes |
|------|-------|
| Seeed XIAO ESP32-S3 | MCU + native USB-CDC |
| Seeed XIAO Expansion Board | OLED (SSD1306 128×64), user button, JST 2.0 LiPo + charger |
| AHT20 | Temperature/humidity sensor over I²C (only temperature is used) |
| Soil "nails" | Two nails; voltage measured across the soil between them |
| 3.7 V LiPo | Optional; for battery operation |

### Wiring

- **Soil nail power** → `POWER_PIN = D7` (GPIO44, UART Grove **yellow** wire).
  Switched on only for ~10 ms per reading to limit electrolytic corrosion.
  - ⚠️ The A0/D0 Grove port's **white** wire is *not* connected to any GPIO on
    this Expansion Board — don't use it for switched power.
- **Soil voltage sense** → `A0`.
- **AHT20** → I²C (SDA/SCL Grove port).
- **OLED** → I²C (on the Expansion Board).
- **User button** → `D1` (GPIO2), active-low. Also used as a deep-sleep wake source.

### Battery monitoring

Not supported in software. The Expansion Board's charge LED is driven directly
by the ETA6003 charger IC's status pin in hardware — battery voltage is **not**
routed to any XIAO ADC pin. Reading battery level would require adding an
external voltage divider to a free analog pin, or an I²C fuel gauge (e.g.
MAX17048). See the estimated runtimes below for a back-of-envelope alternative.

## How it works

All work happens in `setup()`; `loop()` is empty. On each wake the device:

1. Reads the AHT20 temperature and the soil voltage (`rawSoil * 3.3 / 4095`).
2. Draws both rows to the OLED (`T: xx.x C`, `V: x.xx V`).
3. **On a timer/cold-boot wake only:** connects Wi-Fi, pushes to Blynk, turns
   the radio off. (Button wakes skip the push, so mashing the button doesn't
   spam the cloud.)
4. Holds the display for `DISPLAY_WINDOW_MS`, then deep-sleeps.

Wake sources:
- **Timer** — every `SLEEP_MINUTES` (default 60).
- **Button** (D1/GPIO2, ext1 wake) — shows a fresh reading on demand.

### Blynk datastreams

Pushed via plain HTTPS GETs to the Blynk external API (no Blynk library; the
device is identified by `BLYNK_TOKEN`):

| Pin | Value |
|-----|-------|
| `V0` | Soil voltage (V) |
| `V2` | Temperature (°C) |

## Configuration

Create `src/secrets.h` (gitignored — never commit it):

```cpp
#pragma once
#define WIFI_SSID     "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
#define BLYNK_TOKEN   "your-blynk-device-token"
```

Tunables in `src/main.cpp`:

| Constant | Default | Effect |
|----------|---------|--------|
| `SLEEP_MINUTES` | `60` | Sleep interval between automatic readings. Longer = more battery. |
| `DISPLAY_WINDOW_MS` | `8000` | How long the OLED stays on after a wake. Shorter = less awake time. |
| `POWER_PIN` | `D7` | Switched nail power pin. |
| `BUTTON_PIN` / `BUTTON_GPIO` | `D1` / `GPIO2` | User button / wake source. |

## Building & flashing

This is a [PlatformIO](https://platformio.org/) project.

```bash
pio run            # build
pio run -t upload  # build + flash
pio device monitor # serial @ 115200
```

### ⚠️ Flashing a deep-sleeping board

Because the firmware deep-sleeps, the XIAO's native USB-CDC port disappears
while it's asleep (`/dev/ttyACM*` vanishes — this is normal, it confirms deep
sleep is working). The port only exists during the ~13 s awake window, so a
plain `pio run -t upload` will fail when the board is asleep.

Use the helper script instead:

```bash
./scripts/flash.sh
```

It polls for the serial port and prints **`Waiting for button press...`**.
Press the Expansion Board button (or unplug/replug USB) to wake the board; the
moment the port appears it runs the upload. The upload resets the board into the
bootloader, so timing only matters for getting the port to enumerate.

## Estimated battery life

Awake ~13 s/hour at ~100 mA, asleep at ~15 µA (≈0.38 mA average):

| Battery | Always-on loop | Deep sleep (this firmware) |
|---------|----------------|----------------------------|
| 500 mAh | ~4 h | ~6 weeks |
| 1000 mAh | ~8 h | ~3 months |
| 2000 mAh | ~15 h | ~6 months |

Real-world figures will be somewhat lower (Wi-Fi connect time varies, board
parasitics, LiPo self-discharge). These are component-budget estimates — there's
no on-board way to measure draw; a USB inline power meter gives the real number.

## Layout

```
ESP32/
├── platformio.ini   # board, framework, library deps
├── src/
│   ├── main.cpp      # firmware (read → push → display → deep sleep)
│   └── secrets.h     # Wi-Fi + Blynk credentials (gitignored)
├── scripts/
│   └── flash.sh      # waits for the wake window, then uploads
└── README.md
```
