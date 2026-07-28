# esp32-rain-gauge-tipping-bucket — count tipping-bucket pulses and publish rainfall to MQTT

IoT example by [Fluidwire](https://fluidwire.com/).

Sample sketch for an ESP32 dev board that reads a **tipping-bucket rain gauge** and publishes rainfall to MQTT on a fixed interval. A tipping-bucket gauge is just a reed switch: each time its little see-saw bucket fills and tips, a magnet flicks past the reed and closes it for a moment. Every tip is a fixed volume of rain, so counting tips is measuring rainfall.

Tips are caught on an interrupt and debounced in the ISR, so one real bucket-tip produces exactly one count — not a burst from the reed switch bouncing. Each interval the sketch converts the tip count to millimetres, works out an hourly rate, and publishes a compact JSON payload. It's a directly useful building block for flood- and weather-monitoring projects.

## What it does

A falling-edge interrupt increments a tip counter every time the reed closes (rejecting bounce within `DEBOUNCE_MS`). Every `PUBLISH_MS` (default 60 s) the sketch snapshots and clears the counter, multiplies by `MM_PER_TIP` to get millimetres of rain for the interval, scales that to a `rate_mm_h`, adds it to a running `total_mm`, and publishes the lot to MQTT.

## Required hardware

- 1x ESP32 dev board
- 1x tipping-bucket rain gauge (reed-switch output, e.g. the common 0.2794 mm/tip type)
- An MQTT broker (local Mosquitto, or a public test broker like `broker.hivemq.com`)
- A 2.4 GHz WiFi network

## Required libraries

Install via Library Manager:

- **PubSubClient** by Nick O'Leary

## Wiring

The gauge is a simple switch with no polarity — either lead can go to either pin.

| Rain gauge lead | ESP32 pin |
|-----------------|-----------|
| A               | GPIO27    |
| B               | GND       |

The sketch enables the ESP32's internal pull-up on GPIO27, so no external resistor is needed: the line idles high and the reed pulls it to GND on each tip.

## Calibrating MM_PER_TIP

`MM_PER_TIP` in the sketch must match your gauge or the totals will be wrong. Most hobby gauges are **0.2794 mm/tip** (0.011"), which is the default. To confirm it yourself: pour a known volume of water slowly through the funnel and count the tips — `mm_per_tip = volume_ml / (funnel_area_cm2 × tips) × 10`. Set `MM_PER_TIP` to the measured value.

## Setup

1. Copy `config.h.example` → `config.h`. Fill in your WiFi + MQTT broker details.
2. Wire the gauge as above and set `MM_PER_TIP` to your gauge's spec.
3. Flash. Open the Serial Monitor at **115200 baud**. Tip the bucket by hand a few times to test before deploying outside.

## Expected serial output

```
[rain] counting tips (tip the bucket by hand to test)
[wifi] connecting to my-network
....
[wifi] IP: 192.168.1.42
[mqtt] connecting... ok
[mqtt] {"rain_mm":0.00,"rate_mm_h":0.00,"total_mm":0.00,"tips":0,"uptime_s":60}
[mqtt] {"rain_mm":0.56,"rate_mm_h":33.53,"total_mm":0.56,"tips":2,"uptime_s":120}
```

Subscribe from your machine to watch the reports arrive:

```
mosquitto_sub -h broker.hivemq.com -t fluidwire/demo/rain
```

## Troubleshooting

- **Tips counted far too high** — the reed is bouncing. Raise `DEBOUNCE_MS`; a real bucket-tip is much slower than the contact bounce, so 120–250 ms is safe.
- **No tips at all** — check the gauge is on GPIO27 and GND, and that the internal pull-up is doing its job (the pin should read HIGH at rest). Flick the bucket by hand and watch the serial log.
- **Totals don't match a reference gauge** — `MM_PER_TIP` is wrong for your hardware. Calibrate it (see above).
- **`failed state=-2`** on MQTT — the broker host/port is wrong or unreachable. `-2` is a network/connection failure.
- **`rate_mm_h` looks huge for one tip** — that's expected: a single tip in a short interval extrapolates to a high hourly rate. Look at `rain_mm` / `total_mm` for actual accumulation.

## Security note

This sketch keeps your WiFi and MQTT credentials in `config.h`, which is `.gitignore`'d — it never gets committed. Only `config.h.example` ships in the repo. Never hardcode real SSID/password into the `.ino`. On a public broker anyone subscribed to your topic can read your rainfall data; use a private broker with `MQTT_USER`/`MQTT_PASSWORD` (and TLS — see [esp32-mqtt-tls-secure](https://github.com/fluidwire/esp32-mqtt-tls-secure)) for anything you'd rather keep private.

## License

MIT — see [LICENSE](LICENSE).

## Got stuck?

Drop by [fluidwire.com](https://fluidwire.com/) — happy to help.
