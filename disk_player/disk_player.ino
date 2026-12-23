// ESP32 Disk Player: RFID "disks" play MP3s from SD; no disk = Bluetooth speaker
// Libraries: ESP32-A2DP 1.8.11, audio-tools 1.2.6, libhelix 0.9.4,
//            MFRC522 1.0.3, ESP32Encoder 5.0.0
// Board: original ESP32, esp32 board package 3.3.10
// Arduino IDE: Tools > Partition Scheme > Huge APP (3MB No OTA/1MB SPIFFS)
#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
#include "BluetoothA2DPSink.h"
#include <SPI.h>
#include <SD.h>
#include <MFRC522.h>
#include <Preferences.h>
#include <ESP32Encoder.h>

// Amp (I2S)
#define I2S_BCLK 26
#define I2S_LRC  25
#define I2S_DOUT 19

// SD card (HSPI)
#define SD_SCK   18
#define SD_MISO  21
#define SD_MOSI  23
#define SD_CS    5

// RFID reader (default SPI)
#define RFID_SCK  14
#define RFID_MISO 32
#define RFID_MOSI 13
#define RFID_SS   33
#define RFID_RST  27

// Rotary encoder
#define ENC_A  16
#define ENC_B  17
#define ENC_SW 4

const unsigned long POLL_MS    = 100;
const unsigned long TIMEOUT_MS = 500;    // no card this long = disk removed
const bool LOOP_SONG = false;

// Volume: 0..VOL_STEPS knob steps, mapped on a curve, capped at MAX_GAIN
const int   VOL_STEPS = 20;
const float MAX_GAIN  = 0.75;             // 1.0 = full scale (too loud for my amp)
const int   COUNTS_PER_STEP = 2;         // encoder counts per click; try 4 if one click jumps two steps

struct CardMap { const char *uid; const char *song; };
CardMap cards[] = {     // Replace with your own card UIDs and MP3 names.
  {"032C0304", "016"},
  {"8482C701", "025"},
};

// ---- objects ----
SPIClass spiSD(HSPI);
MFRC522 rfid(RFID_SS, RFID_RST);
Preferences prefs;
ESP32Encoder encoder;

AudioInfo info(44100, 2, 16);
I2SStream i2s;
VolumeStream volume(i2s);                         // used in disk mode
MP3DecoderHelix mp3;
EncodedAudioStream decoder(&volume, &mp3);
StreamCopy copier;
File audioFile;
BluetoothA2DPSink a2dp_sink(i2s);                 // used in Bluetooth mode

// ---- state ----
bool diskMode = false;
String currentUid = "";
String lastUnknown = "";
bool playing = false;
int btSeen = 0;
unsigned long lastSeen = 0, lastPoll = 0;

int volStep = 8;
bool muted = false;
bool volDirty = false;
unsigned long lastVolChange = 0;
bool lastSw = HIGH;
unsigned long swTime = 0;

// ---------------- helpers ----------------
const char *songForUid(const String &uid) {
  for (auto &c : cards) if (uid == c.uid) return c.song;
  return nullptr;
}

String findSong(String name) {
  if (!name.startsWith("/")) name = "/" + name;
  if (SD.exists(name)) return name;
  if (SD.exists(name + ".mp3")) return name + ".mp3";
  return "";
}

// Raw read with one retry
bool readCard(String &uid) {
  for (int attempt = 0; attempt < 2; attempt++) {
    uint8_t atqa[2];
    uint8_t atqaSize = sizeof(atqa);
    MFRC522::StatusCode s = rfid.PICC_WakeupA(atqa, &atqaSize);
    if ((s == MFRC522::STATUS_OK || s == MFRC522::STATUS_COLLISION) && rfid.PICC_ReadCardSerial()) {
      uid = "";
      for (uint8_t i = 0; i < rfid.uid.size; i++) {
        if (rfid.uid.uidByte[i] < 0x10) uid += "0";
        uid += String(rfid.uid.uidByte[i], HEX);
      }
      uid.toUpperCase();
      rfid.PICC_HaltA();
      return true;
    }
    delay(2);
  }
  return false;
}

// Only cards in the table count; unknown ones are reported once
bool readMappedCard(String &uid) {
  String u;
  if (!readCard(u)) { lastUnknown = ""; return false; }
  if (!songForUid(u)) {
    if (u != lastUnknown) {
      lastUnknown = u;
      Serial.printf("Unknown card %s (add it to cards[] to give it a song)\n", u.c_str());
    }
    return false;
  }
  uid = u;
  return true;
}

// ---------------- volume ----------------
void applyVolume() {
  float level = muted ? 0.0f : (float)volStep / VOL_STEPS;
  float gain = level * level * MAX_GAIN;
  if (diskMode) volume.setVolume(gain);
  else          a2dp_sink.set_volume((uint8_t)(gain * 127));
}

