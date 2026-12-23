# ESP32 RFID MP3 Player (Disk Player)

An ESP32 that plays a song from an SD card when you place a registered RFID card on the reader, and works as a Bluetooth speaker when there is no card. Each "disk" is just an RFID card or tag.

This is a working prototype. The original idea included a spinning disk, which was dropped.

## Features

- **Disk mode:** plays the MP3 linked to the card's ID
- **Bluetooth mode:** speaker named "ESP32 Disk Player", reconnects to the last phone
- **Rotary encoder:** turn for volume, press to mute. The volume is saved.
- Unknown cards don't play anything, and their ID is printed in the Serial Monitor

Switching modes restarts the board, which takes a few seconds. A song always starts from the beginning.

## Parts

| Part | Notes |
|---|---|
| ESP32 DevKit (ESP32-WROOM-32) | Must be the original ESP32. S2, S3, C3 and C6 don't support Bluetooth audio. |
| MAX98357A I2S amplifier | GAIN pin left unconnected |
| Speaker, 4-8 ohm, 3 W or more | |
| RC522 RFID reader | **3.3 V only** |
| MIFARE cards or fobs | |
| microSD module (with regulator and level shifter) | Card must be FAT32, 32 GB or smaller |
| Rotary encoder with push button | Bare part, not a module |
| 2 x 470 µF and 1 x 100 nF capacitors | See wiring |
| 5 V / 2 A USB supply | |

## Wiring

![Wiring diagram](wiring-diagram-labelled.png)

All modules share one ground.

| Module | Pin | ESP32 |
|---|---|---|
| Amplifier | BCLK | GPIO 26 |
| | LRC | GPIO 25 |
| | DIN | GPIO 19 |
| | VIN | VIN (5 V) |
| SD module | SCK | GPIO 18 |
| | MISO | GPIO 21 |
| | MOSI | GPIO 23 |
| | CS | GPIO 5 |
| | VCC | VIN (5 V) |
| RC522 | SCK | GPIO 14 |
| | MISO | GPIO 32 |
| | MOSI | GPIO 13 |
| | SDA | GPIO 33 |
| | RST | GPIO 27 |
| | 3.3V | 3V3 |
| Encoder | A | GPIO 16 |
| | B | GPIO 17 |
| | Common | GND |
| | Button | GPIO 4 and GND |

On some boards, GPIO 16 and 17 are labelled RX2 and TX2.

**Capacitors**
- 470 µF between the amplifier's VIN and GND
- 470 µF and 100 nF in parallel between the SD module's VCC and GND

Place them close to the modules.

## Sketches

| Folder | What it does |
|---|---|
| `disk_player` | **The finished player** |
| `test_sketches/1_bluetooth_speaker` | Tests Bluetooth and the amplifier |
| `test_sketches/2_sd_card_playback` | Plays a song typed in the Serial Monitor |
| `test_sketches/3_rfid_sd_playback_audioi2s` | RFID and SD playback using ESP32-audioI2S |
| `test_sketches/4_rfid_sd_playback_audiotools` | RFID and SD playback using Audio Tools |

The test sketches are earlier versions. Some use a 300 ms card removal timeout, which caused false "Disk removed" messages for me. The final sketch uses 500 ms.

## Setup

**Arduino IDE**
- Board package: esp32 by Espressif 3.3.10
- Board: ESP32 Dev Module
- Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)**
- Baud Rate: 115200 

**Libraries for the final sketch**

| Library | Version |
|---|---|
| arduino-audio-tools | 1.2.6 |
| arduino-libhelix | 0.9.4 |
| ESP32-A2DP | 1.8.11 |
| MFRC522 (not MFRC522v2) | 1.0.3 |
| ESP32Encoder | 5.0.0 |

Sketches 2 and 3 also need ESP32-audioI2S 3.0.12.

**Songs and cards**
1. Copy your MP3 files to the root folder of the SD card.
2. Upload the sketch and open the Serial Monitor.
3. Place a card on the reader and note the ID it prints.
4. Add the ID and song name (without `.mp3`) to `cards[]`, then upload again.

## Troubleshooting

| Problem | What worked for me |
|---|---|
| Bluetooth audio stutters | Moved amp DIN from GPIO 22 to GPIO 19 |
| Distortion at high volume | Limited `MAX_GAIN` to 0.75 and added the amp capacitor |
| "SD mount failed" at random | Added the capacitors at the SD module |
| False "Disk removed" messages | 500 ms timeout and a second read attempt |
| "Sketch too big" | Selected the Huge APP partition scheme |
| Crash on some MP3s (ESP32-audioI2S) | Removed the embedded cover art |

## Build notes

Problems, fixes and ideas for improvements: [docs/build-notes.md](docs/build-notes.md)