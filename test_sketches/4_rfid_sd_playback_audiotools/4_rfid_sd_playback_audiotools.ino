// Test: RFID card ("disk") plays an MP3 from the SD card
// Libraries: audio-tools 1.2.6, libhelix 0.9.4, MFRC522 1.0.3

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"   
#include <SPI.h>
#include <SD.h>
#include <MFRC522.h>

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
const float VOLUME = 0.6;   // 0.0 (silent) to 1.0 (full)
const unsigned long POLL_MS    = 100;
const unsigned long TIMEOUT_MS = 300;
const bool LOOP_SONG = false;

struct CardMap { const char *uid; const char *song; };
CardMap cards[] = {       // Replace with your own card UIDs and MP3 names
  {"032C0304", "016"},
  {"8482C701", "025"},
};

SPIClass spiSD(HSPI);
MFRC522 rfid(RFID_SS, RFID_RST);


AudioInfo info(44100, 2, 16);
I2SStream i2s;
VolumeStream volume(i2s);                        
MP3DecoderHelix mp3;
EncodedAudioStream decoder(&volume, &mp3);       
StreamCopy copier;
File audioFile;

String currentUid = "";
bool playing = false;
unsigned long lastSeen = 0, lastPoll = 0;

const char *songForUid(const String &uid) {
  for (auto &c : cards) if (uid == c.uid) return c.song;
  return nullptr;
}

String findSong(String name) {                 // MP3 only in this version
  if (!name.startsWith("/")) name = "/" + name;
  if (SD.exists(name)) return name;
  if (SD.exists(name + ".mp3")) return name + ".mp3";
  return "";
}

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
  if (!name) {
    Serial.printf("Unknown card %s (add it to cards[] to give it a song)\n", uid.c_str());
    return;
  }
  String path = findSong(name);
  if (path == "") {
    Serial.printf("Song file for '%s' not found on the SD card\n", name);
    return;
  }
  audioFile = SD.open(path.c_str());
  if (!audioFile) {
    Serial.println("Could not open file");
    return;
  }
  Serial.printf("Playing %s\n", path.c_str());
  decoder.begin();
  copier.begin(decoder, audioFile);
  playing = true;
}

void pollRfid() {
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  String uid;
  if (readCard(uid)) {
    lastSeen = millis();
    if (uid != currentUid) {
      if (currentUid != "") stopDisk();
      currentUid = uid;
      Serial.printf("Disk inserted: %s\n", uid.c_str());
      playDisk(uid);
    }
  } else if (currentUid != "" && millis() - lastSeen > TIMEOUT_MS) {
    Serial.printf("Disk removed: %s\n", currentUid.c_str());
    currentUid = "";
    stopDisk();
  }
}

void setup() {
  Serial.begin(115200);
  // AudioToolsLogger.begin(Serial, AudioToolsLogLevel::Warning);  // uncomment to see library messages

  spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, spiSD)) {
    Serial.println("SD mount failed");
    while (true) delay(1000);
  }

  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
  rfid.PCD_Init();
  rfid.PCD_DumpVersionToSerial();

  auto cfg = i2s.defaultConfig(TX_MODE);       
  cfg.copyFrom(info);
  cfg.pin_bck  = I2S_BCLK;
  cfg.pin_ws   = I2S_LRC;
  cfg.pin_data = I2S_DOUT;
  // cfg.buffer_count = 8; 
  // cfg.buffer_size = 1024;
  i2s.begin(cfg);                              // the decoder re-sets the sample rate per song
  
  auto vcfg = volume.defaultConfig();            
  vcfg.copyFrom(info);
  volume.begin(vcfg);
  volume.setVolume(VOLUME);

  Serial.println("Ready. Place a disk on the reader.");
}

void loop() {
  if (playing && !copier.copy()) {             //copy() returns 0 at end of file
    Serial.println("Song finished");
    stopDisk();
    if (LOOP_SONG && currentUid != "") playDisk(currentUid);
  }
  pollRfid();
}