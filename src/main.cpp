#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include <Wire.h>
#include "i_sens.h"
#include "network/ble/ble.h"
#include "network/ble/ble_protocol.h"

#define LED_PIN 2
#define ALRD_IT_PIN 4   // D4
#define JOURNAL_LOG   "JOURNAL LOG: IA: 1.23A, IB: 1.32A, IC: 1.25A: START WORK MODE"

Registrator reg;
CurrentSensor cs;
ADCPort adc;
BLE ble;
BLEProtocol ble_protocol(ble.frame_queue(), ble.outgoing_frame_queue());
BleDeviceState ble_state;
const float current = 3.0f;

void IRAM_ATTR conversionReadyISR()
{
  cs.data_ready = true;
}

// Функция сканирования шины I2C
void scan_i2c(TwoWire &bus = Wire)
{
  Serial.println("Сканирование I2C...");
  uint8_t found = 0;

  for (uint8_t addr = 1; addr < 127; addr++) {
    bus.beginTransmission(addr);
    uint8_t error = bus.endTransmission();

    if (error == 0) {
      Serial.print("Найдено устройство по адресу: 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
      found++;
    } else if (error == 4) {
      Serial.print("Неизвестная ошибка по адресу: 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
    }
  }

  if (found == 0) {
    Serial.println("I2C устройства не найдены.");
  } else {
    Serial.printf("Всего найдено устройств: %d\n", found);
  }
}

void setup()
{
  Serial.begin(9600);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  reg.init();
  reg.time.set_provider(millis);

  adc.port_init();
  adc.port_configure();

  pinMode(ALRD_IT_PIN, INPUT_PULLUP);
  attachInterrupt(ALRD_IT_PIN, conversionReadyISR, FALLING);

  ble.init();
  ble.create_service();
  ble.create_characteristics();
  ble.start_service();
  ble.start_advertising();
}

void loop()
{
  // reg.analog.inface_update_currents({current, current, current});
  // reg.analog.inface_update_power_voltage(3.0f);
  // // reg.loop();

  cs.task();
  ble_protocol.task();
  ble.task();

  static uint32_t last_millis_update = 0;
  const uint32_t now_ms = millis();
  if (now_ms - last_millis_update >= 1000U) {
    last_millis_update = now_ms;
    ble.update_millis();
  }

  static uint32_t last_ble_state_update = 0;
  if (now_ms - last_ble_state_update >= 10U) {
    last_ble_state_update = now_ms;
    const CurrentMeasurement& measurement = cs.measurement();
    if (measurement.valid) {
      ble_state.adc_channel_1_voltage = measurement.channel_1_voltage;
      ble_state.adc_channel_2_voltage = measurement.channel_2_voltage;
      ble_state.adc_channel_3_voltage = measurement.channel_3_voltage;
      ble_state.adc_channel_4_voltage = measurement.channel_4_voltage;
      ble_state.supply_voltage = measurement.channel_1_voltage;
    }
    ble.update_state(ble_state);
  }
}

