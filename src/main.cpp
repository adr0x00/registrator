#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include <Wire.h>
#include "i_sens.h"
#include <NimBLEDevice.h>

#define  LED_PIN        2
#define  ALRD_IT_PIN    4   // D4 
#define  DEVICE_NAME    "REGISTRATOR"
#define  BLE_SERIAL     1
#define  BLE_SERVICE_UUID "395f1c6e-4019-4554-892a-3c3aff338e1c"
#define  BLE_MILLIS_CHARACTERISTIC_UUID "c9fd2927-0039-4d2f-a724-f568cd83c4fa"

Registrator reg;
CurrentSensor cs;
ADCPort adc;
NimBLEServer* bleServer = nullptr;
NimBLEService* bleService = nullptr;
NimBLECharacteristic* millisCharacteristic = nullptr;
const float current = 3.0f;    

void IRAM_ATTR conversionReadyISR()
{
  cs.data_ready = true;
}

class BleServerCallbacks final : public NimBLEServerCallbacks {
public:
void onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) override {
  digitalWrite(LED_PIN, HIGH);
  Serial.printf("[BLE] Connected: %s\n", connInfo.getAddress().toString().c_str());
}

void onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) override {
  digitalWrite(LED_PIN, LOW);
  Serial.printf("[BLE] Disconnected, reason=0x%02X (%d)\n", reason, reason);
  server->startAdvertising();
}
};  

/**
 * @brief Инициализирует BLE-стек и создает GATT-сервер регистратора.
 *
 * Настройка рекламы и создание характеристик выполняются отдельными этапами.
 */
void ble_init() 
{
  #if BLE_SERIAL
    Serial.println("[BLE] Initializing...");
  #endif

  NimBLEDevice::init(DEVICE_NAME);
  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(new BleServerCallbacks());

  #if BLE_SERIAL
    Serial.println("[BLE] Initialized.");
  #endif
}

/**
 * @brief Создает основной GATT-сервис регистратора.
 *
 * Характеристики и запуск сервиса будут добавлены отдельными этапами.
 */
void ble_create_service()
{
  if (bleServer == nullptr) 
  {
    #if BLE_SERIAL
        Serial.println("[BLE] Service creation failed: server is not initialized.");
    #endif
    return;
  }

  bleService = bleServer->createService(BLE_SERVICE_UUID);

  #if BLE_SERIAL
    if (bleService != nullptr) {
      Serial.println("[BLE] GATT service created.");
    } else {
      Serial.println("[BLE] Service creation failed.");
    }
  #endif
}

/**
 * @brief Создает GATT-характеристики сервиса регистратора.
 *
 * На текущем этапе создается тестовая характеристика текущего времени
 * с доступом на чтение и поддержкой уведомлений.
 */
void ble_create_characteristics()
{
  if (bleService == nullptr) {
  #if BLE_SERIAL
      Serial.println("[BLE] Characteristic creation failed: service is not initialized.");
  #endif
    return;
  }

  millisCharacteristic = bleService->createCharacteristic(
      BLE_MILLIS_CHARACTERISTIC_UUID,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

  NimBLEDescriptor* description = millisCharacteristic->createDescriptor(
      "2901", NIMBLE_PROPERTY::READ, 64);
  description->setValue("Device uptime in milliseconds");

  #if BLE_SERIAL
    if (millisCharacteristic != nullptr) {
      Serial.println("[BLE] GATT characteristics created.");
    } else {
      Serial.println("[BLE] Characteristic creation failed.");
    }
  #endif
}

/**
 * @brief Запускает созданный GATT-сервис регистратора.
 */
void ble_start_service()
{
  if (bleServer == nullptr || bleService == nullptr) {
#if BLE_SERIAL
    Serial.println("[BLE] Service start failed: BLE objects are not initialized.");
#endif
    return;
  }

  bleServer->start();

#if BLE_SERIAL
  Serial.println("[BLE] GATT service started.");
#endif
}

/**
 * @brief Запускает рекламу BLE-устройства.
 */
void ble_start_advertising()
{
  if (bleServer == nullptr || bleService == nullptr || millisCharacteristic == nullptr) 
  {
  #if BLE_SERIAL
      Serial.println("[BLE] Advertising start failed: BLE objects are not initialized.");
  #endif
    return;
  }

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->setName(DEVICE_NAME);
  advertising->addServiceUUID(BLE_SERVICE_UUID);
  advertising->enableScanResponse(true);

  if (advertising->start()) {
  #if BLE_SERIAL
      Serial.println("[BLE] Advertising started.");
  #endif
  } else {
  #if BLE_SERIAL
      Serial.println("[BLE] Advertising start failed.");
  #endif
  }
}

/**
 * @brief Обновляет характеристику времени и отправляет её по уведомлению.
 */
void ble_update_millis()
{
  if (millisCharacteristic == nullptr) {
    return;
  }

  const uint32_t now_ms = millis();
  millisCharacteristic->setValue(now_ms);

  if (bleServer != nullptr && bleServer->getConnectedCount() > 0) {
    millisCharacteristic->notify();
  }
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

  ble_init();
  ble_create_service();
  ble_create_characteristics();
  ble_start_service();
  ble_start_advertising();
}

void loop() {
  
  // reg.analog.inface_update_currents({current, current, current});
  // reg.analog.inface_update_power_voltage(3.0f);
  // // reg.loop();

  // static uint32_t last_power_ms = 0;
  // static bool power_reading = false;

  // if (power_reading) {
  //   if (cs.data_ready) {
  //     cs.data_ready = false;
  //     Serial.printf("[Power] AIN0: %.3f V\n",
  //                   static_cast<double>(adc.port_read_voltage(ADC_PORT_Channel::ADC_PORT_CHANNEL_1)));
  //     power_reading = false;
  //   }
  // } else {
  //   cs.task();
  //   if (millis() - last_power_ms >= 1000 && !cs.start_conv && !cs.data_ready) {
  //     last_power_ms = millis();
  //     power_reading = adc.port_start(ADC_PORT_Channel::ADC_PORT_CHANNEL_1)
  //                     == ADC_PORT_Status::ADC_PORT_OK;
  //   }
  // }

  static uint32_t last_millis_update = 0;
  const uint32_t now_ms = millis();
  if (now_ms - last_millis_update >= 1000U) {
    last_millis_update = now_ms;
    ble_update_millis();
  }
}
