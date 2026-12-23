# ESP32 RFID Disk Player: Build Notes

Nov 1, 2026 · @Someone

## What it does

An ESP32 that plays a song from an SD card when a registered RFID card sits on the reader, and acts as a Bluetooth speaker when no card is there. It worked as a prototype.

- **No registered card:** Bluetooth speaker named "ESP32 Disk Player", reconnecting to the last paired phone.
- **Registered card placed on the reader:** the board restarts into disk mode and plays the MP3 mapped to that card's UID.
- **Card removed:** after about 0.5 s the board restarts back into Bluetooth mode.
- **Unknown cards are ignored.** Their UID is printed once in the Serial Monitor so it can be added to the table in the sketch.
- **Rotary encoder** sets the volume in both modes. The level is saved in flash, and pressing the knob mutes.
- **Mode switching is by restart**, which takes a few seconds. Bluetooth plus the MP3 decoder never run at the same time.
- **Playback quirk:** a disk always starts its song from the beginning, with no resume.

## Parts list

The one hard requirement is an original ESP32 (ESP32-WROOM-32 DevKit), because only it has Classic Bluetooth audio (A2DP).

| Part | Notes |
| --- | --- |
| ESP32 DevKit, original ESP32-WROOM-32 | No PSRAM needed. The S3, C3, C6 and S2 cannot act as a Bluetooth speaker. |
| MAX98357A I2S amplifier board | DAC and class-D amp in one. GAIN pin left at its default. |
| Speaker, 4-8 ohm, 3 W or more | Small speaker; the amp clips before the speaker does. |
| RC522 RFID reader (MFRC522) | 13.56 MHz, **3.3 V only**. |
| RFID cards or fobs, MIFARE type | Each has a fixed unique UID that the sketch maps to a song. |
| microSD module with onboard regulator and level shifter | Powered from 5 V. Card must be FAT32 and 32 GB or smaller. |
| Rotary encoder, bare part (not a module) | Has a push button; uses the ESP32's internal pull-ups. |
| Capacitors | 470 µF across the amp's VIN and GND, and a 470 µF capacitor in parallel with a 100 nF capacitor across the SD module's VCC and GND. |
| 5 V / 2 A USB supply and a short, good cable | A weak supply or cable causes dropouts and resets. |
| Breadboard and jumper wires | Keep the audio and SD wires short. |

## Pinouts

All four modules share one ground. Every pin number below is an ESP32 GPIO number as written in the sketch.

### MAX98357A amplifier (I2S)

| Amp pin | Connects to | Notes |
| --- | --- | --- |
| BCLK | GPIO 26 |  |
| LRC | GPIO 25 |  |
| DIN | GPIO 19 | Not GPIO 22: that pin caused Bluetooth stutter. |
| VIN | 5 V (VIN pin) | With a 470 µF capacitor from VIN to GND, right at the board. |
| GND | GND |  |
| SD, GAIN | Not connected | Left floating: stereo mix and default gain. |

### microSD module (SPI, HSPI bus in code)

| SD pin | Connects to | Notes |
| --- | --- | --- |
| SCK | GPIO 18 |  |
| MISO | GPIO 21 |  |
| MOSI | GPIO 23 |  |
| CS | GPIO 5 |  |
| VCC | 5 V (VIN pin) | With a 470 µF capacitor in parallel with a 100 nF capacitor from VCC to GND, right at the module. This fixed random mount failures. |
| GND | GND |  |

### RC522 RFID reader (SPI, default bus in code)

| RC522 pin | Connects to | Notes |
| --- | --- | --- |
| SCK | GPIO 14 |  |
| MISO | GPIO 32 |  |
| MOSI | GPIO 13 |  |
| SDA  | GPIO 33 |  |
| RST | GPIO 27 |  |
| 3.3V | 3V3 | **Never 5 V.** It damages the module. |
| GND | GND |  |
| IRQ | Not connected |  |

### Rotary encoder (bare part, internal pull-ups)

| Encoder pin | Connects to | Notes |
| --- | --- | --- |
| Middle pin of the 3-pin side (common) | GND |  |
| Outer pin, 3-pin side (A) | GPIO 16 | Swap A and B if turning clockwise lowers the volume. |
| Other outer pin (B) | GPIO 17 |  |
| One button pin | GND | The two button pins are interchangeable. |
| Other button pin | GPIO 4 | Press = mute. |

A bare encoder has no power pin. For cleaner readings, 10 kΩ pull-ups from GPIO 16 and 17 to 3.3 V and 10-100 nF to GND are optional.

### Pins to avoid

GPIO 6-11 (flash), GPIO 12, 0, 2 and 15 (boot strapping), GPIO 34-39 (input only), and GPIO 22 (caused stutter on the audio output).

## Power and capacitors

The whole build runs from one 5 V USB supply. The amp and the SD module take 5 V from the ESP32's VIN pin, and the RC522 takes 3.3 V from the 3V3 pin.

