#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include <Wire.h>

#define LED_PIN 2
#define ADS_ADDR 0x48

Registrator reg;
ADCPort adc;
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
// Функция сканирования шины I2C
void scan_i2c(TwoWire &bus = Wire) {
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

// using namespace ADS1115;
// ADS1115_ADC adc(I2CAddress::Gnd);

// // Using a custom Wire object
// TwoWire myWire(0);
// ADS1115_ADC adc1(I2CAddress::Gnd, myWire);


void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(9600);
  reg.init();
  reg.time.set_provider(millis);

  //   // Check if the ADC is connected
  // if (!adc.isConnected()) {
  //   Serial.print("Ошибка подключения к АЦП..\n");
  // }
  // Status status = adc.init();

  // if (status != Status::Ok) {
  //   // Print the error
  //   Serial.printf("ADC init error: %u", status);

  //   // Handle the error
  // }
  adc.port_init();
  adc.port_configure();

}

void loop() {
  reg.analog.inface_update_currents({current, current, current});
  reg.analog.inface_update_power_voltage(3.0f);
  // reg.loop();

  static uint32_t last_adc_ms = 0;
    uint32_t now = millis();
    if (now - last_adc_ms >= 5) {
        last_adc_ms = now;

        adc.port_start(ADC_PORT_Channel::ADC_PORT_CHANNEL_4);
        uint16_t val = adc.port_read_values(ADC_PORT_Channel::ADC_PORT_CHANNEL_4);
        // Serial.print("[ADC PORT] CH1 VALUE: "); Serial.print(val);
        // Serial.println(" ");
    }

  blink_heartbeat(500); // моргает раз в 500 мс без задержек
}
