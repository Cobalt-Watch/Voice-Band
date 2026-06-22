# Bootloader

This folder contains everything needed to flash the custom OTAFIX bootloader onto the Seeed XIAO nRF52840 Sense, and then push firmware over the air using nRF Connect.

**Bootloader:** `xiao_nrf52840_ble_sense_bootloader-0.9.2-OTAFIX2.2-BP1.3_s140_7.3.0.zip`

---

## Step 1 — (Optional) Cut the gold loop

The XIAO nRF52840 Sense has a solder bridge ("gold loop" / J1) on the bottom of the board that keeps the battery connected at all times. Cutting it is **not required** to flash or use OTA, but it is recommended if you want full control over battery power — for example, to disconnect the battery without unplugging it.

To cut it: flip the board over, locate the small solder bridge labelled **J1** (near the battery pads), and cut it with a scalpel or the edge of a craft knife. You can re-bridge it later with a drop of solder if needed.

---

## Step 2 — Flash the OTAFIX bootloader over USB

The OTAFIX bootloader fixes a bug in the stock Adafruit bootloader that causes OTA updates to fail silently. You only need to do this once per board.

**Requirements:** Windows, USB cable, the board connected in normal mode (not UF2/mass storage mode).

1. Connect the XIAO to your PC via USB.
2. Make sure it appears as a serial port (COM port) in Device Manager — **do not** double-tap the reset button, you want normal mode, not the UF2 drive.
3. Right-click `flash_otafix.ps1` → **Run with PowerShell**.
4. Press Enter when prompted. The script detects the COM port automatically.
5. If multiple COM ports are listed, pick the one corresponding to the XIAO.
6. The flash takes a few seconds. When done you should see `SUCCES - Bootloader OTAFIX installe.`
7. Double-tap the reset button to enter UF2 mode and verify: open `INFO_UF2.TXT` on the drive that appears — it should mention `OTAFIX`.

> The script uses `adafruit-nrfutil.exe` (included) and sends the bootloader package at 1200 baud touch, which triggers the DFU serial mode automatically.

---

## Step 3 — Push firmware OTA with nRF Connect

Once the OTAFIX bootloader is installed, you can update the firmware wirelessly from your phone — no USB cable needed.

### Build the DFU package

In the `firmware/` folder:

```bash
pio run -t upload         # flash once over USB to verify it works
# then build the OTA package:
pio run -t buildfs        # if using LittleFS, otherwise skip
pio run                   # produces .hex in .pio/build/<env>/
```

Then run the helper script from the repo root to package the hex into a DFU zip:

```bash
bash generate_dfu.sh
```

This produces a `dfu_package.zip` ready for nRF Connect.

### Send it over the air

1. Install **nRF Connect for Mobile** (iOS or Android).
2. Open the app, tap **Scanner**, and connect to your Voice Band device.
3. Once connected, tap the **DFU** icon (top right).
4. Select **Distribution packet (ZIP)** and pick your `dfu_package.zip`.
5. Tap **Start**. The LED will blink during transfer.
6. When complete, the device reboots automatically into the new firmware.

> If the DFU button is greyed out or the transfer fails immediately, the OTAFIX bootloader may not be installed — go back to Step 2.