void saveVolumeNow() {
  prefs.putUChar("vol", volStep);
  volDirty = false;
}

void serviceVolume() {
  long raw = encoder.getCount();
  int steps = raw / COUNTS_PER_STEP;
  if (steps != 0) {
    encoder.setCount(raw - steps * COUNTS_PER_STEP);
    volStep = constrain(volStep + steps, 0, VOL_STEPS);
    muted = false;
    applyVolume();
    Serial.printf("Volume step: %d/%d\n", volStep, VOL_STEPS);
    volDirty = true;
    lastVolChange = millis();
  }

  bool sw = digitalRead(ENC_SW);
  if (sw == LOW && lastSw == HIGH && millis() - swTime > 200) {
    muted = !muted;
    applyVolume();
    Serial.println(muted ? "Muted" : "Unmuted");
    swTime = millis();
  }
  lastSw = sw;

  if (volDirty && millis() - lastVolChange > 1000) saveVolumeNow();   // save once the knob rests
}

// ---------------- disk mode ----------------
void stopDisk() {
  if (!playing) return;
  copier.end();
  decoder.end();
  audioFile.close();
  playing = false;
  Serial.println("Stopped");
}

void playDisk(const String &uid) {
  const char *name = songForUid(uid);
  if (!name) return;
  String path = findSong(name);
  if (path == "") {
    Serial.printf("Song file for '%s' not found on the SD card\n", name);
    return;
  }
  audioFile = SD.open(path.c_str());
  if (!audioFile) { Serial.println("Could not open file"); return; }
  Serial.printf("Playing %s\n", path.c_str());
  decoder.begin();
  copier.begin(decoder, audioFile);
  playing = true;
}

void restartNow(const char *why) {
  Serial.println(why);
  if (volDirty) saveVolumeNow();
  delay(100);
  ESP.restart();
}

void pollDisk() {
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  String uid;
  if (readMappedCard(uid)) {
    lastSeen = millis();
    if (uid != currentUid) {                    // first card, or swapped
      if (currentUid != "") stopDisk();
      currentUid = uid;
      Serial.printf("Disk inserted: %s\n", uid.c_str());
      playDisk(uid);
    }
  } else if (millis() - lastSeen > TIMEOUT_MS) {
    Serial.printf("Disk removed: %s\n", currentUid.c_str());
    stopDisk();
    restartNow("Switching to Bluetooth mode...");
  }
}

// ---------------- Bluetooth mode ----------------
void pollBluetoothMode() {
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  String uid;
  if (readMappedCard(uid)) {
    if (++btSeen >= 2) {                        // two reads in a row = a real disk
      Serial.printf("Disk detected: %s\n", uid.c_str());
      restartNow("Switching to disk mode...");
    }
  } else {
    btSeen = 0;
  }
}

// ---------------- setup / loop ----------------
void setup() {
  Serial.begin(115200);

  prefs.begin("player", false);
  volStep = prefs.getUChar("vol", 8);

  ESP32Encoder::useInternalWeakPullResistors = puType::up;
  encoder.attachHalfQuad(ENC_A, ENC_B);
  encoder.setFilter(1023);                      // hardware debounce
  encoder.setCount(0);
  pinMode(ENC_SW, INPUT_PULLUP);

  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
  rfid.PCD_Init();

  // Boot check: a known card on the reader means disk mode
  for (int i = 0; i < 6 && !diskMode; i++) {
    String uid;
    if (readMappedCard(uid)) {
      diskMode = true;
      currentUid = uid;
      lastSeen = millis();
    } else {
      delay(80);
    }
  }
  Serial.println(diskMode ? "Mode: DISK" : "Mode: BLUETOOTH");

  auto cfg = i2s.defaultConfig(TX_MODE);
  cfg.pin_bck  = I2S_BCLK;
  cfg.pin_ws   = I2S_LRC;
  cfg.pin_data = I2S_DOUT;

  if (diskMode) {
    spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    if (!SD.begin(SD_CS, spiSD)) {
      Serial.println("SD mount failed");
      while (true) delay(1000);
    }
    cfg.copyFrom(info);
    i2s.begin(cfg);
    auto vcfg = volume.defaultConfig();
    vcfg.copyFrom(info);
    volume.begin(vcfg);
    applyVolume();
    playDisk(currentUid);                       // the card that triggered disk mode
  } else {
    i2s.begin(cfg);
    a2dp_sink.set_auto_reconnect(true);
    a2dp_sink.start("ESP32 Disk Player");
    applyVolume();
  }
}

void loop() {
  serviceVolume();

  if (diskMode) {
    if (playing && !copier.copy()) {
      Serial.println("Song finished");
      stopDisk();
      if (LOOP_SONG) playDisk(currentUid);
    }
    pollDisk();
  } else {
    pollBluetoothMode();
  }
}