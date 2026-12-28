# ESP32 Smart Water Tank

**Ultrasonic level sensing + supervised pump logic**

Firmware for a small water-level monitoring and pump-control prototype. The code separates sensor validation, pump permission, trip latching, visible indicators and a local web dashboard.

[**Open the interactive browser preview →**](https://boodybo.github.io/esp32-smart-water-tank/) · [Preview source](docs/index.html)

> **Browser preview only.** It does not communicate with physical hardware.

## What this project demonstrates

- Ultrasonic reading and median window filtering.
- Sensor freshness checking, trip states and manual/automatic pump behavior.
- Three LED level indicators and relay output.
- Local status, mode, pump and reset routes; browser simulation is separate.

## Firmware overview

```text
Ultrasonic → median/filter + freshness → control logic → relay + LEDs
                                              ↓
                               local status / mode / reset dashboard
```

- [`TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino`](TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino)

## Scope and hardware requirements

An ESP32 water-tank monitoring and pump controller prototype with ultrasonic level measurement, local web interface, automatic/manual mode, indicator LEDs and safety trip states.

## Firmware
Open TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino using Arduino IDE and install the ESP32 board package. The sketch targets a classic ESP32 and uses built-in WiFi and WebServer libraries.
- Ultrasonic TRIG GPIO 5; ECHO GPIO 18.
- Relay control GPIO 14, active-high as configured.
- Indicator LEDs: red 22, yellow 21, green 19.
- Check tank dimensions and thresholds for your installation.
- Configure your own Wi-Fi/AP and web authentication credentials; all existing credentials were replaced with placeholders or blank values in this copy.
- Use safe motor supply, a rated relay driver and ECHO voltage level shifting if needed.

## Status
Based on the local 20 cm version. Prototype, not certified; firmware compiled successfully using Arduino CLI (classic ESP32 Dev Module, Arduino-ESP32 core 3.3.8); the standalone demo JavaScript also passed Node.js syntax checking. Not hardware-tested or flashed in this preparation pass.

## Browser demonstration

The self-contained simulation lives in docs/index.html. Open it in any modern browser or serve the docs folder using GitHub Pages. The extracted UI is forced into simulation mode and does not send real pump commands. This is a demonstration of the interface, not live telemetry.
