// Test: Bluetooth speaker (phone -> ESP32 -> I2S amp)
// Libraries: ESP32-A2DP 1.8.11, audio-tools 1.2.6
// Board: original ESP32 only (needs Classic Bluetooth)
// Note: amp DIN is on GPIO 19; GPIO 22 caused audio stutter in my build

#include "AudioTools.h"
#include "BluetoothA2DPSink.h"

I2SStream i2s;
BluetoothA2DPSink a2dp_sink(i2s);

void setup() {
  Serial.begin(115200);

  auto cfg = i2s.defaultConfig();
  cfg.pin_bck  = 26;
  cfg.pin_ws   = 25;
  cfg.pin_data = 19;
  cfg.buffer_size = 64;   // DMA buffer length
  cfg.buffer_count = 8;   // number of DMA buffers

  i2s.begin(cfg);

  a2dp_sink.set_auto_reconnect(true);   // reconnect to the last phone after a reboot
  a2dp_sink.start("ESP32 Disk Player"); // name shown in the phone's Bluetooth list
}

void loop() {
 // delay(1000);                          // the Bluetooth stack runs in its own tasks
}