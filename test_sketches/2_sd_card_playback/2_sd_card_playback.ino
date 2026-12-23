// Test: play a song from the SD card by typing its name in the Serial Monitor
// Serial Monitor: 115200 baud, line ending set to "Newline"
// Libraries: ESP32-audioI2S 3.0.12
// Note: if an MP3 crashes the ESP32, remove its embedded cover art

#include "Arduino.h"
#include "SD.h"
#include "FS.h"
#include "SPI.h"
#include "Audio.h"

// Amp (I2S)
#define I2S_BCLK 26
#define I2S_LRC  25
#define I2S_DOUT 19

// SD card (VSPI, MISO remapped to 21)
#define SD_SCK   18
#define SD_MISO  21
#define SD_MOSI  23
#define SD_CS    5

SPIClass spiSD(VSPI);
Audio audio;

String inputLine = "";
int volume = 10;                      // 0..21

// Try the name as typed, then with common extensions added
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

void listSongs() {
  File root = SD.open("/");
  if (!root) { Serial.println("Cannot open SD root"); return; }
  File f = root.openNextFile();
  while (f) {
    if (!f.isDirectory()) Serial.println(f.name());
    f = root.openNextFile();
  }
  root.close();
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "list") {
    listSongs();
  } else if (cmd == "stop") {
    audio.stopSong();
    Serial.println("Stopped");
  } else if (cmd == "pause") {
    audio.pauseResume();
    Serial.println("Pause/resume toggled");
  } else if (cmd.startsWith("vol ")) {
    volume = constrain(cmd.substring(4).toInt(), 0, 21);
    audio.setVolume(volume);
    Serial.printf("Volume: %d\n", volume);
  } else {
    String path = findSong(cmd);
    if (path == "") {
      Serial.println("Song not found. Type 'list' to see files.");
    } else {
      Serial.printf("Playing %s\n", path.c_str());
      audio.connecttoFS(SD, path.c_str());
    }
  }
}

void setup() {
  Serial.begin(115200);

  spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, spiSD)) {
    Serial.println("SD mount failed");
    while (true) delay(1000);
  }
  Serial.println("SD OK");

  audio.setBufsize(40 * 1024, 0);   // 40 KB in internal RAM, 0 = no PSRAM buffer
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(volume);

  Serial.println("Commands: <song name> | list | stop | pause | vol 0-21");
  listSongs();
}

void loop() {
  audio.loop();                       // must run as often as possible, never block

  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      handleCommand(inputLine);
      inputLine = "";
    } else {
      inputLine += c;
    }
  }
}
