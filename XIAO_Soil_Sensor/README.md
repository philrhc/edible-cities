# XIAO Soil Sensor

Capacitive soil-moisture probe on a Seeed Studio **XIAO ESP32-C6** carrier
(the Seeed [XIAO Soil Moisture Sensor][prod]), running **ESPHome** firmware.
The board wakes once every hour, takes one ADC reading, pushes it to the
**Blynk** cloud (datastream `V0`), and deep-sleeps.

[prod]: https://wiki.seeedstudio.com/xiao_soil_moisture_sensor/

## Variants

Two production devices share a single shared config, plus a debug build for
USB-tethered development.

- **`compost_sensor_a.yml`** / **`compost_sensor_b.yml`** — production
  wrappers, one per physical device. Each sets `device_name` and picks the
  matching `blynk_token_compost_*` from `secrets.yaml`, then `!include`s the
  real config from `common.yml`. Single-shot wake → reading → Blynk → 1 h
  deep sleep. No Home Assistant API (devices are unreachable between cycles).
- **`common.yml`** — shared production base referenced by both wrappers.
  **Don't compile it directly** — it needs `${device_name}` and
  `${blynk_token}` to be set by a wrapper.
- **`debug.yml`** — USB-tethered development. Continuous 10 s readings, Home
  Assistant API enabled, no sleep. Defaults to device A's Blynk token; flip
  to `blynk_token_compost_b` in the `substitutions:` block to debug device B.
  **Not** for battery deployment — continuous Wi-Fi will brown out the
  AA-cell boost rail.

## Files

- `compost_sensor_a.yml`, `compost_sensor_b.yml` — per-device production
  wrappers (see Variants above).
- `common.yml` — shared production config, included as a package by the
  wrappers.
- `debug.yml` — USB-tethered debug config.
- `secrets.yaml` — Wi-Fi credentials, API/OTA passwords, and one Blynk token
  per device (`blynk_token_compost_a`, `blynk_token_compost_b`). Read at
  **compile time**, so changes require a rebuild + reflash.

## Hardware

- Carrier: Seeed XIAO Soil Moisture Sensor — capacitive probe + single AA cell + boost converter to 3.3 V. **No onboard charging**; replace the AA when flat.
- Module: Seeed Studio XIAO ESP32-C6 (`seeed_xiao_esp32c6`, ESP-IDF framework), plugs onto the carrier.
- Probe excitation: 200 kHz PWM on `GPIO21` (LEDC).
- Power-enable line: `GPIO14` (on at boot); secondary control: `GPIO3` (off at boot).
- ADC read: `GPIO1`, attenuation 12 dB (0–3.3 V range). Wetter soil → lower voltage.

## Installation

1. **Install the toolchain.** Requires Python 3.11+. The build and flash
   scripts expect `esphome`, `esptool`, and `pyserial` on the `PATH`:

   ```sh
   pip install esphome esptool pyserial
   ```

   (`esphome` pulls in PlatformIO and the ESP-IDF toolchain automatically on
   first compile — the initial build downloads a few hundred MB and takes a
   while.)

2. **Create `secrets.yaml`.** It is gitignored, so a fresh clone won't have
   one. Create it next to the configs with these keys:

   ```yaml
   wifi_ssid: "YourNetwork"
   wifi_password: "wifi-passphrase"
   ap_password: "fallback-hotspot-password"
   api_encryption_key: "base64-32-byte-key"   # generate: openssl rand -base64 32
   ota_password: "ota-password"
   blynk_token_compost_a: "device-A-token"    # Blynk console → device → Device Info
   blynk_token_compost_b: "device-B-token"
   ```

   Secrets are baked into the firmware at compile time, so any change here
   needs a rebuild + reflash.

3. **Serial port access (Linux).** Add yourself to the group that owns
   `/dev/ttyACM0` (usually `dialout`), then log out and back in:

   ```sh
   sudo usermod -aG dialout "$USER"
   ```

## Build & flash

The board appears as a native USB JTAG/serial device, typically at `/dev/ttyACM0`.

```sh
scripts/flash.sh                                       # device A, /dev/ttyACM0 (default)
scripts/flash.sh compost_sensor_b.yml                  # device B, /dev/ttyACM0
scripts/flash.sh debug.yml                             # debug variant
scripts/flash.sh debug.yml /dev/ttyACM1                # debug variant on a different port
```

The script runs `esphome compile` on the chosen yaml and then flashes the
resulting factory image with `esptool` at offset `0x0`.

> Why not `esphome run`? Its upload step currently looks for `firmware.bin`
> one directory above where it was actually built, so it fails. Calling
> `esptool` directly on `firmware.factory.bin` at offset `0x0` sidesteps it.

## Verifying device-side

`esphome logs` sometimes returns nothing useful over USB-CDC. Use the helper
script instead — it reads the port without toggling DTR/RTS, so the chip is
not reset on attach:

```sh
scripts/view_logs.py                  # stream everything until Ctrl-C
scripts/view_logs.py --readings-only  # filter to "Soil Moisture reading" lines
scripts/view_logs.py --duration 90    # stop after 90 s
```

Signs of health:

- No `wifi:` warnings after the first few seconds (no `Auth Expired`, no
  `4-Way Handshake Timeout`).
- Roughly once a minute:
  `[D][http_request.idf:044]: Received response header, name: content-length, value: 0`
  — Blynk returns an empty body on a successful update, so this line means the
  push to `V0` was accepted.

## Verifying cloud-side

```sh
curl "https://fra1.blynk.cloud/external/api/get?token=<BLYNK_TOKEN>&V0"
```

The board POSTs to the matching `…/external/api/update?token=…&V0=<voltage>`
endpoint each cycle.

## Troubleshooting Wi-Fi

If the serial log shows the SSID being found but joining fails:

- `reason='Auth Expired'` or `reason='4-Way Handshake Timeout'` — almost
  always a wrong WPA2/3 passphrase. Fix `secrets.yaml`, then **recompile and
  reflash** (secrets are baked into the binary).
- Multiple BSSIDs for the same SSID in the log just mean a mesh / repeater
  setup; not a problem on its own.
- Device MAC (for any router-side filtering): visible in the `esptool` output
  on every flash, e.g. `BASE MAC: 10:51:db:1a:40:a0`.

## On-board fallback

If the home Wi-Fi is unreachable, the device hosts its own AP named
**`Compost Sensor Fallback Hotspot`** (password from `secrets.yaml:ap_password`)
with a captive-portal config page.
