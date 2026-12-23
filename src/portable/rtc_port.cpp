#include "rtc_port.h"
#include <Arduino.h>

/** @brief Эмулирует RTC от 23.12.2026 10:00 UTC, учитывая переход millis через ноль.
 * @return Секунды UTC с начала эпохи Unix. */
uint32_t rtc_now()
{
    static uint32_t previous = 0;
    static uint64_t elapsed = 0;
    const uint32_t now = millis();
    elapsed += now - previous;
    previous = now;
    return 1798020000U + static_cast<uint32_t>(elapsed / 1000U);
}
