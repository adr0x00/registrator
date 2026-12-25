/* 
 * При включенном BLE просадки по 400мВ во время переадчи, +3.3V / GND  
 * 250 mA = 60-70 mV
 * Что если платы будут проектирвоаться с учетом того что ии будет писать точки
 * типа тестовые поинты только для ии, протокол, аналоговый и тд.
 * 
 * Плохой стабилизатор у ESP32. Входные 3.8 он превращает в 2.8 В
 * или устройства слишком много хотят.
 * 
 * Шотки + AMS1117 не дает работать от АКБ. ESP32 при рекламе дико потребялет 
 * ток 300-500 мА, что дает пульсации по 200-300мВ и 50рмс. Это не есть хорошо. 
 * При разводке платы запариться по поводу пульсаций в цифровой и аналоговой части.
 * 
 * 3,1V BLE еще работает. 2,9V BLE еще работает. 2,7V также работает.~ 2,8v BLE появлется.
 * Это если передавать напрямую к BLE. Пульсации в ВЧ тракте их нужно убрать.
 * 
 * Испытания 100 mA - 1,5 A 
 * Потребление платы 110 - 150мА. BLE кратковременно 8мс до 400 мА.
 * Чтобы схема с 1 литий ионным акумуом работала, нужно учитывать падение напряжения.
 * LDO. AMS1117 дешевый но он треубет большого соотонеия что не хватает для BLE.
 * 
 * BLE добавляет пульсации по питанию из-за чего погрешность вырастает, до 1.4 mV rms.
 * Это критично, и создаст расхождение в измерениях.
 * 
 * Ограничение тока 200mA не рабоатет, душит. 
 * Ограничение тока 300mA не рабоатет, душит. 
 * Ограничение тока 400mA не рабоатет, душит.
 * 
 * Нужна возмомжность изменения технологической паузы
 * чтобы не 5с а 5 минут например. Эти параметры также надо обновлять
 * через характеристику.
 * 
 */

 /*
  * [ ] Добавить нормальные логи для модулей. ESP LOG с уровнями.
  * [ ] Испытать регистратор в диапазоне 100 - 1,5A.
  * [ ] 100 mA
  * [ ] 200 mA
  * [ ] 300 mA
  * [ ] 400 mA
  * 
  * Шум. 5mV pp 300uV RMS по питанию. Усреднение 4х
  * Сигнал(шум смещения) 2,5-3mV pp , 200-300uV Усреднение 4х
  * На время измерения BLE выключен.
  * 1mV RMS 20-25mV pp без усреднения
  * 
  * Формат измерений,Осцил mV rms, ESP mV rms, I rms мультиметр, I rms ESP 
  * 5.4 mV, 5.4mV, 205mA, 300mA 
  * 7.9 mV, 7.6mV, 306mA, 500mA
  * 10mV, 10mV, 400мА, 600мА
  * 13.2 mV , 13.1 mV , 500мА, 913мА
  * 16.4 mV, 15.9 mV, 669mA, 1159 mA
  * 17.8 mV, 17.2 mV, 720 mA, 1253 mA
  * 19.8 mV, 19.2 mV, 804 mA, 1408 mA
  * 22.1 mV, 21.4 mV, 900 mA, 1587 mA
  * 24.6 mV, 24.1 mV, 1000 mA, 1803 mA
  * 27 mV,   26.3 mV, 1100 mA, 1988 mA 
  * 38 mV,   37,6 mV, 1585 mA, 2943mA
  * 
  * Дальше выборка по 3 витка на одну, конечно же здесь куча порешности. Чисто показания ESP32
  * 12.3 mV, 1102.81 mA
  * 12.3 mV, 1102.77 mA
  * 12.2 mV, 1096.18 mA
  * 12.2 mV, 1093.78 mA
  * 12.2 mV, 1097.69 mA
  * 12.2 mV, 1099.78 mA
  * 12.3 mV, 1104.73 mA
  * 12.2 mV, 1096.85 mA
  * 12.2 mV, 1097.54 mA
  * 12.2 mV, 1096.83 mA
  * 12.2 mV, 1096.36 mA
  * 12.1 mV, 1088.20 mA
  * 12.2 mV, 1097.82 mA
  * 12.2 mV, 1096.25 mA
  * 14.8 mV, 1328.01 mA
  * 16.8 mV, 1511.70 mA
  * 16.3 mV, 1467.44 mA
  * 16.4 mV, 1474.81 mA
  * 16.4 mV, 1478.87 mA
  * 16.4 mV, 1478.18 mA
  * 16.5 mV, 1480.54 mA
  * 16.3 mV, 1470.83 mA
  * 16.5 mV, 1481.43 mA
  * 16.3 mV, 1468.95 mA
  * 16.4 mV, 1476.18 mA
  * 16.4 mV, 1476.54 mA
  * 16.4 mV, 1475.26 mA
  * 16.4 mV, 1479.13 mA
  * 16.5 mV, 1482.62 mA
  * 16.5 mV, 1481.69 mA
  * 16.6 mV, 1490.33 mA
  * 19.1 mV, 1722.69 mA
  * 21.0 mV, 1889.84 mA
  * 21.9 mV, 1974.67 mA
  * 23.6 mV, 2127.22 mA
  * 24.8 mV, 2233.73 mA
  * 26.2 mV, 2356.14 mA
  * 27.8 mV, 2506.22 mA
  * 29.6 mV, 2667.67 mA
  * 31.5 mV, 2837.40 mA
  * 33.9 mV, 3046.56 mA
  * 36.4 mV, 3273.61 mA
  * 39.0 mV, 3512.12 mA
  * 41.4 mV, 3730.20 mA
  * 43.4 mV, 3908.59 mA
  * 46.5 mV, 4184.37 mA
  * 49.5 mV, 4453.77 mA
  * 53.3 mV, 4799.61 mA
  * 57.4 mV, 5168.83 mA
  * 60.2 mV, 5415.89 mA
  * 63.2 mV, 5685.12 mA
  * 65.3 mV, 5877.32 mA
  * 68.5 mV, 6167.57 mA
  * 70.6 mV, 6349.76 mA
  * 73.5 mV, 6613.59 mA
  * 76.8 mV, 6911.38 mA
  * 81.0 mV, 7292.93 mA
  * 85.7 mV, 7713.41 mA
  * 90.8 mV, 8172.61 mA
  * 96.5 mV, 8688.67 mA
  * 101.4 mV, 9125.04 mA
  * 106.5 mV, 9581.10 mA
  * 110.3 mV, 9931.45 mA
  * 72.0 mV, 6479.31 mA
  * 15.0 mV, 1348.94 mA
  * 12.6 mV, 1131.77 mA
  * 12.6 mV, 1132.99 mA
  * 
  * Итог, думаю что Кэф расходится, возможно это так и есть. Возможно необхоидмо измеить кэф измерения. 
  * но это на потом, и потестировать на 10А например от чайника.
  * 
  * После регулировки провожу ряд измерений.
  * 4.1 4.1 151, 113-115
  * 5.3 5.1 202, 152 
  * 7.8 7.6 306, 223 
  * 10.23, 9.9, 405, 310 
  * 12.5, 12, 500, 386
  * 17 3 16 8 706 576 
  * 25, 24.3, 1, , 841 
  * 
  * Повторные измерения, уточняющие и финальная погрешность.
  * max-min
  * 166-160 mA , 178.19  - 173.44
  * 156 - 155 mA,  169.56 - 160.43
  * 200 - 197 mA, 213.58 - 209.54 mA
  * 306 - 304 mA, 314.41 - 310.21 mA
  * 508 - 505 mA, 506.64 - 501.02
  * 
  */ 
