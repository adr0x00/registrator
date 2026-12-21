/**
 * @file        ble_frame.h
 * @brief       Описание кадра прикладного BLE-протокола.
 * @details     Содержит структуру кадра согласно разделу 3 спецификации
 *              протокола регистратора.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */
#pragma once

#include <stdint.h>

/** @brief Максимальный размер полезной нагрузки кадра при базовом MTU. */
constexpr uint8_t BLE_FRAME_MAX_PAYLOAD_SIZE = 16U;

/** @brief Размер фиксированного заголовка кадра. */
constexpr uint8_t BLE_FRAME_HEADER_SIZE = 4U;

/**
 * @brief Кадр прикладного протокола поверх BLE.
 *
 * @details
 * Заголовок передается в порядке: meta, operation_code, request_id,
 * payload_length. Поле payload содержит данные операции.
 */
struct BleFrame {
    uint8_t meta = 0U;
    uint8_t operation_code = 0U;
    uint8_t request_id = 0U;
    uint8_t payload_length = 0U;
    uint8_t payload[BLE_FRAME_MAX_PAYLOAD_SIZE] = {};
};
