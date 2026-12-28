# ESP32 Smart Water Tank

![Technical overview: Smart Water Tank](readme-assets/overview.svg)

**Ultrasonic level sensing + supervised pump logic**

Firmware for a small water-level monitoring and pump-control prototype. The code separates sensor validation, pump permission, trip latching, visible indicators and a local web dashboard.

[**Open the interactive browser preview →**](https://boodybo.github.io/esp32-smart-water-tank/) · [Preview source](docs/index.html)

> [!NOTE]
> **Browser preview only.** It does not communicate with physical hardware.

## 01 · System flow

Ultrasonic measurements pass through a median window and freshness check before the controller evaluates pump trip conditions and automatic hysteresis.

```mermaid
flowchart LR
    A["Ultrasonic distance"]:::input
    B["Median window and freshness"]:::logic
    C["Control logic"]:::logic
    D["Runtime / overflow trip"]:::guard
    E["Pump relay"]:::output
    F["Red / yellow / green LEDs"]:::output
    G["Local dashboard and status JSON"]:::output
    H["Mode / pump / reset requests"]:::input
    A --> B
    B --> C
    C --> D
    D -->|Stop / latch| E
    C -->|Permitted state| E
    C --> F
    C --> G
    G --> H
    H --> C
    classDef input fill:#123E43,stroke:#2DD4BF,color:#E6FFFB,stroke-width:2px
    classDef logic fill:#173C62,stroke:#60A5FA,color:#EFF6FF,stroke-width:2px
    classDef data fill:#553E20,stroke:#F59E0B,color:#FFF7DB,stroke-width:2px
    classDef output fill:#184A36,stroke:#4ADE80,color:#ECFDF5,stroke-width:2px
    classDef guard fill:#334155,stroke:#94A3B8,color:#F1F5F9,stroke-width:2px
```

**Color key:** Teal = input · Blue = processing · Amber = settings/storage · Green = output · Slate = constraints

## 02 · Pump decision flow

Simplified behavior of runControlLogic(); manual operation is still checked for sensor freshness and trips.

```mermaid
flowchart TD
    A["Control tick"]:::input
    B{"Runtime or critical level trip?"}:::logic
    C["Latch trip and stop"]:::guard
    D{"Fresh sensor and no trip?"}:::logic
    E["Stop pump"]:::guard
    F{"Auto mode?"}:::logic
    G["Leave manual mode state"]:::output
    H["Apply low/high hysteresis"]:::logic
    I["Pump state"]:::output
    A --> B
    B -->|Yes| C
    B -->|No| D
    D -->|No| E
    D -->|Yes| F
    F -->|No| G
    F -->|Yes| H
    H --> I
    classDef input fill:#123E43,stroke:#2DD4BF,color:#E6FFFB,stroke-width:2px
    classDef logic fill:#173C62,stroke:#60A5FA,color:#EFF6FF,stroke-width:2px
    classDef data fill:#553E20,stroke:#F59E0B,color:#FFF7DB,stroke-width:2px
    classDef output fill:#184A36,stroke:#4ADE80,color:#ECFDF5,stroke-width:2px
    classDef guard fill:#334155,stroke:#94A3B8,color:#F1F5F9,stroke-width:2px
```

**Source files**

- [`TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino`](TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino)

## 03 · What this project demonstrates

- Ultrasonic reading and median window filtering.
- Sensor freshness checking, trip states and manual/automatic pump behavior.
- Three LED level indicators and relay output.
- Local status, mode, pump and reset routes; browser simulation is separate.

## 04 · Scope and hardware requirements

An ESP32 water-tank monitoring and pump controller prototype with ultrasonic level measurement, local web interface, automatic/manual mode, indicator LEDs and safety trip states.

## 05 · Firmware
Open TronicsHub_SmartWaterTank/TronicsHub_SmartWaterTank.ino using Arduino IDE and install the ESP32 board package. The sketch targets a classic ESP32 and uses built-in WiFi and WebServer libraries.
- Ultrasonic TRIG GPIO 5; ECHO GPIO 18.
- Relay control GPIO 14, active-high as configured.
- Indicator LEDs: red 22, yellow 21, green 19.
- Check tank dimensions and thresholds for your installation.
- Configure your own Wi-Fi/AP and web authentication credentials; all existing credentials were replaced with placeholders or blank values in this copy.
- Use safe motor supply, a rated relay driver and ECHO voltage level shifting if needed.

## 06 · Status
Based on the local 20 cm version. Prototype, not certified; firmware compiled successfully using Arduino CLI (classic ESP32 Dev Module, Arduino-ESP32 core 3.3.8); the standalone demo JavaScript also passed Node.js syntax checking. Not hardware-tested or flashed in this preparation pass.

## 07 · Browser demonstration

The self-contained simulation lives in docs/index.html. Open it in any modern browser or serve the docs folder using GitHub Pages. The extracted UI is forced into simulation mode and does not send real pump commands. This is a demonstration of the interface, not live telemetry.
