#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include <Wire.h>
#include "i_sens.h"
#include <NimBLEDevice.h>

#define  LED_PIN        2
#define  ALRD_IT_PIN    4   // D4 
#define  DEVICE_NAME    "REGISTRATOR"

Registrator reg;
CurrentSensor cs;
ADCPort adc;
const float current = 3.0f;    

void IRAM_ATTR conversionReadyISR()
{
  cs.data_ready = true;
}

class BleServerCallbacks final : public NimBLEServerCallbacks {
public:
  void onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) override {
    digitalWrite(LED_PIN, HIGH);
    Serial.println("[BLE] Client connected.");
  }

  void onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) override {
    digitalWrite(LED_PIN, LOW);
    Serial.println("[BLE] Client disconnected.");
    server->startAdvertising();
  }
};  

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

void setup() {
  
  Serial.begin(9600);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  reg.init();
  reg.time.set_provider(millis);

  adc.port_init();
  adc.port_configure();

  pinMode(ALRD_IT_PIN, INPUT_PULLUP);
  attachInterrupt(ALRD_IT_PIN, conversionReadyISR, FALLING);  

  Serial.println("Start BLE Device..");
  
  NimBLEDevice::init(DEVICE_NAME); 
  NimBLEServer *pServer = NimBLEDevice::createServer();

  pServer->setCallbacks(new BleServerCallbacks()); 
  NimBLEAdvertising *pAdvertising = NimBLEDevice::getAdvertising();

  pAdvertising->setName(DEVICE_NAME);
  pAdvertising->start();
}

void loop() {
  
  reg.analog.inface_update_currents({current, current, current});
  reg.analog.inface_update_power_voltage(3.0f);
  // reg.loop();

  static uint32_t last_power_ms = 0;
  static bool power_reading = false;

  if (power_reading) {
    if (cs.data_ready) {
      cs.data_ready = false;
      Serial.printf("[Power] AIN0: %.3f V\n",
                    static_cast<double>(adc.port_read_voltage(ADC_PORT_Channel::ADC_PORT_CHANNEL_1)));
      power_reading = false;
    }
  } else {
    cs.task();
    if (millis() - last_power_ms >= 1000 && !cs.start_conv && !cs.data_ready) {
      last_power_ms = millis();
      power_reading = adc.port_start(ADC_PORT_Channel::ADC_PORT_CHANNEL_1)
                      == ADC_PORT_Status::ADC_PORT_OK;
    }
  }
}
