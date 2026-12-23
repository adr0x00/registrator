#pragma once
#include <stdint.h>

/** @brief Возвращает время регистратора. @return Unix-время в секундах UTC. */
uint32_t rtc_now();