#include <Arduino.h>
#include <Wire.h>
#include "app.h"
#include "portable/adc_port.h"
#include "i_sens.h"
#include "network/ble/ble.h"
#include "network/ble/ble_protocol.h"
#include "portable/rtc_port.h"

#define LED_PIN 2
#define ADC_RDY_PIN 4
#define JOURNAL_DUMP_SERIAL 0

Registrator reg;
CurrentSensor cs;
ADCPort adc;
BLE ble;
BLEProtocol ble_protocol(ble.frame_queue(), ble.outgoing_frame_queue(), reg.journal);
BleDeviceState ble_state;

/** @brief Возвращает текстовое имя статуса RTC.
 * @param status Статус порта. @return Короткое имя статуса. */
static const char* rtc_status_name(RTC_PORT_Status status)
{
  switch (status) {
    case RTC_PORT_Status::Ok: return "OK";
    case RTC_PORT_Status::NotConnected: return "NOT_CONNECTED";
    case RTC_PORT_Status::InvalidTime: return "INVALID_TIME";
    case RTC_PORT_Status::I2cError: return "I2C_ERROR";
    case RTC_PORT_Status::NotInitialized: return "NOT_INITIALIZED";
    case RTC_PORT_Status::InvalidArgument: return "INVALID_ARGUMENT";
    default: return "UNKNOWN";
  }
}

