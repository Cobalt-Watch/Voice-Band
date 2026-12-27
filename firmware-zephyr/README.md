# Voice Band on Zephyr, with Cobalt Link

The firmware of the Voice Band rewritten on Zephyr, speaking **Cobalt Link**, the
low-power link of the CB-91AI watch: a note is recorded offline, the band calls the
phone, the phone takes the note and answers, and the radio goes silent again.

> **State: compiled and tested on a PC, never run on a board yet.** The first
> firmware (`../firmware`) is untouched and stays the one to flash until the
> [bench checks](#to-check-on-the-first-board) are done.

Hardware: Seeed XIAO nRF52840 Sense, a 110 mAh LiPo, USB-C, one button, the RGB LED
of the board. No screen.

## The button

| Gesture | What it does |
|---|---|
| Hold | Records for as long as it is held, 120 s at most. Release: the note is kept |
| One click | Calls the phone |
| Two clicks | Shows the battery on the LED |
| Two clicks, then hold 5 s, **on USB** | Opens the USB drive, to update |
| Two clicks, then hold 8 s, **on battery** | Reset: forgets the phone **and erases the notes** |

While the app holds a session open, clicks are sent to it (play/pause, next...)
and do nothing on the band.

## The LED

Each message has its own count or rhythm, not only its colour.

| LED | Meaning |
|---|---|
| Red, blinking | Recording |
| Blue, one short blink | Note kept, or phone called |
| Blue, breathing | Waiting for the app's verdict |
| Green, one long blink | Understood |
| Red, two blinks | Not understood |
| Red, four fast blinks | Nothing recorded (flash full, a fault), or battery empty |
| White, breathing | A phone may pair now |
| Green, three blinks / red, three blinks | Paired / pairing failed |
| Amber, one blink after another message | Battery low (15 %) |
| One to four blinks, after two clicks | Battery in quarters: green, amber under 50 %, red at 15 % |
| Amber, breathing / green, dim | Charging / charged |
| White, fast | Two clicks then held: update or reset to come, let go to cancel |

The app can also light it with a colour and an effect (Cobalt Link key `0x05`).

## What differs from the watch, for a phone app

- **Pairing asks for no code.** The band cannot show one: LE Secure Connections, Just
  Works. The link is encrypted but the phone is not authenticated. In exchange, a band
  that has its phone refuses any other, and a band without one is only visible for
  2 min 10 after a press or a start. An app that insists on an authenticated bond, or
  waits for a code, will not pair.
- **No update over Bluetooth** (no SMP service): updates go through USB.
- Settings `0x01` (12/24 h) and `0x02` (display) answer "unknown".
- The status line (`0x11`) says `band` where the watch says `watch`, and the model of
  the Device Information Service is `Voice Band`.
- `battery_mv` of HELLO and of the journal is that of a LiPo, 3.3 to 4.2 V. The
  percentage is in the Battery Service.
- The name is `Cobalt XXXX`, as before, until the app gives another.

Everything else is the same protocol: service `c0b91b00-256e-46f9-8d7b-d9c643908667`,
notes in LC3 at 16 kbit/s, container v2.

## Battery life: an estimate, not a measurement

| | Assumption | Per day |
|---|---|---|
| At rest | 10 to 50 uA for the whole board | 0.24 to 1.2 mAh |
| 20 notes of 10 s | 5 mA recording, then the link and the LED: about 0.03 mAh each | 0.6 mAh |
| Total | | 0.8 to 1.8 mAh |

With 90 mAh usable out of 110: **50 to 110 days**. The current at rest of the XIAO
itself decides, and only a measurement will tell. Meanwhile, the band writes its
voltage in its journal every 10 minutes, which the phone reads (key `0x12`): a few
days worn give the real slope without any instrument.

## Build

```bash
python3 -m venv venv && . venv/bin/activate && pip install west
west init -m https://github.com/cobalt-watch/voice-band --mf firmware-zephyr/west.yml ws
cd ws && west update && west zephyr-export
pip install -r zephyr/scripts/requirements.txt
west sdk install -t arm-zephyr-eabi

west build -b xiao_ble/nrf52840/sense -s voice-band/firmware-zephyr
```

`-- -DEXTRA_CONF_FILE=debug.conf` gives the development image: log on USB, always
visible, **no pairing**. Never on a band one wears.

The tests of the logic need only gcc and make: `make -C tests/host`.

## Flash

1. Plug the band in and press the reset button of the XIAO twice: a USB drive appears.
2. Copy `build/zephyr/zephyr.uf2` to it. The band restarts by itself.

Later updates need no reset button: two clicks, then hold 5 s, on USB. To go back to
the first firmware, flash it the usual way. The bootloader is not modified. Notes
still on a band with the first firmware are lost: take them out first.

## To check on the first board

In this order; each one could not be checked without hardware.

1. It starts: one white blink, then white breathing.
2. The button: read on **D9** (the code of the first firmware) and on **D1** (its
   documentation), whichever is wired.
3. A note is clear and at the right level (`CONFIG_CB91AI_MIC_GAIN_DB`).
4. Pairing with the phone app, then a note from end to end.
5. The battery: voltage against a multimeter, and amber then green on USB (P0.17 is
   taken for the output of the charger).
6. Two clicks then hold on USB opens the drive, also with the OTAFIX bootloader.
7. The time survives the reset of a crash (retained RAM under the bootloader's).
8. The current at rest, when an instrument is at hand.

## Where the code comes from

`lib/`, `src/{session,store,tlog,notes,recorder,take,clicks,link,radio,recall,daily,stuck,counts,counters,events}`
and their tests come from the firmware of the
[CB-91AI](https://github.com/cobalt-watch/cb-91ai) at commit `7bd0f2d`, under the
Apache License 2.0 (`LICENSE`, `NOTICE`; the rest of this repository is MIT). They
keep the names and comments of the watch, so that a fix can move from one to the other.
Changed on the way: `store` (2 MB of flash), `take` (the release ends a note),
`link` (pairing, settings), `radio` (advertising), `notes`, `recorder` and `events`
(what the band does not have). `src/{band,button,battery,lipo,light,led,pairing,main}`
are the band's own.
