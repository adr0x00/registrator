/* 
 * При включенном BLE просадки по 400мВ во время переадчи, +3.3V / GND  
 * 250 mA = 60-70 mV
 * Проверка ТТ на дрели: до 1 А показания фазы и нейтрали близки к мультиметру.
 * При изменении нагрузки пики тока могут попадать в разные серии, поскольку
 * ADS1115 опрашивает каналы последовательно. Сравнивать RMS при стабильной нагрузке.
 *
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
 */
#include <Arduino.h>
#include "app.h"
#include "portable/adc_port.h"
#include "i_sens.h"
#include "network/ble/ble.h"
#include "network/ble/ble_protocol.h"

#define LED_PIN 2
#define ADC_RDY_PIN 4
#define JOURNAL_DUMP_SERIAL 1

Registrator reg;
CurrentSensor cs;
ADCPort adc;
BLE ble;
BLEProtocol ble_protocol(ble.frame_queue(), ble.outgoing_frame_queue(), reg.journal);
BleDeviceState ble_state;

/** @brief Отмечает готовность преобразования. Чтение выполняет cs.task().
 * @return Нет возвращаемого значения. */
void IRAM_ATTR conversion_ready_isr()
{
  // ++cs.ready_count;
  cs.data_ready = true;
}

/** @brief Подготавливает регистратор, часы и опрос АЦП по RDY. */
void setup()
{
  Serial.begin(9600);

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
