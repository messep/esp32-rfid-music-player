// Test: RFID card ("disk") plays a song from the SD card
// Libraries: ESP32-audioI2S 3.0.12, MFRC522
// Note: if an MP3 crashes the ESP32, remove its embedded cover art

#include <SPI.h>
#include <SD.h>
#include <FS.h>
#include <MFRC522.h>
#include "Audio.h"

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

const unsigned long POLL_MS    = 100;   // how often to check for a card
const unsigned long TIMEOUT_MS = 300;   // no card seen this long = disk removed (raise to 500 if you see false "Disk removed" messages)
const bool LOOP_SONG = false;           // true = restart the song when it ends while the disk is still there

// UID -> song name on the SD card (extension optional). Fill in your cards.
struct CardMap { const char *uid; const char *song; };
CardMap cards[] = {
  {"032C0304", "016"},
  {"8482C701", "025"},
};

SPIClass spiSD(HSPI);
MFRC522 rfid(RFID_SS, RFID_RST);
Audio audio;

String currentUid = "";
bool playing = false;
int volume = 13;                        // 0..21
unsigned long lastSeen = 0, lastPoll = 0;
String serialLine = "";

const char *songForUid(const String &uid) {
  for (auto &c : cards) if (uid == c.uid) return c.song;
  return nullptr;
}

// Try the name as given, then with common extensions
String findSong(String name) {
  if (!name.startsWith("/")) name = "/" + name;
  if (SD.exists(name)) return name;
  const char *exts[] = {".mp3", ".wav", ".flac", ".aac", ".m4a"};
  for (auto e : exts) {
    String p = name + e;
    if (SD.exists(p)) return p;
  }
  return "";
}

// Returns true if a card is present; fills uid with its hex string
bool readCard(String &uid) {
  uint8_t atqa[2];
  uint8_t atqaSize = sizeof(atqa);
  MFRC522::StatusCode s = rfid.PICC_WakeupA(atqa, &atqaSize);  // works for new AND halted cards
  if (s != MFRC522::STATUS_OK && s != MFRC522::STATUS_COLLISION) return false;
  if (!rfid.PICC_ReadCardSerial()) return false;

  uid = "";
  for (uint8_t i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  rfid.PICC_HaltA();
  return true;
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
  Serial.printf("Playing %s\n", path.c_str());
  playing = audio.connecttoFS(SD, path.c_str());
}

void stopDisk() {
  if (playing) {
    audio.stopSong();
    playing = false;
    Serial.println("Stopped");
  }
}

void pollRfid() {
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  String uid;
  if (readCard(uid)) {
    lastSeen = millis();
    if (uid != currentUid) {          // new disk, or disk swapped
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

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { serialLine += c; continue; }
    serialLine.trim();
    if (serialLine.startsWith("vol ")) {
      volume = constrain(serialLine.substring(4).toInt(), 0, 21);
      audio.setVolume(volume);
      Serial.printf("Volume: %d\n", volume);
    }
    serialLine = "";
  }
}

void setup() {
  Serial.begin(115200);

  spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, spiSD)) {
    Serial.println("SD mount failed");
    while (true) delay(1000);
  }

  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
  rfid.PCD_Init();
  rfid.PCD_DumpVersionToSerial();

  audio.setBufsize(40 * 1024, 0);
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(volume);

  Serial.println("Ready. Place a disk on the reader. (type 'vol 0-21' to change volume)");
}

void loop() {
  audio.loop();                       // must run as often as possible, never block
  pollRfid();
  handleSerial();

  if (playing && !audio.isRunning()) {   // song ended by itself
    playing = false;
    Serial.println("Song finished");
    if (LOOP_SONG && currentUid != "") playDisk(currentUid);
  }
}