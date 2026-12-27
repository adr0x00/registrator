#pragma once
#include "app.h"

/** @brief Загружает настройки из NVS, при первом запуске сохраняет заводские.
 * @param settings Настройки приложения. @return true при успешной загрузке. */
bool settings_load(RegSettings& settings);
/** @brief Сохраняет изменённые настройки одним blob, без повторной записи одинаковых данных.
 * @param settings Настройки приложения. @return true при успешном сохранении. */
bool settings_save(const RegSettings& settings);