/** @brief Сканирует адреса I2C и выводит все отвечающие устройства.
 * Повторный Wire.begin безопасен для последующей инициализации RTC и АЦП.
 * @return Нет возвращаемого значения. */
static void i2c_scan()
{
  if (!Wire.begin()) {
    Serial.println("[I2C] Bus initialization failed");
    return;
  }

  uint8_t found = 0;
  Serial.println("[I2C] Scanning addresses 0x03..0x77");
  for (uint8_t address = 0x03; address <= 0x77; ++address) {
    Wire.beginTransmission(address);
    const uint8_t error = Wire.endTransmission();
    if (error == 0) {
      const char* device = "unknown";
      if (address == 0x48) device = "possible ADS1115";
      if (address == 0x68) device = "possible DS3231";
      Serial.printf("[I2C] found 0x%02X (%s)\n", address, device);
      ++found;
    }
  }
  Serial.printf("[I2C] scan complete, devices=%u\n", found);
}

/** @brief Печатает результат подключения DS3231 и первое UNIX-время.
 * @return Нет возвращаемого значения. */
static void rtc_hardware_check()
{
  const RTC_PORT_Status status = rtc_port_init();
  Serial.printf("[RTC] init status=%s(%u) connected=%s configured=%s\n",
                rtc_status_name(status), unsigned(status), rtc_port_is_connected() ? "yes" : "no",
                rtc_port_is_configured() ? "yes" : "no");
  if (rtc_port_is_configured()) {
    Serial.printf("[RTC] UNIX=%lu\n", static_cast<unsigned long>(rtc_now()));
  } else if (rtc_port_is_connected()) {
    Serial.println("[RTC] DS3231 responds, but its time is invalid or was reset");
  } else {
    Serial.println("[RTC] DS3231 is not responding at 0x68");
  }
}

/** @brief Отмечает готовность преобразования. Чтение выполняет cs.task().
 * @return Нет возвращаемого значения. */
void IRAM_ATTR conversion_ready_isr()
{
  // ++cs.ready_count;
  cs.data_ready = true;
}

/** @brief Передаёт отложенное BLE-время в журнал после освобождения Flash.
 * Повторяет запрос при временной занятости журнала, не обращаясь к RTC напрямую. */
static void rtc_sync_task()
{
  static uint32_t pending_time = 0;
  if (!pending_time) {
    ble.pop_time_sync(pending_time);
  }
  if (!pending_time) return;

  const JournalStatus status = reg.journal.update_time(pending_time);
  if (status == JournalStatus::Busy) return;
  if (status == JournalStatus::Ok) {
    ble.set_time_sync_value(pending_time);
    Serial.printf("[RTC] Time synchronized, UNIX=%lu\n",
                  static_cast<unsigned long>(pending_time));
  } else {
    Serial.printf("[RTC] Time synchronization failed, status=%u\n", unsigned(status));
  }
  pending_time = 0;
}

