#include "settings_port.h"
#include <Preferences.h>
#include <Arduino.h>
#include <cmath>
#include <cstring>

namespace {
Preferences storage;
bool ready = false;
uint32_t saved[10] = {};

/** @brief Проверяет числовые настройки и переполнение перевода секунд в миллисекунды.
 * @param s Настройки. @return true при допустимых значениях. */
bool valid(const RegSettings& s) {
    return std::isfinite(s.idle_current) && s.idle_current >= 0 &&
           std::isfinite(s.overload_current_a) && s.overload_current_a >= s.idle_threshold_a() &&
           s.overload_current_a >= 1 && s.overload_current_a <= 255 &&
           s.tech_pause_time_sec <= UINT32_MAX / 1000U &&
           s.overload_duration_sec <= UINT32_MAX / 1000U &&
           s.save_sample_per_sec > 0 && s.save_sample_per_sec <= 255;
}

/** @brief Кодирует версию и поля явно, без зависимости от выравнивания RegSettings.
 * @param s Настройки. @param data Буфер из десяти слов. @return Ничего. */
void encode(const RegSettings& s, uint32_t (&data)[10]) {
    data[0] = 1;
    memcpy(&data[1], &s.idle_current, 4);
    data[2] = s.idle_hold_time_ms;
    data[3] = s.tech_pause_time_sec;
    memcpy(&data[4], &s.overload_current_a, 4);
    data[5] = s.overload_duration_sec;
    data[6] = s.power_loss_confirm_time_ms;
    data[7] = s.save_sample_per_sec;
    data[8] = s.object_id;
    data[9] = s.tool_id;
}
}

// NVS сохраняет весь набор одним значением; кэш обновляется только после успеха.
/** @brief Записывает настройки при изменении.
 * @param settings Настройки. @return Успех записи или отсутствие изменений. */
bool settings_save(const RegSettings& settings) {
    if (!ready || !valid(settings)) {
        Serial.println("[NVS] Settings unavailable or invalid");
        return false;
    }
    uint32_t data[10];
    encode(settings, data);
    if (memcmp(data, saved, sizeof(data)) == 0) return true;
    if (storage.putBytes("settings", data, sizeof(data)) != sizeof(data)) {
        Serial.println("[NVS] Settings write failed");
        return false;
    }
    memcpy(saved, data, sizeof(saved));
    Serial.println("[NVS] Settings saved");
    return true;
}

// Неизвестная версия или повреждённые данные не перезаписываются заводскими.
/** @brief Открывает NVS и восстанавливает полный набор настроек.
 * @param settings Приёмник настроек. @return Успех загрузки. */
bool settings_load(RegSettings& settings) {
    ready = storage.begin("registrator", false);
    if (!ready) {
        Serial.println("[NVS] Cannot open settings");
        return false;
    }
    if (!storage.isKey("settings")) return settings_save(settings);
    uint32_t data[10] = {};
    if (storage.getBytesLength("settings") != sizeof(data) ||
        storage.getBytes("settings", data, sizeof(data)) != sizeof(data) ||
        data[0] != 1 || data[8] > 255 || data[9] > 255) {
        ready = false;
        Serial.println("[NVS] Unsupported or damaged settings; writes disabled");
        return false;
    }
    RegSettings loaded;
    memcpy(&loaded.idle_current, &data[1], 4);
    loaded.idle_hold_time_ms = data[2];
    loaded.tech_pause_time_sec = data[3];
    memcpy(&loaded.overload_current_a, &data[4], 4);
    loaded.overload_duration_sec = data[5];
    loaded.power_loss_confirm_time_ms = data[6];
    // Старый формат разрешал до 1000. Сохраняем остальные настройки при обновлении.
    loaded.save_sample_per_sec = data[7] > 255 && data[7] <= 1000 ? 255 : data[7];
    loaded.object_id = data[8];
    loaded.tool_id = data[9];
    if (!valid(loaded)) {
        ready = false;
        Serial.println("[NVS] Invalid settings; writes disabled");
        return false;
    }
    settings = loaded;
    memcpy(saved, data, sizeof(saved));
    Serial.printf("[NVS] Loaded object=%u tool=%u\n", settings.object_id, settings.tool_id);
    return true;
}
