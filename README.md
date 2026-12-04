# Pomodori Timer

A little desk companion that runs a Pomodoro-style focus timer on a round AMOLED display. A face blinks at you while idle, puts on its glasses when you start focusing, and relaxes when the session is done.

Made during a hackathon at NRC, where I work, in March 2026. It was my first Arduino project and also the first time I used Claude. I used Claude's learning mode on purpose: instead of writing the code for me, it explained concepts and asked me questions, so I wrote and built everything myself while learning along the way.

# Demo video

https://github.com/user-attachments/assets/1f7baa15-627d-4058-a4da-6634445d0a2d

## How it works

The sketch is a small state machine:

| State   | What you see | How it moves on |
|---------|--------------|-----------------|
| `IDLE`  | Face that blinks at random intervals | Tap the screen to start a focus session |
| `FOCUS` | Glasses-on intro animation, then a subtle looping animation and a countdown | When the timer hits 00:00 (plus a 2 s pause) |
| `DONE`  | Glasses-off outro, then a "resting" ping-pong animation and a countdown | When the break timer hits 00:00, back to `IDLE` |

A **long press on the power button** shuts the device down via the PMU.

## Hardware

- ESP32-S3 board with a 466 × 466 round AMOLED display (CO5300 driver, QSPI)
- CST-series capacitive touch controller
- AXP2101 power management chip (power button + shutdown)
- XL9555 I/O expander (drives the touch reset line)
- microSD card slot (SD_MMC, 1-bit mode)

All pin assignments live in `pin_config.h`.

## Libraries

Install these through the Arduino Library Manager:

- **GFX Library for Arduino** (`Arduino_GFX_Library.h`): display driver
- **SensorLib** (`TouchDrvCSTXXX.hpp`, `ExtensionIOXL9555.hpp`): touch and I/O expander
- **XPowersLib** (`XPowersLib.h`): AXP2101 power management

Board package: **esp32 by Espressif Systems**, with an ESP32-S3 board selected.

## SD card images

The face animations are loaded from the root of the SD card. Each file is a **300 × 300 raw RGB565 bitmap** (no header, 16-bit little-endian pixels, 180,000 bytes per file).

Required files:

```
/FaceIdleOpened.raw
/FaceIdleClosed.raw
/FaceFocus1.raw
/FaceFocus2.raw
/FaceFocus3.raw
/FaceFocus4.raw
/FaceFocus5.raw
/FaceRest.raw
/FaceRestUp.raw
/FaceRestUpHighest.raw
```

Copies of these files are kept in the `images/` folder of this repo. Copy them to the root of a FAT32-formatted microSD card.

## Project structure

```
mount_pomodori_timer/
├── mount_pomodori_timer.ino   # main sketch
├── pin_config.h               # pin definitions for the board
├── images/                    # .raw animation frames for the SD card
└── README.md
```

## Configuration

Timer lengths are set at the top of the sketch, in seconds. The current values are short so the timer works well for a demo. The classic Pomodoro technique uses 25 minutes of focused work followed by a 5-minute break.

```cpp
const int FOCUS_DURATION = 8;   // test value, use 25 * 60 for a real Pomodoro
const int DONE_DURATION  = 5;   // test value, use 5 * 60 for a real break
```

## Getting started

1. Install the libraries and the ESP32 board package listed above.
2. Copy the `.raw` files to the root of the SD card and insert it.
3. Open `mount_pomodori_timer.ino` in the Arduino IDE, select your ESP32-S3 board and port, and upload.
4. Tap the screen to start a focus session.