/** @brief Подготавливает регистратор, часы и опрос АЦП по RDY. */
void setup()
{
  Serial.begin(9600);

  i2c_scan();
  rtc_hardware_check();
  // Timebase приложения измеряет интервалы в миллисекундах и не заменяет RTC.
  reg.time.set_provider(millis);
  reg.init();

  if (adc.port_init() != ADC_PORT_Status::ADC_PORT_OK ||
      adc.port_configure() != ADC_PORT_Status::ADC_PORT_OK) {
    Serial.println("[ADC] Initialization failed");
  }
  
  pinMode(ADC_RDY_PIN, INPUT_PULLUP);
  attachInterrupt(ADC_RDY_PIN, conversion_ready_isr, FALLING);
  
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  ble.init();
  ble.create_service();
  ble.create_characteristics();
  ble.start_service();
  ble.start_advertising();
}

/** @brief Регистрирует подключение и разрыв связи независимо от подписки на уведомления.
 * При заполнении журнала повторяет передачу события без повторного вывода в Serial. */
static void ble_session_task()
{
  static uint32_t started_ms = 0;
  static uint16_t active_handle = UINT16_MAX;
  static JournalEvent event{};
  static bool pending = false;
  if (!pending) {
    BleConnectionEvent link{};
    if (!ble.pop_connection(link)) return;
    event = JournalEvent{};
    if (link.connected) {
      active_handle = link.handle;
      started_ms = link.time_ms;
      digitalWrite(LED_PIN, HIGH);
      event.code = EventCode::SessionStart;
      Serial.printf("[BLE] Connected handle=%u\n", link.handle);
    } else {
      Serial.printf("[BLE] Disconnected handle=%u reason=0x%X\n", link.handle, link.reason);
      if (link.handle != active_handle) return;
      ble_protocol.reset_session();
      active_handle = UINT16_MAX;
      digitalWrite(LED_PIN, LOW);
      event.code = EventCode::SessionEnd;
      event.duration_s = (link.time_ms - started_ms) / 1000U;
    }
    pending = true;
  }
  const auto status = reg.journal.write(event, true);
  if (status == JournalStatus::Busy) return;
  pending = false;
  Serial.printf("[BLE] event=0x%02X duration=%lu s %s (%u)\n", unsigned(event.code),
                static_cast<unsigned long>(event.duration_s),
                status == JournalStatus::Started ? "queued" : "NOT SAVED", unsigned(status));
}

#if JOURNAL_DUMP_SERIAL
/** @brief Возвращает название события для Serial.
 * @param code Код из кадра. @return Название или UNKNOWN для неизвестного кода. */
static const char* journal_event_name(EventCode code)
{
  switch (code) {
    case EventCode::WorkStart: return "WORK_START";
    case EventCode::WorkEnd: return "WORK_END";
    case EventCode::PowerOff: return "POWER_OFF";
    case EventCode::PowerOn: return "POWER_ON";
    case EventCode::CaseOpen: return "CASE_OPEN";
    case EventCode::Overload: return "OVERLOAD";
    case EventCode::LowBattery: return "LOW_BATTERY";
    case EventCode::SessionStart: return "SESSION_START";
    case EventCode::SessionEnd: return "SESSION_END";
    case EventCode::SettingsChanged: return "SETTINGS_CHANGED";
    case EventCode::Cleared: return "CLEARED";
    case EventCode::Microcycles: return "MICROCYCLES";
    default: return "UNKNOWN";
  }
}

/** @brief Один раз после восстановления выводит архив от старых событий к новым.
 * Запоминает последний ID при первом чтении и передаёт по одной строке при свободном UART.
 * @return Нет возвращаемого значения. */
