#include "rtc_port.h"
#ifdef ARDUINO
#include <Arduino.h>
#include <GyverDS3231.h>
#include <Wire.h>

namespace {
constexpr uint8_t rtc_address = 0x68;
GyverDS3231 rtc;
bool initialized = false;
bool connected = false;
bool configured = false;
}

/** @brief Инициализирует DS3231 и отделяет отсутствие микросхемы от неверного времени.
 * @return Статус аппаратной проверки. */
RTC_PORT_Status rtc_port_init()
{
    initialized = false;
    connected = false;
    configured = false;
    if (!Wire.begin()) return RTC_PORT_Status::I2cError;

    Wire.beginTransmission(rtc_address);
    connected = Wire.endTransmission() == 0;
    if (!connected) return RTC_PORT_Status::NotConnected;

    initialized = true;
    configured = rtc.begin(&Wire, rtc_address);
    if (!configured) {
        // Первичный запуск или сброс RTC. Корректное сохранённое время не трогаем.
        configured = rtc.setBuildTime();
    }
    return configured ? RTC_PORT_Status::Ok : RTC_PORT_Status::InvalidTime;
}

/** @brief Продвигает программный счётчик между синхронизациями с DS3231. */
void rtc_port_task()
{
    if (initialized && configured) rtc.tick();
}

/** @brief Возвращает результат проверки ответа DS3231. @return Состояние подключения. */
bool rtc_port_is_connected()
{
    return connected;
}

/** @brief Возвращает результат проверки даты и времени. @return Состояние настройки. */
bool rtc_port_is_configured()
{
    return configured && rtc.getUnix() != 0;
}

/** @brief Записывает время и проверяет результат чтением из внутреннего счётчика.
 * @param unix_time Время UTC. @return true при успешной записи. */
bool rtc_port_set_unix(uint32_t unix_time)
{
    if (!rtc_port_is_configured() || !unix_time) return false;
    rtc.setUnix(unix_time);
    return rtc.getUnix() == unix_time;
}

/** @brief Возвращает UNIX-время DS3231 в UTC. @return Секунды Unix или 0 при ошибке. */
uint32_t rtc_now()
{
    if (!rtc_port_is_configured()) return 0;
    rtc_port_task();
    return rtc.getUnix();
}
#else

/** @brief Возвращает отсутствие аппаратных часов в host-сборке. */
RTC_PORT_Status rtc_port_init() { return RTC_PORT_Status::NotConnected; }
/** @brief Не выполняет аппаратных действий в host-сборке. */
void rtc_port_task() {}
/** @brief Сообщает об отсутствии RTC в host-сборке. */
bool rtc_port_is_connected() { return false; }
/** @brief Сообщает о ненастроенном RTC в host-сборке. */
bool rtc_port_is_configured() { return false; }
/** @brief Не изменяет время в host-сборке. */
bool rtc_port_set_unix(uint32_t) { return false; }
/** @brief Возвращает нулевое время без аппаратного RTC. */
uint32_t rtc_now() { return 0; }

#endif
