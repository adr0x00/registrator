/* 
 * При включенном BLE просадки по 400мВ во время переадчи, +3.3V / GND  
 * 250 mA = 60-70 mV
 * Поправить измерения, эталон это мультиметр, и датчик тока должен давать одинаковые показания.
 * Наблюдения: при токе до 1 А , все корректно измерятеся и 0 и фаза. Перекос появляется из-за скорости
 * осцифровки один ТТ успевает засечт пик а другой нет. Вот вся магия. 
 */
#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include <Wire.h>
#include "i_sens.h"
#include "network/ble/ble.h"
#include "network/ble/ble_protocol.h"

#define LED_PIN 2
#define ADC_RDY_PIN 4
#define JOURNAL_LOG   "JOURNAL LOG: IA: 1.23A, IB: 1.32A, IC: 1.25A: START WORK MODE"

Registrator reg;
CurrentSensor cs;
ADCPort adc;
BLE ble;
BLEProtocol ble_protocol(ble.frame_queue(), ble.outgoing_frame_queue());
BleDeviceState ble_state;
const float current = 3.0f;

/** @brief Отмечает готовность преобразования. Чтение выполняет cs.task().
 * @return Нет возвращаемого значения. */
void IRAM_ATTR conversion_ready_isr()
{
  cs.data_ready = true;
}

// Прежний счётчик ISR:
// ++cs.ready_count;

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
  pinMode(ADC_RDY_PIN, INPUT_PULLUP);
  attachInterrupt(ADC_RDY_PIN, conversion_ready_isr, FALLING);

  // ble.init();
  // ble.create_service();
  // ble.create_characteristics();
  // ble.start_service();
  // ble.start_advertising();
}

void loop()
{
  // reg.analog.inface_update_currents({current, current, current});
  // reg.analog.inface_update_power_voltage(3.0f);
  // reg.loop(); 

  if (cs.task()) {
    const CurrentMeasurement& measurement = cs.measurement();
    if (measurement.channel_valid[3] && measurement.channel_valid[2] &&
        measurement.channel_valid[1]) {
      reg.analog.inface_update_currents({measurement.rms_a[3], measurement.rms_a[2],
                                         measurement.rms_a[1]});
    }
    if (measurement.channel_valid[0]) {
      reg.analog.inface_update_power_voltage(measurement.supply_voltage());
    }
  }
  // ble_protocol.task();
  // ble.task();

  // static uint32_t last_millis_update = 0;
  // const uint32_t now_ms = millis();
  // if (now_ms - last_millis_update >= 1000U) {
  //   last_millis_update = now_ms;
  //   ble.update_millis();
  // }

  // static uint32_t last_ble_state_update = 0;
  // if (now_ms - last_ble_state_update >= 500U) {
  //   last_ble_state_update = now_ms;
  //   const CurrentMeasurement& measurement = cs.measurement();
  //   if (measurement.valid) {
  //     ble_state.adc_channel_4_voltage = measurement.voltage[3];
  //   }
  //   ble.update_state(ble_state);
  // }
}
