#pragma once
#include <stdint.h>

/** @brief Результат проверки и инициализации аппаратных часов. */
enum class RTC_PORT_Status : uint8_t {
    Ok,
    NotConnected,
    InvalidTime,
    I2cError,
    NotInitialized,
    InvalidArgument
};

/** @brief Инициализирует I2C и RTC DS3231 по адресу 0x68.
 * @return Результат проверки шины и корректности времени. */
RTC_PORT_Status rtc_port_init();

/** @brief Обслуживает внутренний секундный счётчик RTC.
 * @return Нет возвращаемого значения. */
void rtc_port_task();

/** @brief Проверяет наличие микросхемы на шине I2C.
 * @return true, если DS3231 отвечает по адресу 0x68. */
bool rtc_port_is_connected();

/** @brief Проверяет, что RTC содержит корректное время.
 * @return true, если время читается и прошло проверку даты. */
bool rtc_port_is_configured();

/** @brief Записывает UNIX-время в DS3231.
 * @param unix_time Время UTC в секундах с 01.01.1970. @return true при успехе. */
bool rtc_port_set_unix(uint32_t unix_time);

/** @brief Возвращает время регистратора. @return Unix-время в секундах UTC. */
uint32_t rtc_now();
