/*
 * - Реализовать возможность настройки технологической паузы
 * - Реализовать настройку интервала микроциклов, чтобы можно было выбирать.
 * - Реализовать процент заполнения журанала, и выводить данные варнинг если больше 80, что пора забирать данные
 * - Реализовать учет часов работы инструмента, чтобы руководитлеь видел отчет за месяц / потребление за послдение дни.
 * - Добавить настройку калибровки датчика, и программную консатнату базово загружена в прошивку. Нужна возможность сброса.
 * - Добавить нормальные логи для модулей. ESP LOG с уровнями. Чтобы фиксировать что сломалось. И сразу понимать как запустилось приложение.
 * - Добавить функцию чтобы можно было выгружать определнное количесвто файлов / последние записи.
 * - Добавить функцию просмотра текущего времени. какое синхронизировано
 * 
 * [x] Добавить в документацию BLE характеристику обьект
 * [x] Добавить в документацию BLE характеристику инстурмент
 * 
 * [x] Добавить в документацию фрейм журанла новое поле обьект
 * [x] Добавить в документацию фрейм журанла новое поле инструмент
 * 
 * [x] Реализовать характеритиску найстройки - обьект.
 * [x] Реализовать характеритиску найстройки - инструмент.
 * 
 * [x] Добавить cохраненение настроек регистратора в NVS
 * 
 * [x] Изменение записи в флеш памяти.
 * [x] Изменение записи от приложения.
 * 
 * [x] Добавить характеристику настройки ток холостого хода, А. Выше этого порога считается начало рабочего цикла.
 * [x] Добавить характеристику время технологической паузы, сек.
 * [x] Частота сохранения микроциклов в секунду, журнал, раз/сек.
 * [x] Ток перегрузки инструмента, А.
 * 
 * [] Добавить характеристику время удержания > холостого хода, мс
 * [] Поправить RTC время, добавить возможность читать значение.
 */

#include <Arduino.h>
#include <Wire.h>
#include "app.h"
#include "portable/adc_port.h"
#include "i_sens.h"
#include "network/ble/ble.h"
#include "network/ble/ble_protocol.h"
#include "portable/rtc_port.h"
#include "portable/settings_port.h"

#define LED_PIN 2
#define ADC_RDY_PIN 4
#define JOURNAL_DUMP_SERIAL 0

Registrator reg;
CurrentSensor cs;
ADCPort adc;
BLE ble;
BLEProtocol ble_protocol(ble.frame_queue(), ble.outgoing_frame_queue(), reg.journal);
BleDeviceState ble_state;
static bool settings_available = false;

// Запросы BLE сохраняются сразу; остальные настройки проверяются раз в секунду.
/** @brief Обслуживает сохранение настроек вне BLE-колбэков.
 * @return Ничего. */
static void settings_task()
{
  RegSettings next = reg.settings;
  bool changed = ble.pop_identifier(false, next.object_id);
  changed = ble.pop_identifier(true, next.tool_id) || changed;
  uint8_t rate = 0;
  if (ble.pop_microcycle_rate(rate)) {
    next.save_sample_per_sec = rate ? rate : DEFAULT_SETTINGS_SAVE_SAMPLE_PER_SEC;
    changed = true;
  }
  uint8_t pause_seconds = 0;
  if (ble.pop_tech_pause(pause_seconds)) {
    next.tech_pause_time_sec = pause_seconds;
    changed = true;
  }
  uint8_t threshold = 0;
  uint8_t amps = 0;
  const bool update_idle = ble.pop_idle_threshold(threshold);
  const bool update_overload = ble.pop_overload_current(amps);
  if (update_idle || update_overload) {
    RegSettings candidate = next;
    if (update_idle) candidate.idle_current = threshold / 10.0f;
    if (update_overload) candidate.overload_current_a = amps ? amps : DEFAULT_SETTINGS_OVERLOAD_CURRENT_A;
    if (candidate.idle_threshold_a() <= candidate.overload_current_a) {
      next = candidate;
      changed = true;
    } else {
      #if BLE_SERIAL
        Serial.println("[BLE] Idle threshold exceeds overload current");
      #endif
    }
  }
  static uint32_t last_check = 0;
  const uint32_t now = millis();
  if (!changed && now - last_check < 1000U) return;
  last_check = now;
  if (settings_available && settings_save(next)) {
    reg.settings = next;
    ble.set_identifiers(next.object_id, next.tool_id);
    ble.set_idle_threshold(static_cast<uint8_t>(lroundf(next.idle_current * 10)));
    ble.set_tech_pause(next.tech_pause_time_sec);
    ble.set_microcycle_rate(next.save_sample_per_sec);
    ble.set_overload_current(static_cast<uint8_t>(next.overload_current_a));
  }
}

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
  settings_available = settings_load(reg.settings);
  ble.set_identifiers(reg.settings.object_id, reg.settings.tool_id);
  ble.set_idle_threshold(static_cast<uint8_t>(lroundf(reg.settings.idle_current * 10)));
  ble.set_tech_pause(reg.settings.tech_pause_time_sec);
  ble.set_microcycle_rate(reg.settings.save_sample_per_sec);
  ble.set_overload_current(static_cast<uint8_t>(reg.settings.overload_current_a));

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
    // При Busy повторяем то же событие с уже зафиксированными номерами.
    reg.stamp_event(event);
    pending = true;
  }
  const auto status = reg.journal.write(event, true);
  if (status == JournalStatus::Busy) return;
  pending = false;
  Serial.printf("[BLE] event=0x%02X object=%u tool=%u duration=%lu s %s (%u)\n", unsigned(event.code),
                unsigned(event.object_id), unsigned(event.tool_id),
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
  settings_task();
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
