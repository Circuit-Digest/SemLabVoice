# SemLab AI Voice Module Dev-Board: unlocking it for your own firmware

The SemLab AI Voice Module Dev-Board, "the board" in this guide, is two things:
- **A voice assistant,** with SemLab's firmware: you set it up in its web page and extend it without changing its firmware, by AT commands from your own board ([HOST_MCU_GUIDE.md](HOST_MCU_GUIDE.md)), a Lua script on the module ([SCRIPTING.md](SCRIPTING.md)), its REST API ([REST_API.md](REST_API.md)) or AI apps over MCP ([MCP_SERVER.md](MCP_SERVER.md)).
- **An ESP32-S3 board for your own firmware,** once you **unlock** it. Unlocking erases SemLab's firmware for good and gives you the whole board: the chip, the codec, the mics, the speaker, the LED, the battery and every free GPIO.

This guide is about the second, and about the one rule that keeps the first working until then. The pinout as a picture, the schematics and what each part does are in the [documentation](https://circuitdigest.com/wiki/semlab-ai-voice-module).

**The two buttons:** the board prints them **RST** and **IO0**. This guide calls them RESET and BOOT, as most tools do.

## The one rule: unlock first, then program

**Before you unlock the board, don't upload anything to it**: no Arduino Upload, no `idf.py flash`, no PlatformIO upload, no MicroPython, no `esptool` write or erase.

SemLab's firmware is stored encrypted, with a separate key for each module. Anything else written to the flash is read back through that key as garbage, so after an upload the board **no longer starts**. Recent tools stop such an upload before writing anything: on a board in testing, the Arduino IDE (ESP32 core 3.3) stopped with

```
Detected flash encryption and secure download mode enabled.
Flashing plaintext binary may brick your device!
```

and esptool 4.7 and later have the same check. That message means **your board is still locked: unlock it first.** Never add `--force` to get past it: the upload is then written and the board stops starting. Older tools may write without any warning, and esptool doesn't refuse `erase-region` on this board. If it happens, see [If your board doesn't start](#if-your-board-doesnt-start).

**Pressing BOOT on its own is harmless.** The board waits silently in the chip's loader until you press RESET.

## If your board doesn't start

After an upload before unlocking, the status light stays dark or keeps restarting, and the board's web page doesn't answer. Your settings, your keys and your free trial are still on it: SemLab can repair it.

1. **Find its MAC address.** Hold BOOT while you plug in the USB cable, then let go. The board's USB port shows up with the ID 303A:1001, and its serial number is the board's MAC address. To read it:
   - Windows: Device Manager, the new COM port, Properties › Details › Device instance path: the part after the last `\` is the MAC.
   - Any system with Python: `python -m serial.tools.list_ports -v`.
2. **Ask SemLab for a recovery:** write to dharageswaran@semiconmedia.com with that MAC address (and the serial number if you have it: it is on the web page's Settings › About).
3. SemLab either repairs the board, or sends you a folder of files for it: a `README.txt` with each step and the exact commands, and a `requirements.txt` with the two Python tools they need (esptool and pyserial). **The files start only on your board.** Writing them takes 5 to 7 minutes; then press RESET.

## Unlocking

**What it does:**
- It erases SemLab's firmware, your settings, keys and Wi-Fi networks, your files and the speech models.
- It **ends the free trial**: the board's trial key is erased with the rest, and its unused credit isn't used.
- It turns flash encryption off on the chip **for good**. You can't turn it on again for your own firmware.
- **It can't be undone.** There is no way back to SemLab's firmware, and SemLab's updates stop for this board.

**What stays:** all the hardware, and the chip's **Secure Download Mode**, which an eFuse turned on at the factory and nothing can turn off. It limits some upload tools: see [Secure Download Mode](#secure-download-mode).

**How, from the web page:**
1. Settings › About › **Unlock this board…**
2. Read the warning, tick the box, and type the board's serial number (or MAC address) back.
3. Within 60 seconds, **hold IO0 (BOOT) for 5 seconds.** The light blinks red, then grows brighter while you hold it.
4. The board restarts and erases itself, its light breathing red, then the light goes out and it restarts with nothing to start: about 30 seconds in all. **Don't unplug it during that time.**

**How, over USB** (the board's own USB port, any serial terminal):
1. `AT+UNLOCK="<serial or MAC>"` answers a one-time code.
2. Within 60 seconds, `AT+UNLOCK="<serial or MAC>",<code>`.
3. Within 30 seconds, hold IO0 (BOOT) for 5 seconds, as above.

Details: [`AT+UNLOCK`](AT_COMMANDS.md#the-chips-protection-and-unlocking).

## After unlocking

### The board

| | |
| :--- | :--- |
| Chip | ESP32-S3 (ESP32-S3R8): two cores at 240 MHz, Wi-Fi, Bluetooth LE |
| Memory | 16 MB flash (quad SPI, 80 MHz); 8 MB PSRAM inside the chip (octal SPI, 80 MHz) |
| USB | The chip's own USB (USB-Serial-JTAG): serial port, uploads and JTAG over one cable |
| Audio out | ES8311 codec, then an LPA2103A amplifier (11.5 dB gain) to the speaker |
| Audio in | ES7210 four-channel ADC: mic 1, mic 2, and a loopback of the speaker signal (taken before the amplifier, for echo cancellation) |
| Light | One WS2812B RGB LED |
| Power | USB, or the battery through the board's charger |

### Pins

Pins are named by their GPIO number: IO4 on the board is GPIO 4. One is misprinted: `1013` is IO13, GPIO 13. All of them take 3.3 V at most.

**Free for your projects:** GPIO 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17, 18, 41 and 42, and the pins printed TXD (GPIO 43) and RXD (GPIO 44). The chip sends a few lines of start-up text on TXD at every restart, so don't put a relay there.

The holes printed VOP and VON carry the sound before the amplifier: never connect a speaker to them.

**Used by the board:**

| GPIO | Used for |
| :--- | :--- |
| 0 | IO0 (BOOT), the boot button (low when pressed). A strapping pin: held low at a reset, the chip starts its loader |
| 3 | Battery voltage, through a 200 kΩ / 100 kΩ divider (multiply the reading by 3) |
| 16 | The RGB LED (WS2812B data) |
| 19, 20 | USB D− and D+ |
| 21 | I2S data in, from the ES7210 (the mics) |
| 38 | I2C SDA, shared by the codecs: ES8311 at 0x18, ES7210 at 0x40 |
| 39 | I2S bit clock |
| 40 | I2S master clock |
| 45 | I2S word select (LRCK). A strapping pin |
| 46 | The speaker amplifier's enable (high: on). A strapping pin |
| 47 | I2C SCL, shared by the codecs |
| 48 | I2S data out, to the ES8311 (the speaker) |
| 26 to 37 | The flash and the PSRAM, inside the module: never use them |

The I2S port runs in full duplex: the ES8311 plays a 16-bit stereo stream, and the ES7210 records four channels (TDM, 64-bit frames).

### Settings for your tools

**Arduino IDE** (the "esp32" boards by Espressif, version 3):

| Setting | Value |
| :--- | :--- |
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| Flash Mode | QIO 80MHz |
| PSRAM | OPI PSRAM |
| Partition Scheme | any 16 MB scheme, such as 16M Flash (3MB APP/9.9MB FATFS) |
| USB CDC On Boot | Enabled (so `Serial` prints on the USB port) |
| USB Mode | Hardware CDC and JTAG |
| Erase All Flash Before Sketch Upload | **Disabled** (Secure Download Mode refuses it) |

Then add the file in [Secure Download Mode](#secure-download-mode), once.

**PlatformIO:**

```ini
[env:semlab]
platform = espressif32
board = esp32-s3-devkitc-1
framework = arduino
board_build.flash_size = 16MB
board_upload.flash_size = 16MB
board_build.arduino.memory_type = qio_opi
build_flags = -DBOARD_HAS_PSRAM -DARDUINO_USB_CDC_ON_BOOT=1
```

**ESP-IDF:** `idf.py set-target esp32s3`, then in `idf.py menuconfig`: Serial flasher config › Flash size 16 MB; Component config › ESP PSRAM › Support for external, SPI-connected RAM, mode Octal; the console on USB Serial/JTAG. `idf.py flash` works unchanged, with no button, more slowly: about 20 seconds for a small program, about 7 minutes for 6 MB (see below).

**MicroPython:** on MicroPython's download page for `ESP32_GENERIC_S3`, the files under "Firmware (Support for Octal-SPIRAM)", named `ESP32_GENERIC_S3-SPIRAM_OCT-<date>-<version>.bin`. Erase with `erase-region`, not `erase-flash`, which Secure Download Mode refuses (and without an erase MicroPython doesn't start, since the old firmware's data is still on the flash). **Only after unlocking:** on a locked board esptool doesn't refuse `erase-region`, and it erases your settings, the serial number and the free trial with the firmware, where a recovery brings back only the firmware. With your board's port in place of `<PORT>` (always give it: with other boards plugged in, esptool may pick one of them):

```
python -m esptool --chip esp32s3 -p <PORT> erase-region 0 0x1000000
python -m esptool --chip esp32s3 -p <PORT> write-flash --flash-size 16MB 0 <firmware>.bin
```

The erase takes about 30 seconds and the write about 2 minutes, with no button. MicroPython's REPL then appears as a new port, USB ID 303A:4001, whose serial number is the MAC address without colons. **To upload anything else afterwards, hold BOOT, press and release RESET, then let go of BOOT:** esptool can't reset the board into download mode through MicroPython's port, and `machine.bootloader()` leaves the board silent until you press RESET. After the upload, press RESET again.

### Download mode

Most tools put the board into download mode by themselves, through the USB port. If one doesn't: **hold BOOT, press and release RESET, then let go of BOOT** (or hold BOOT while plugging the cable in).

**If your program doesn't start after an upload, press RESET.** After a start with BOOT held, the chip stays in its loader until a full reset, and a reset over USB isn't one.

### Secure Download Mode

Every unlocked board keeps the chip's Secure Download Mode. With it:
- **Works:** writing to the flash and erasing regions of it, more slowly: the tools' fast loader and compressed writes are refused.
- **Doesn't work:** reading the flash back, reading the MAC address or the eFuses with esptool, and erasing the whole chip.
- **The flash size isn't detected.** The chip assumes 2 MB, so anything written above 2 MB needs `--flash-size 16MB` (an Arduino sketch at 0x10000 is fine without it; a file system image isn't).

**Arduino IDE: one file, once.** The ESP32 core always uploads with compression (`-z`), which Secure Download Mode refuses ("command 0x10 not supported"), and no menu setting turns it off. Add a file named `platform.local.txt` next to the core's `platform.txt` (on Windows: `%LOCALAPPDATA%\Arduino15\packages\esp32\hardware\esp32\<version>\`), with these two lines, which are the core's own without `-z`:

```
tools.esptool_py.upload.pattern_args=--chip {build.mcu} --port "{serial.port}" --baud {upload.speed} {upload.flags} --before default-reset --after hard-reset write-flash {upload.erase_cmd} --flash-mode keep --flash-freq keep --flash-size keep {build.bootloader_addr} "{build.path}/{build.project_name}.bootloader.bin" 0x8000 "{build.path}/{build.project_name}.partitions.bin" 0xe000 "{runtime.platform.path}/tools/partitions/boot_app0.bin" 0x10000 "{build.path}/{build.project_name}.bin" {upload.extra_flags}
tools.esptool_py.program.pattern_args=--chip {build.mcu} --port "{serial.port}" --baud {upload.speed} {upload.flags} --before default-reset --after hard-reset write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 "{build.path}/{build.project_name}.bin"
```

Restart the Arduino IDE. Uploads then take about 30 seconds for a typical sketch, with no buttons. Add the file again after updating the core.

**PlatformIO** also uploads with compression, and its platforms before `espressif32` 9.0.0 ask the chip for its flash size whatever `board_upload.flash_size` says. Secure Download Mode refuses both ("Detecting flash size is not supported in secure download mode"). Add this line to your `platformio.ini`:

```ini
extra_scripts = post:sdm_upload.py
```

and this file, `sdm_upload.py`, next to it:

```python
# Uploads to a board in Secure Download Mode: no compression, and the
# flash size given rather than detected (the chip refuses both).
Import("env")
flags = [f for f in env["UPLOADERFLAGS"] if f not in ("-z", "--compress")]
env.Replace(UPLOADERFLAGS=["16MB" if f == "detect" else f for f in flags])
```

Uploads then take about 30 seconds for a small sketch, with no buttons.

### USB IDs

- **303A:1001** is the chip's own USB, on every ESP32-S3: your firmware's serial port and the loader.
- **303A:8444** belongs to SemLab's firmware: Espressif assigned it to this product. Don't use it in your own firmware; TinyUSB-based firmware gets its own or its stack's default.

## Giving your board to someone else

- **Still locked:** a factory reset (Settings › About › Factory reset, or `AT+RESTORE`) erases your keys, Wi-Fi networks and settings. The serial number and what is left of the free trial stay with the board for its next owner.
- **Unlocked:** `python -m esptool --chip esp32s3 -p <PORT> erase-region 0 0x1000000` erases everything you wrote.

