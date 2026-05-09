# ESPHome Fyrtur Cover Component

[![License: LGPL v2.1](https://img.shields.io/badge/License-LGPL_v2.1-blue.svg)](LICENSE)
[![ESPHome](https://img.shields.io/badge/ESPHome-compatible-blue)](https://esphome.io)
[![ESP8266](https://img.shields.io/badge/ESP8266-tested-brightgreen)](#requirements)
[![ESP32](https://img.shields.io/badge/ESP32-tested-brightgreen)](#requirements)

A drop-in replacement controller for the IKEA Fyrtur motorized roller blind, built for Home Assistant and ESPHome users who want wired power and native local integration — no Zigbee hub, no battery, no cloud.

The original Fyrtur controller is battery-powered and speaks Zigbee. This project replaces it with an ESP8266 or ESP32 board running ESPHome, giving you a first-class Home Assistant cover entity with full position control, OTA updates, and reliable wired power.

Inspired by the pioneering work of [mjuhanne/fyrtur-esp](https://github.com/mjuhanne/fyrtur-esp), this component is specifically designed around the ESPHome ecosystem and Home Assistant's cover model — no custom protocol wrangling or raw UART bytes needed in your YAML.

**Motor firmware compatibility:**

| Motor firmware | Minimum voltage | Notes |
|---|---|---|
| Stock IKEA firmware | 6.7 V | Works out of the box; no modification required |
| [mjuhanne/fyrtur-motor-board](https://github.com/mjuhanne/fyrtur-motor-board) | 5 V | Open-source STM32 replacement; enables USB / 5 V power |

---

## Table of Contents

- [Features](#features)
- [Requirements](#requirements)
- [Hardware & Wiring](#hardware--wiring)
- [Installation](#installation)
- [Quick Start](#quick-start) (HA add-on or CLI)
- [Configuration Reference](#configuration-reference)
- [Entities](#entities)
- [Calibration & First-time Setup](#calibration--first-time-setup)
- [How It Works](#how-it-works)
- [Motor Protocol Reference](#motor-protocol-reference)
- [Troubleshooting](#troubleshooting)
- [Contributing & Documentation](#contributing--documentation)
- [Credits](#credits)
- [License](#license)

---

## Features

- Native Home Assistant `cover` entity — open, close, stop, set position
- Accurate position tracking (0–100 %) with sub-percent resolution
- Position persisted to NVS flash; restored on reboot with no physical movement
- Guided calibration state machine — no raw bytes in your YAML
- Physical up/down buttons with short-press / long-press semantics
- OTA firmware updates over Wi-Fi
- Tested on ESP8266 (Wemos D1 Mini) and ESP32

---

## Requirements

### Hardware

- An IKEA Fyrtur (or compatible Kadrilj / Praktlyst) motorized blind
- Wemos D1 Mini (ESP8266) **or** any ESP32 development board
- Wired power supply: **5 V** (with mjuhanne motor firmware) or **7–12 V** (stock IKEA firmware)

### Software

- [ESPHome](https://esphome.io) ≥ 2023.6
- [Home Assistant](https://www.home-assistant.io) (optional but recommended)

---

## Hardware & Wiring

The Fyrtur motor communicates over half-duplex UART at 2400 baud. **No disassembly required** — the motor ships with a pre-wired 4-wire harness terminating in a JST GH 1.25 mm 4-pin connector (SM04B-GHS-TB or equivalent). Power and UART share the same four pins on that connector.

| Pin | Signal | Typical wire colour | Notes |
|---|---|---|---|
| 1 | Power + | grey | 5–12 V depending on motor firmware |
| 2 | GND | grey | Common ground |
| 3 | TX (ESP → Motor) | grey | 3.3 V logic, 2400 baud half-duplex |
| 4 | RX (Motor → ESP) | mauve / light purple | 3.3 V logic |

> **Verify before wiring:** Wire colours can vary between production batches. Always confirm pin assignments with a multimeter or by comparing against the original controller board you are replacing before connecting power.

Connect the harness directly to your ESP board:

| Signal | Wemos D1 Mini | ESP32 (example) |
|---|---|---|
| TX (ESP → Motor) | D5 / GPIO14 | GPIO23 |
| RX (Motor → ESP) | D6 / GPIO12 | GPIO5 |
| GND | GND | GND |
| Power | 5–12 V rail | 5–12 V rail |

> **Stock firmware minimum voltage:** The factory motor requires at least 6.7 V to respond. If the motor is unresponsive, send `[0x00, 0xFF, 0x9A, 0x40, 0x48, 0x08]` once via `uart.write` to lower the threshold.

> **5 V operation:** The [mjuhanne/fyrtur-motor-board](https://github.com/mjuhanne/fyrtur-motor-board) firmware enables 5 V operation, but flashing it requires opening the motor to access the internal connector. If you are using the stock firmware, no disassembly is needed.

---

## Installation

### Option A — Git source (recommended)

Reference this repository directly in your ESPHome YAML so updates are just a re-flash away:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/your-user/fyrtur-esphome
      ref: main
    components: [fyrtur]
```

### Option B — Local path

Clone the repo, then point ESPHome at the local `components/` folder:

```bash
git clone https://github.com/your-user/fyrtur-esphome.git
```

```yaml
external_components:
  - source:
      type: local
      path: components
```

---

## Quick Start

Choose the path that matches your setup.

---

### Option A — Home Assistant ESPHome add-on

The easiest route if you already run Home Assistant.

1. In Home Assistant go to **Settings → Add-ons**, install the **ESPHome** add-on, and open its UI from the sidebar.
2. Click **+ New Device** and follow the wizard — give it a name and select your board (D1 Mini or ESP32).
3. Once the device card appears, click **Edit** to open the YAML editor.
4. Replace the generated content with one of the examples from this repo (or paste the relevant sections from [Configuration Reference](#configuration-reference) into the generated skeleton). Make sure the `external_components` block is present at the top level:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/your-user/fyrtur-esphome
      ref: main
    components: [fyrtur]
```

5. Click **Save**, then **Install**.
   - **First flash:** select *Plug into this computer* for browser-based web serial flashing (USB cable to the machine running your browser), or *Manual download* to flash with a separate tool.
   - **Subsequent updates:** fully wireless via OTA — just hit **Install** again.
6. The device appears automatically in Home Assistant once it connects to Wi-Fi.

> **Secrets:** the ESPHome add-on manages `secrets.yaml` for you. Click the **Secrets** button in the editor toolbar to add or edit entries.

---

### Option B — ESPHome CLI

#### 1. Create your secrets file

Create `secrets.yaml` next to your YAML config (already in `.gitignore`, never committed):

```yaml
wifi_ssid: "YourNetwork"
wifi_password: "YourPassword"
ap_password: "FallbackAPPassword"
api_key: "base64-encoded-32-byte-key"   # see below
ota_password: "your-ota-password"
```

Generate a valid `api_key`:

```bash
esphome generate-secrets
```

#### 2. Pick an example config

```bash
cp examples/d1-mini.yaml my-blind.yaml   # or examples/esp32.yaml
```

Open the file and set these fields:

| Field | What to change |
|---|---|
| `name:` | Unique device hostname (lowercase, no spaces) |
| `friendly_name:` | Display name in Home Assistant |
| `tx_pin` / `rx_pin` | GPIO pins matching your wiring |
| Button GPIO numbers | Pins for your physical up/down buttons |

#### 3. Flash

The first flash must be done over USB:

```bash
esphome run my-blind.yaml
```

All subsequent updates are wireless via OTA once the device is on the network.

---

## Configuration Reference

Minimal YAML — UART bus + Fyrtur cover platform:

```yaml
uart:
  id: motor_uart
  tx_pin: GPIO14   # D5 on D1 Mini
  rx_pin: GPIO12   # D6 on D1 Mini
  baud_rate: 2400
  rx_buffer_size: 64

cover:
  - platform: fyrtur
    id: the_blind
    name: "Blind"
    uart_id: motor_uart
    calibration_needed:        # optional — exposes a binary_sensor (class "problem")
      name: "Blind calibration needed"
```

### Minimum voltage (custom firmware only)

If you are running the [mjuhanne/fyrtur-motor-board](https://github.com/mjuhanne/fyrtur-motor-board) firmware, you can expose a Home Assistant `number` entity that reads the motor's stored minimum operating voltage on boot and writes a new value whenever you change it:

```yaml
cover:
  - platform: fyrtur
    id: the_blind
    name: "Blind"
    uart_id: motor_uart
    min_voltage:
      name: "Blind min voltage"
```

The entity appears under **Configuration** in Home Assistant with a range of 4.0–12.0 V and a step of 0.1 V. The lower bound is set at 4.0 V — firmware testing shows the module stops responding below approximately 3.7 V, so values beneath that serve no purpose. The value is stored in the motor's EEPROM and persists across power cycles. This option has no effect on the stock IKEA firmware.

> **EEPROM wear warning:** Every change writes to the motor's EEPROM, which has a limited number of write cycles. Set this value once and leave it — do not automate or script repeated changes.

### Calibration buttons (recommended)

Expose calibration actions as Home Assistant buttons:

```yaml
button:
  - platform: template
    name: "Calibrate now"
    on_press:
      - lambda: 'id(the_blind).calibrate();'

  - platform: template
    name: "Set as max length"
    on_press:
      - lambda: 'id(the_blind).set_max_length();'

  - platform: template
    name: "Reset max length"
    on_press:
      - lambda: 'id(the_blind).reset_max_length();'
```

See [`examples/`](examples/) for complete, ready-to-flash configurations.

---

## Entities

| Entity | Type | Description |
|---|---|---|
| Blind | `cover` | Open / close / stop / set position (0–100 %) |
| Blind calibration needed | `binary_sensor` | On until calibration completes |
| Calibrate now | `button` | Run full calibration sequence |
| Set as max length | `button` | Store current position as fully closed (100 %) |
| Reset max length | `button` | Restore factory closed limit and recalibrate |
| Min voltage | `number` | Motor's stored minimum operating voltage (custom firmware only) |

---

## Calibration & First-time Setup

The blind must be calibrated once before it accepts position commands.

### Step 1 — Calibrate the open position

1. Press **Calibrate now** in Home Assistant (or via the physical button).
2. The motor drives up until it stalls against the hard stop, retreats 17 ° to protect the mechanism, then records that point as position 0 % (fully open).
3. The *Blind calibration needed* sensor turns off and position is saved to flash.

### Step 2 — Set the closed limit *(optional)*

The motor ships with a factory closed limit that may not match your window height.

1. Lower the blind to your desired fully-closed position using the HA controls or physical buttons.
2. Press **Set as max length**.
3. The motor stores the current position as 100 % (fully closed). Home Assistant updates immediately.

### Step 3 — Reset the closed limit

Pressing **Reset max length** restores the factory default closed limit and immediately re-runs the calibration sequence to re-establish the open reference point.

---

## How It Works

### State machine

```
IDLE ──ping──> PING_WAIT ──pong──> execute pending command
                                    ├── MOVING       (open / close / position / stop)
                                    ├── CAL_WAIT_UP  (calibrate / reset_max_length)
                                    └── CAL_WAIT_DOWN
```

Active states poll the motor every 500 ms. Timeouts: 90 s for movement, 10 s for the calibration descent. Three consecutive ping failures return the component to IDLE.

### Position persistence

On every stop, the current position and calibration flag are written to NVS flash. On the next boot, the saved position is restored to the motor via `SET_LOCATION` (no physical movement) and published to Home Assistant immediately — before the first motor status packet arrives.

---

## Motor Protocol Reference

Frame format (TX): `[0x00, 0xFF, 0x9A, cmd1, cmd2, cmd1 XOR cmd2]`

### Commands

| Command | cmd1 | cmd2 | Description |
|---|---|---|---|
| Ping | `0xA0` | `0x01` | Wake motor; expect `0xBA` reply |
| Go to position | `0x10–0x1F` | byte | 12-bit target (motor % × 16, max 1600) |
| CMD_UP (stall) | `0x0A` | `0xDD` | Drive to top hard stop; sets location = 0 |
| CMD_DOWN (max) | `0x0A` | `0xEE` | Drive to max curtain length |
| CMD_DOWN_17 | `0x0A` | `0x0E` | Move down 17 ° |
| Stop | `0x0A` | `0xCC` | Stop immediately |
| Set location | `0x50–0x5F` | byte | Report current position; no movement |
| Request status | `0xCC` | `0xDE` | Request `0xDA` extended status packet |
| Request limits | `0xCC` | `0xDF` | Request `0xDB` limit status packet |
| Set max length | `0xFA` | `0xEE` | Store current position as closed limit |
| Reset max length | `0xFA` | `0x00` | Restore factory limit; stall at top |

### RX packet types

| Type | Size | Contents |
|---|---|---|
| `0xBA` | 8 B | Ping response |
| `0xD8` | 8 B | Basic status (consumed, not processed) |
| `0xDA` | 11 B | Extended status: motor_status, position integer + fractional byte |
| `0xDB` | 9 B | Limit status: max_curtain_length in Hall-sensor ticks |

### Motor status codes (`0xDA` data[0])

| Value | Meaning | Active |
|---|---|---|
| 0 | Stopped | No |
| 1 | Moving | Yes |
| 2 | Stopping | Yes |
| 3 | Calibrating / endpoint | Yes |
| 5 | Stalled | Yes |
| 6 | Error | No |

**Position convention:** motor 0 % = fully open (top), 100 % = fully closed (bottom). ESPHome: 1.0 = open, 0.0 = closed.

---

## Troubleshooting

**Motor does not respond**
- Verify wiring and supply voltage (≥ 6.7 V for stock firmware, ≥ 5 V for mjuhanne firmware).
- The motor enters sleep between commands; the component wakes it with a ping before every operation.
- Send the minimum-voltage override frame once via `uart.write`: `[0x00, 0xFF, 0x9A, 0x40, 0x48, 0x08]`.

**Position is wrong after reboot**
- Ensure calibration has been run at least once — the *Blind calibration needed* sensor should be off.
- NVS flash survives OTA updates but is erased by a full chip erase (`esphome clean`).

**Position jumps to 50 % during calibration**
- Expected behavior. The motor reports a hardcoded 50 % while its internal calibration flag is set. Actual position is reported once calibration completes.

---

## Contributing & Documentation

The [`docs/`](docs/) folder contains structured memory files in **[AION v3.3](https://github.com/taita2104/aion)** format. AION (AI Interop Object Notation) is a token-efficient machine-readable notation designed for AI-to-AI knowledge exchange — the files act as a compact semantic digest of the project that an AI assistant can consume directly when helping with contributions or troubleshooting.

| File | Contents |
|---|---|
| [`docs/motor-protocol.aion`](docs/motor-protocol.aion) | Full UART protocol reference: frame format, command table, RX packet layout, position encoding, firmware side-effects |
| [`docs/component-design.aion`](docs/component-design.aion) | Component architecture: state machine, pending-action table, calibration flow, NVS persistence, key design decisions |
| [`docs/project-overview.aion`](docs/project-overview.aion) | Project purpose, motor firmware compatibility, hardware connector spec, wire colours, feature summary |

If you open an issue or submit a PR, sharing these files with your AI assistant of choice will give it the full context needed to reason about the codebase without having to reverse-engineer the source.

---

## Credits

- [mjuhanne/fyrtur-esp](https://github.com/mjuhanne/fyrtur-esp) — original Fyrtur ESP firmware that reverse-engineered the motor UART protocol and directly inspired this project.
- [mjuhanne/fyrtur-motor-board](https://github.com/mjuhanne/fyrtur-motor-board) — open-source STM32 motor firmware enabling clean 5 V operation.

---

## License

[GNU Lesser General Public License v2.1](LICENSE)
