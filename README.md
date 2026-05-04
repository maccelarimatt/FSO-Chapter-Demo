# Free-Space Optical Communication Demo

**Wits OCLab Free-Space Optical Communication Demonstration**

A portable, battery-powered, single-Arduino demonstrator that transmits digital data across a short free-space optical link using two distinct optical channels: a 650 nm visible laser and a 940 nm infrared LED. Designed for outreach with high school learners, undergraduate students, and laboratory visitors.

Prepared by Matthew Maccelari (MSc Candidate, OCLab) under the supervision of Prof. Mitchell A. Cox and Prof. Ling Cheng — University of the Witwatersrand, Optical Communication Laboratory.

---

## What it does

The system modulates text messages onto light, transmits them across a short free-space gap, receives and decodes them on a photodetector, and displays the received characters alongside a live bit error rate (BER) on an integrated LCD. A 4-button interface lets users switch channels, recalibrate, and trigger slow or fast transmissions without a PC.

The pedagogical goals are to make three ideas concrete:
- information can be encoded in modulated light
- the choice of light source determines the achievable data rate
- real communication links suffer measurable errors

---

## Repository contents

```
FSO-Chapter-Demo/
├── Arduino Code/
│   ├── MainDemo.ino          # Full dual-channel demo (VL + IR, LCD, 4 buttons)
│   ├── IRCommsTest.ino       # Standalone IR loopback test (38 kHz carrier, VS1838B)
│   └── VLCommsTest.ino       # Standalone visible-light loopback test (LED + LDR)
│
├── CAD Model/
│   └── Arduino Case V1.stl   # 3D-printable enclosure for the Arduino Uno
│
├── Figures/
│   ├── Demo Figure.png        # Architecture block diagram
│   ├── Demo Photo.jpg         # Photo of the assembled demonstrator
│   └── FSO Demo Schematic.pdf # Full circuit schematic
│
└── User Manual/
    ├── FSO Demo User Manual.pdf          # Compiled manual (Rev 1.0, May 2026)
    └── LaTeX User Manual/
        ├── main.tex                      # LaTeX source
        └── figures/                      # Figures used in the manual
```

---

## Hardware

| Component | Detail |
|---|---|
| Microcontroller | Arduino Uno R3 (ATmega328P, 16 MHz) |
| Visible emitter | SYD1230 650 nm laser diode, ~5 mW (Class 3R) |
| IR emitter | 940 nm IR LED, 50 mA peak |
| Detectors (×2) | BPW34 silicon PIN photodiode (400–1100 nm) |
| Display | 1602 LCD with PCF8574 I²C backpack (address 0x27) |
| Power | USB power bank (≥1 A output) |
| Enclosure | 3D-printed (see `CAD Model/`) |

### Pin assignments

| Pin | Function |
|---|---|
| A2 | Visible laser drive (220 Ω series) |
| D3 | IR LED drive (220 Ω series) |
| A0 | BPW34 IR detector analogue input |
| A1 | BPW34 VL detector analogue input |
| D4–D7 | Buttons 1–4 (active-low, internal pull-ups) |
| A4 / A5 | I²C SDA / SCL (LCD) |
| D13 | Onboard status LED |

---

## Arduino sketches

### `MainDemo.ino` — Full demonstrator

The primary sketch. Implements dual-channel FSO with a 4-button UI and I²C LCD.

| Button | Action |
|---|---|
| 1 | Toggle active channel (VL ↔ IR) |
| 2 | Recalibrate the active channel |
| 3 | Fast burst transmission at maximum bit rate |
| 4 | Slow transmission of `HELLO WITS` at 50 bps |

The LCD top line shows the active channel and last BER; the bottom line shows a rolling 16-character window of decoded data.

On power-up the system auto-calibrates both channels by modulating each emitter and measuring the detector's dynamic range, placing the decision threshold at the midpoint.

### `IRCommsTest.ino` — IR channel test

Standalone sketch for bench-testing the IR path only. Uses Timer2 hardware PWM to generate a 38 kHz carrier on D3 and receives with a VS1838B demodulator on D2. Characters typed in the Serial Monitor are transmitted and looped back; TX/RX bytes are printed at 115200 baud.

### `VLCommsTest.ino` — Visible-light channel test

Standalone sketch for bench-testing the visible-light path with a simple LED on D12 and an LDR on A0. Includes the same auto-calibration and phase-locked loopback logic as the main demo, printing raw ADC samples and threshold values for easy debugging.

---

## Channel specifications

| Parameter | Visible (VL) | Infrared (IR) |
|---|---|---|
| Wavelength | 650 nm | 940 nm |
| Slow bit rate | 50 bps | 50 bps |
| Fast bit rate | ~250 kbps | ~2 kbps |
| Bit period (fast) | 50 µs | 500 µs |
| Detector | BPW34 | BPW34 |

---

## Quick start

1. Print the enclosures from `CAD Model/Arduino Case V1.stl` and assemble the hardware per `Figures/FSO Demo Schematic.pdf`.
2. Upload `Arduino Code/MainDemo.ino` to the Arduino Uno using the Arduino IDE. Requires the `LiquidCrystal_I2C` library.
3. Connect the TX and RX boxes and attach a USB power bank.
4. Wait for the LCD to display `Wits OCLab FSO` then `Calibrating...` (~3 s).
5. When the LCD shows `VL  BER:--.- %` the demo is ready.
6. Press **Button 4** to transmit `HELLO WITS` slowly (the visible laser visibly blinks); press **Button 3** for a fast burst. Press **Button 1** to switch to IR and repeat.

For troubleshooting, recalibration procedures, outreach talking points, and a Q&A guide, see the full [User Manual](User%20Manual/FSO%20Demo%20User%20Manual.pdf).

---

## Dependencies

- [LiquidCrystal_I2C](https://github.com/johnrickman/LiquidCrystal_I2C) — install via the Arduino Library Manager
- Arduino IDE 1.8+ or Arduino IDE 2.x

---

## Laser safety

The visible laser is a Class 3R device (~5 mW). Do not look directly into the aperture. The IR channel is invisible to the naked eye but can be viewed through most smartphone cameras.
