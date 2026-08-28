# ESP32-S3 Oscilloscope

A 2-channel oscilloscope built on the ESP32-S3 SuperMini. Reads analog signals (0–3.3V), streams them over USB to a browser-based UI, and mirrors the waveform on a small OLED. Includes a built-in PWM signal generator for testing.

## Hardware

- ESP32-S3 SuperMini (or any ESP32-S3 with the same pinout)
- 128x64 I2C OLED (SSD1306) — SDA on GPIO8, SCL on GPIO9
- Analog inputs: CH1 = GPIO1, CH2 = GPIO2
- Signal generator output: GPIO3

No extra components needed beyond the OLED wiring.

## Features

- Two analog channels, 12-bit ADC, 0–3.3V range
- Continuous or single-shot acquisition
- Sample rate: 1 kSps – 100 kSps
- Timebase: 100 µs/div – 50 ms/div, with zoom
- Per-channel V/div and offset
- Measurements: Vpp, Vmax, Vmin, RMS, frequency
- Draggable cursors for time (ΔX) and voltage (ΔY)
- CSV export of the current buffer
- OLED preview of the last 128 samples, auto-scaled
- PWM signal generator on GPIO3 (100 Hz – 40 kHz, adjustable duty cycle)
- Dark-themed web UI, no install required

## Web UI

Open `index.html` in a Chromium-based browser (Chrome, Edge, Opera) — it needs the Web Serial API. No server or dependencies; the page talks to the ESP32 directly over USB.

| Panel | Controls |
|---|---|
| Connection | Connect / Disconnect, status indicator |
| Acquisition | Run / Stop / Single, sample rate |
| Channels | Enable/disable CH1 & CH2 |
| Signal Generator | Frequency (100 Hz–40 kHz), duty cycle |
| Timebase | µs/div, zoom |
| Vertical / Trigger | V/div, offset, trigger mode/edge/source/level |
| Cursors / Actions | Enable cursors, clear buffer, export CSV |

**Note:** Trigger is not implemented in firmware yet. The scope runs free-running — the UI lets you set trigger options, but the ESP32 ignores them for now.

## Firmware

Arduino C++ for the ESP32 core.

- Non-blocking timing (`micros()`/`millis()`, no `delay()`)
- ADC averaging (4 reads per sample) to reduce noise
- LEDC-based signal generator, frequency and duty set over serial
- OLED updates every 250 ms, only when data changes
- Binary streaming protocol: 128-sample frames prefixed with `0xAA 0x55`

### Serial commands

| Command | Effect |
|---|---|
| `START` | Begin continuous streaming |
| `STOP` | Stop streaming |
| `SINGLE` | Capture 2000 samples, send, then `SINGLE_DONE` |
| `RATE:20000` | Set sample rate (100–200000) |
| `CH1:1` / `CH1:0` | Enable/disable channel 1 |
| `CH2:1` / `CH2:0` | Enable/disable channel 2 |
| `SIGFREQ:5000` | Set generator frequency (100–40000 Hz) |
| `SIGDUTY:128` | Set duty cycle (0–255) |

## Getting Started

1. Open the `.ino` file in Arduino IDE, select **ESP32S3 Dev Module**, and upload.
2. Open `index.html` (double-click it, or serve it from any static server).
3. Click **Connect** and select the ESP32's serial port.
4. Click **Run** — you should see traces on the canvas.
5. To test the generator, wire GPIO3 to CH1 (GPIO1) — you'll see a 1 kHz square wave.

## Limitations

- Practical max sample rate is ~100 kSps due to averaging and USB overhead; signals above ~20 kHz will be undersampled.
- Only two channels — the ESP32-S3 has two usable ADC-capable pins for this setup.
- Trigger is UI-only for now, no hardware triggering.
- OLED refreshes every 250 ms — fine for slow signals, not real-time animation.
ps.You can lower it to 100ms and still get 50ish frames and no issues I didnt have the need to lower it more than that
