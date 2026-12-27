# Voice Band

**Open-source firmware for a screenless, push-to-talk voice wearable — built on the Seeed XIAO nRF52840 Sense.**

[![Watch the demo](https://img.youtube.com/vi/h-IMiWnr6Pg/maxresdefault.jpg)](https://youtu.be/h-IMiWnr6Pg)

[Order your kit now](https://www.tindie.com/stores/cobalt-watch/)

Press the button, speak, release. Voice Band turns a stamp-sized nRF52840 board
into a wrist-worn voice input: the onboard PDM microphone records, the firmware
compresses the audio and streams it over BLE to a companion app that handles
transcription and actions. No screen, no always-on listening.

This repository contains the **firmware only** — a self-contained building block.
Pair it with the companion app, or use the [documented BLE protocol](#ble-protocol)
below to build your own client.

---

## How it works

```mermaid
flowchart LR
    A["Button<br/>(long press)"] --> B["PDM mic<br/>16 kHz mono"]
    B --> C["IMA ADPCM<br/>4:1 compression"]
    C --> D["BLE NUS<br/>stream"]
    D --> E["Companion app<br/>STT + actions"]
```

The firmware's job stops at the BLE stream: capture, compress, transmit. Everything
downstream (speech-to-text, intent, execution) happens on the paired client.

---

## Gestures

The firmware detects button gestures and reports them over BLE:

| Gesture | Reported event |
|---|---|
| Long press | Voice recording (push-to-talk) |
| Single click | Play / Pause |
| Double click | Next track |
| Triple click | GPS bookmark |

---

## Hardware

| Component | Details |
|---|---|
| MCU board | Seeed XIAO nRF52840 **Sense** (Cortex-M4F, 64 MHz) |
| Microphone | MSM261D3526H1CPM (PDM, 16 kHz mono) — **onboard** |
| Flash | P25Q16H 2 MB (QSPI, LittleFS) — **onboard** |
| BLE | 5.0, 2 Mbps PHY, MTU 247, Nordic UART Service |
| Battery | LiPo 110 mAh (3.7 V), USB charging |
| LED | Onboard RGB — red = recording, blue = transfer, green = charging |
| Button | Push-to-talk on D1 (50 ms debounce, 300 ms multi-press window) |

**Power:** ~20–50 mA active, ~0.4 µA in System OFF. Auto-sleep after 10 s of inactivity.

> The microphone and flash are part of the XIAO Sense module — no separate parts
> to source. That's why a full voice wearable fits in a watch-sized case.

---

## Get one

**[→ Order your kit now](https://www.tindie.com/stores/cobalt-watch/)** — flashed, tested, ready to pair.
Hand-assembled in small batches.

Prefer to build your own? Everything you need is here and below.

### Bill of materials

| Component | Reference | ~Price | Source |
|---|---|---|---|
| MCU board | Seeed XIAO nRF52840 **Sense** | ~€18 | [Seeed](https://www.seeedstudio.com/Seeed-XIAO-BLE-Sense-nRF52840-p-5253.html) |
| Battery | LiPo 110 mAh (3.7 V) | ~€6 | [AliExpress](https://fr.aliexpress.com/item/1005009111487148.html) |
| Button | Momentary tactile push-button | ~€1 | — |
| Enclosure | 3D-printed case (STL on request) | ~€1 filament | — |
| **Total** | | **~€26** | |

Building it yourself costs ~€26 in parts plus a few hours of assembly, flashing,
and testing. The assembled version saves you that time.

---

## BLE protocol

Voice Band advertises as a BLE peripheral exposing the **Nordic UART Service (NUS)**.
This lets you write your own client without the companion app.

- **Transport:** NUS, 2 Mbps PHY, MTU 247
- **Trigger:** a long button press starts a recording; the firmware streams audio frames over the NUS TX characteristic until release
- **Audio format (`CVOX`):** a 34-byte header followed by IMA ADPCM data (4:1 compression), 16 kHz mono

To consume the stream on your client: read the `CVOX` header, decode the IMA ADPCM
payload back to 16-bit PCM, and wrap it as WAV (or feed it directly to your STT
engine). The exact header layout is defined in `include/` — see the audio headers.

---

## Bootloader & OTA updates

The `bootloader/` folder contains a custom **OTAFIX** build of the Adafruit nRF52 bootloader that fixes a silent failure in wireless updates.

- **Note** Pre-assembled bands ship with the updated bootloader already flashed — no bootloader step is required. Just pair and use.
- **Step 1:** run `flash_otafix.ps1` to flash the bootloader over USB — once per board.
- **Step 2:** use **nRF Connect for Mobile** to push firmware updates over the air, no cable needed.

Full instructions: [bootloader/README.md](bootloader/README.md)

---

## Next firmware: Zephyr and Cobalt Link

[`firmware-zephyr/`](firmware-zephyr/README.md) is a rewrite on Zephyr that speaks
Cobalt Link, the low-power link of the CB-91AI watch. It compiles and its logic is
tested on a PC, but it has not run on a board yet: the firmware below stays the one to
flash.

---

## Build & flash

### Requirements

- [PlatformIO](https://platformio.org/)
- A Seeed XIAO nRF52840 Sense

### Flash

```bash
git clone https://github.com/YOUR_HANDLE/Voice-Band.git
cd Voice-Band/firmware
pio run -t upload
```

---

## Project structure

```
Voice-Band/
├── firmware/         # PlatformIO project — the voice band firmware
│   ├── include/      # Headers (config, BLE, audio, LED, power, button)
│   ├── src/          # Sources (main loop, PDM capture, ADPCM, flash, button)
│   ├── docs/         # User guide & technical notes
│   └── platformio.ini
├── firmware-zephyr/  # Next firmware: Zephyr and Cobalt Link (not run on a board yet)
└── bootloader/       # nRF52840 bootloader (USB flashing + BLE/DFU updates)
```

---

## Tech stack

| Layer | Technologies |
|---|---|
| Language | C++ / Arduino (Adafruit nRF52 BSP) |
| Build | PlatformIO |
| BLE | Nordic UART Service (NUS) |
| Storage | LittleFS on QSPI flash |
| Audio | PDM capture, IMA ADPCM (4:1), `CVOX` container |

---

## Roadmap

- OTA firmware updates (DFU over BLE)
- Documented enclosure (STL + heat-set insert guide)
- Next batch of assembled units

---

## License

[MIT](LICENSE) — do what you like with the firmware. If you build something on it,
a link back is appreciated but not required.
