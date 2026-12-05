# iot-night-light-capstone
ESP32 + MQTT + web dashboard: end-to-end IoT night light with auto-reconnect, offline buffer and last-will status.
# IoT Night Light: Complete System (ESP32 + MQTT + Web Dashboard)

A complete IoT chain, from device to a view a person can read. An ESP32 reads a light sensor (LDR), switches an LED when it is dark, and publishes readings over MQTT. A web dashboard shows the live values, the light state, and whether the device is online or offline.

This is the capstone of a four-project series:
1. [Sensor and actuator](https://github.com/rohitgirase09/automatic-night-light)
2. [Non-blocking timing](https://github.com/rohitgirase09/non-blocking-night-light)
3. [Network-connected device](https://github.com/rohitgirase09/network-connected-night-light)
4. This project: the complete system

## System diagram

<img width="1662" height="516" alt="Excal drawing" src="https://github.com/user-attachments/assets/42212ae0-872c-45bb-ae08-889e5d335295" />


```
ESP32 + LDR + LED  --WiFi / MQTT-->  HiveMQ broker  --WebSocket-->  Web dashboard
 (firmware)          reading + status   (public, free)               (index.html)
```

## Architecture

| Layer | What it is | What it does |
|---|---|---|
| Device | ESP32 with an LDR on GPIO 34 and an LED on GPIO 26 | Samples light every 5 s, switches the LED, publishes readings |
| Transport | MQTT over WiFi via `broker.hivemq.com` | Carries two topics: `<base>/reading` and `<base>/status` |
| Dashboard | Static HTML page using MQTT over WebSocket | Shows light level, Dark/Bright state, device online/offline, and a chart of the last 40 readings |

**Messages**
- `<base>/reading`: JSON such as `{"t":123456,"v":2310}`, where `t` is milliseconds since boot and `v` is the ADC value (0 to 4095).
- `<base>/status`: `online` or `offline` (retained, so a new dashboard sees the current state immediately).

## How to run it

The project was built and tested in the Wokwi ESP32 simulator.

**1. Firmware**
1. Create an ESP32 project in [Wokwi](https://wokwi.com) and add the `PubSubClient` library.
2. Wire the LDR module (VCC to 3V3, GND to GND, AO to GPIO 34) and an LED with a 220 ohm resistor (GPIO 26 to GND).
3. Copy `firmware/firmware.ino` into `sketch.ino`.
4. Create a file named `secrets.h` from `firmware/secrets.example.h` and fill in your own values. In particular, set `TOPIC_BASE` to a unique random string.
5. Press Play. The Serial Monitor should show `MQTT connected` and then `Sent: {...}` every 5 seconds.

**2. Dashboard**
1. Open `dashboard/index.html` in a browser (or the live page, if linked below).
2. Enter the same `TOPIC_BASE` you put in `secrets.h` and click **Connect**.
3. Readings appear within about 5 seconds.

[PASTE YOUR GITHUB PAGES LINK HERE, OR DELETE THIS LINE IF YOU DID NOT USE GITHUB PAGES]

## Evidence it works

**Dashboard showing live data**

file:///C:/Users/Admin/Documents/index.html

**Dashboard reacting to a change in light**

<img width="957" height="747" alt="dashboard" src="https://github.com/user-attachments/assets/17c90a2a-adf2-4114-87fb-001dc327e644" />


**Device going offline (last-will message)**

<img width="916" height="391" alt="image" src="https://github.com/user-attachments/assets/b29cb41d-b7fc-4139-8b77-1614f05c2862" />


**Serial Monitor output**

<img width="467" height="362" alt="image" src="https://github.com/user-attachments/assets/df7f407d-d048-4c97-9196-25a3701eaeff" />


**Wiring (Wokwi circuit)**

<img width="912" height="597" alt="image" src="https://github.com/user-attachments/assets/3e1521da-755a-4771-a85a-73a7f1fca9a7" />


## Power and reliability

### Reliability
| Feature | How it is done | Why |
|---|---|---|
| Watchdog | The ESP32 task watchdog (15 s) is reset on every pass of `loop()` | If the code ever hangs, the board reboots by itself |
| Non-blocking loop | No `delay()`; all timing uses `millis()` | Sensing and the LED keep working during network trouble |
| Auto reconnect | WiFi and MQTT are checked every loop and retried without blocking | Recovers by itself after an outage |
| Exponential backoff | Retry delay doubles from 2 s up to 60 s and resets after a success | Avoids hammering the network or broker while it is down |
| Offline buffer | Ring buffer of 100 readings, flushed 5 per loop once reconnected | Readings taken during an outage are not lost, and memory use is fixed |
| Last-will message | The broker publishes `offline` (retained) if the device disappears | The dashboard shows the true device state, not just the last reading |

### Power
- **WiFi modem sleep** is enabled (`WiFi.setSleep(true)`).
- **5 second sample interval** keeps radio traffic low. Light changes slowly, so faster sampling adds no value.
- **Small, compact messages** (a short JSON string) keep airtime short.
- **Not implemented, but the next step:** deep sleep. The device would wake every N seconds, take a reading, publish, and sleep again, which could cut average power a great deal. This needs the buffer to be kept in RTC memory so it survives sleep.
- Power use was not measured, because the simulator cannot measure real current. The choices above are the standard low-power settings, not measured savings.

## Secrets

- WiFi details, broker details and the topic live in `firmware/secrets.h`, which is **listed in `.gitignore` and not in this repo**.
- `firmware/secrets.example.h` is committed instead, with placeholder values, so anyone can see what to fill in.
- The dashboard does not contain the topic. It is typed into the page at run time and saved only in the viewer's own browser.
- The Wokwi project was not shared publicly, because a shared Wokwi project would include `secrets.h`.

## Repository layout

```
iot-night-light-capstone/
├── firmware/
│   ├── firmware.ino
│   └── secrets.example.h
├── dashboard/
│   └── index.html
├── .gitignore
├── system-diagram.png
├── (screenshots)
└── README.md
```

## Design decisions

- **MQTT:** lightweight, suited to small devices, and the dashboard can connect to the same broker from a browser.
- **Public HiveMQ broker:** free and needs no account, so anyone can reproduce the project.
- **Static dashboard, no backend:** one HTML file that talks to the broker directly, so there is nothing to host or maintain.
- **Retained status topic with a last-will:** a dashboard opened at any time shows whether the device is online.
- **Same code path for online and offline:** every reading goes into the buffer first and is sent from there, which keeps the logic simple.
- **Secrets in a separate header file:** keeps credentials out of the firmware source that is published.

## Limitations

- The broker is **public and unencrypted** (port 1883 from the device). Anyone who guesses the topic can read it, so the topic acts only as a weak shared secret. A real deployment needs TLS and per-device credentials, for example the free tier of HiveMQ Cloud.
- Timestamps are milliseconds since boot, because the board has no real-time clock.
- The offline buffer is stored in RAM and is lost if the board resets.
- Tested in a simulator, not on physical hardware. The ADC threshold of 2000 may need adjusting for a real LDR.
- The dashboard chart shows only the last 40 readings and keeps no history.
