#pragma once
#ifndef JOURNAL_SERIAL_DEBUG
    // У модели ПК нет аппаратного Serial.
    #define JOURNAL_SERIAL_DEBUG 0
#endif
#include <stdint.h>

constexpr int OUTPUT = 1, HIGH = 1, LOW = 0;
extern uint32_t clock_ms;
/** @brief Возвращает управляемое тестом время. @return Миллисекунды. */
inline uint32_t millis() { return clock_ms; }
/** @brief Имитирует настройку GPIO. @param pin Номер. @param mode Режим. */
inline void pinMode(int pin, int mode) { (void)pin; (void)mode; }
/** @brief Имитирует CS. @param pin Номер. @param level Уровень. */
inline void digitalWrite(int pin, int level) { (void)pin; (void)level; }