static void journal_dump_task()
{
  static JournalRecord records[16];
  static uint32_t index = 0, count = 0, printed = 0;
  static uint32_t next_id = 0, last_id = 0;
  static bool done = false;
  if (done || Serial.availableForWrite() < 120) return;
  if (printed && !next_id) {
    Serial.printf("[JOURNAL] End, printed=%u\n", unsigned(printed));
    done = true;
    return;
  }

  if (index == count) {
    index = 0;
    const auto status = reg.journal.read_batch(next_id, records, sizeof(records) / sizeof(records[0]), count);
    if (status == JournalStatus::Busy) return;
    if (status == JournalStatus::Unavailable) {
      if (!next_id) {
        Serial.println("[JOURNAL] Empty");
        done = true;
      } else if (next_id == last_id) {
        Serial.println("[JOURNAL] Last record unavailable, dump incomplete");
        done = true;
      } else {
        // Если повреждён первый кадр порции, пробуем следующий ID на следующем проходе.
        next_id = next_id == UINT32_MAX - 1 ? 1 : next_id + 1;
      }
      return;
    }
    if (status != JournalStatus::Ok) {
      Serial.printf("[JOURNAL] Read failed id=%u status=%u\n", unsigned(next_id), unsigned(status));
      done = true;
      return;
    }
    if (!next_id) {
      const auto stats = reg.journal.get_stats();
      last_id = stats.newest_id;
      Serial.printf("[JOURNAL] count=%u oldest=%u newest=%u damaged=%u\n",
                    unsigned(stats.count), unsigned(stats.oldest_id), unsigned(last_id),
                    unsigned(stats.damaged));
      return;
    }
  }

  const auto& bytes = records[index++].bytes;
  // Поля кадра записаны младшим байтом вперёд, без выравнивания.
  const auto field = [&bytes](unsigned offset, unsigned size = 4) {
    unsigned value = 0;
    for (unsigned i = 0; i < size; ++i) value |= unsigned(bytes[offset + i]) << (8 * i);
    return value;
  };
  const unsigned id = field(0);
  char line[120];
  snprintf(line, sizeof(line), "[JOURNAL] %u %s(0x%02X) UTC=%u %us RMS=%.2fA peak=%.2fA %uWh\n",
           id, journal_event_name(EventCode(bytes[4])), unsigned(bytes[4]), field(7),
           field(11), field(15, 2) / 100.0, field(17, 2) / 100.0, field(19));
  Serial.print(line);
  ++printed;
  next_id = id == UINT32_MAX - 1 ? 1 : id + 1;
  if (id == last_id) next_id = 0;
}
#endif

/** @brief Передаёт только завершённые измерения. Журнал обслуживается на каждом проходе. */
void loop()
{
  rtc_port_task();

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
  
  reg.loop();
  rtc_sync_task();
  ble_session_task();
  
  ble_protocol.task();
  ble.task();

  #if JOURNAL_DUMP_SERIAL
    journal_dump_task();
  #endif

  static uint32_t last_millis_update = 0;
  const uint32_t now_ms = millis();
  if (now_ms - last_millis_update >= 1000U) {
    last_millis_update = now_ms;
    ble.update_millis();
  }

  static uint32_t last_ble_state_update = 0;
  if (now_ms - last_ble_state_update >= 500U) {
    last_ble_state_update = now_ms;
    const CurrentMeasurement& measurement = cs.measurement();
    if (measurement.channel_valid[0]) {
      ble_state.supply_voltage = measurement.supply_voltage();
      ble_state.adc_channel_1_voltage = measurement.voltage[0];
    }
    if (measurement.channel_valid[1]) {
      ble_state.adc_channel_2_voltage = measurement.voltage[1];
    }
    if (measurement.channel_valid[2]) {
      ble_state.adc_channel_3_voltage = measurement.voltage[2];
    }
    if (measurement.channel_valid[3]) {
      ble_state.adc_channel_4_voltage = measurement.voltage[3];
    }
    ble.update_state(ble_state);
  }
}