- **Amp: 470 µF** between VIN and GND, placed right at the amp board. It handles the current bursts of the speaker.
- **SD module: 470 µF and 100 nF in parallel** between VCC and GND, placed right at the module. Without them the SD card randomly failed to mount, mostly right after a restart. Adding them fixed it.
- **Polarity:** if using an electrolytic capacitor, be sure that the polarity is correct. (the striped side is negative (GND) and the longer lead is positive).
- **Supply and cable:** use a 2 A supply and a short, good cable. Weak ones cause resets, dropouts and distortion.
- **Heat:** the ESP32 runs warm with Bluetooth, which is normal. The small regulator on the dev board warms up if the 3V3 rail is loaded. The amp can shut itself down thermally at high volume.
- **Loud volume distorted** until the top of the knob was limited in software (see the next section).

## Software setup

### Arduino IDE settings

- Board: **ESP32 Dev Module**.
- Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)**. Without it, Bluetooth sketches fail with "text section exceeds available space".
- Serial Monitor: 115200 baud.

### Libraries

| Library | Version used | Used for | Notes |
| --- | --- | --- | --- |
| arduino-audio-tools (Phil Schatzmann) | 1.2.6 | I2S output, MP3 decoding, volume | The audio engine for both modes. |
| arduino-libhelix | 0.9.4 | MP3 decoder for Audio Tools |  |
| ESP32-A2DP (Phil Schatzmann) | 1.8.11 | Bluetooth speaker |  |
| MFRC522 by GithubCommunity | 1.0.3 | RC522 reader | The classic version, not "MFRC522v2". |
| ESP32Encoder (Kevin Harrington) | 5.0.0 | Rotary encoder | Counts in hardware. Update it if it fails with a pcnt error. |
| SPI, SD, Preferences | Part of the ESP32 core | SD card and saved volume | Built in. |
| ESP32 board package (Espressif) | 3.3.10 | Board support in the Arduino IDE | Installed through the Boards Manager. |

Include `AudioTools.h` first, then `BluetoothA2DPSink.h`. That order worked.

### Settings that mattered

| Setting | Value | Why |
| --- | --- | --- |
| SD card bus | HSPI, pins remapped | The RC522 uses the default SPI bus, so they must not share one. |
| MAX\_GAIN | 0.75 | Full level (1.0) distorted. A capacitor and a 0.75 limit gave the loudest sound without distortion.  |
| Volume curve | level × level × MAX\_GAIN, 20 knob steps | Gentle at low volume. Bluetooth mode passes gain × 127 to `set_volume`. |
| COUNTS\_PER\_STEP | 2 | Encoder counts per knob click. Try 4 or 1 if the feel is off. |
| POLL\_MS | 100 | How often the reader is checked. |
| TIMEOUT\_MS | 500 | Card missing this long means "removed". Started at 300 ms, which caused false removals; settled on 500 ms. |
| readCard() | Two attempts, 2 ms apart | This retry cut false "Disk removed" events while the disk sat still. |
| Boot check | Up to 6 reads, 80 ms apart | A registered card at power-up means disk mode. |

### The card table

The sketch has a table that maps each card's UID to a song name, such as "04A1B2C3" to "001". Put each card on the reader once, read its UID in the Serial Monitor, and add it. Songs are MP3 files in the SD card's root folder. Cards not in the table do nothing.

## Problems hit and what fixed them

| Problem | What fixed it |
| --- | --- |
| Bluetooth audio skipped for a few hundred ms every few seconds | Moving the amp's DIN wire from GPIO 22 to GPIO 19. The exact cause was never found, so I'd avoid that pin. |
| Distorted sound at high volume | Capping the top of the knob with MAX\_GAIN 0.75, plus a 470 µF capacitor at the amp. Raising volume further hit the amp's limit. |
| "SD card mount failed" at random, often right after a restart | Two capacitors across the SD module's VCC and GND. |
| Card on the reader showed "removed" then "inserted" and restarted the song | A longer removal timeout (500 ms) and a second read attempt in `readCard()`. |
| ESP32-audioI2S library: "failed to allocate 720896 bytes", then a crash after "ID3 framesSize: 231633" | Switched to Audio Tools. That library assumes PSRAM, so it is a poor fit for a plain ESP32. Large embedded cover art in an MP3 also crashed it, so strip cover art if using ESP32-audioI2S library or you may run into the errors above. |
| "Sketch too big" / "text section exceeds available space" | Tools > Partition Scheme > Huge APP (3MB No OTA/1MB SPIFFS). |

Two habits that saved time: test each part alone before combining them (sine tone, Bluetooth, SD, RFID, then everything combined), and read the Serial Monitor output for the last message before any crash.

## Build steps

Build it in this order, testing each stage alone before moving on:

1. Flash a blink sketch and see serial output.
2. Play a generated sine tone through the amp.
3. Run the Bluetooth speaker sketch.
4. Play an MP3 from the SD card.
5. Read card UIDs with the RC522.
6. Combine RFID and SD playback.
7. Add the mode switch, then the volume knob.

Fit the capacitors from the start (470 µF at the amp, two at the SD module). Use short wires.

## Spinning disk (dropped, never solved)

The idea was to spin a disc-shaped tag over the reader like a record.

## Possible improvements

- Resume a song from where it stopped, by saving the position when the disk is removed.
- Add WAV support by choosing the decoder from the file extension.
- Avoid the restart delay by keeping Bluetooth connected and only swapping which source drives the amp.
- If playback stutters when the reader is polled, run the audio copying in its own task on the second core.

