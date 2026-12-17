#include <Arduino.h>
#include "app.h"
#define LED_PIN 2

Registrator reg;
const float current = 3.0f;    

// Минимальный неблокирующий блинк на millis()
void blink_heartbeat(uint32_t interval_ms = 500) {
  static uint32_t last_ms = 0;
  uint32_t now = millis();
  if (now - last_ms >= interval_ms) {
    last_ms = now;
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
  }
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(9600);
  reg.init();
  reg.time.set_provider(millis);
}

void loop() {
  reg.analog.inface_update_currents({current, current, current});
  reg.analog.inface_update_power_voltage(3.0f);
  reg.loop();

  blink_heartbeat(500); // моргает раз в 500 мс без задержек
}
