/**
 * @file        ble_protocol.cpp
 * @brief       Реализация прикладного Bluetooth-протокола регистратора.
 * @details     На текущем этапе содержит только заготовку класса протокола.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */

#include "ble_protocol.h"
#include <Arduino.h>

namespace {
    constexpr uint8_t SIGNATURE_OPERATION_CODE = 0x01U;
}

/** @brief Создает обработчик прикладного протокола и подключает входную очередь. */
BLEProtocol::BLEProtocol(BLEFrameQueue& frame_queue,
                         BLEFrameQueue& outgoing_frame_queue)
    : frame_queue_(frame_queue), outgoing_frame_queue_(outgoing_frame_queue) {
}

/**
 * @brief Извлекает и базово маршрутизирует один входящий кадр.
 * @details Сейчас обработчик только распознает SIGNATURE и выводит действие.
 */
void BLEProtocol::task() {
    BleFrame frame;
    if (!frame_queue_.pop(frame)) {
        return;
    }

    if (frame.operation_code == SIGNATURE_OPERATION_CODE) {
        Serial.printf("[BLE Protocol] Phone requests SIGNATURE, request_id=%u\n",
                      frame.request_id);

        uint8_t raw_frame[20] = {
            0x00U, 0x01U, frame.request_id, 0x10U,
            0x00U, 0x01U, 0x0AU,
            0x14U, 0x00U,
            0x00U, 0x01U, 0x00U,
            0x00U, 0x01U, 0x00U,
            0x00U, 0x00U, 0x00U, 0x00U, 0x00U
        };

        outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
        return;
    }

    Serial.printf("[BLE Protocol] Unknown operation: 0x%02X, request_id=%u\n",
                  frame.operation_code, frame.request_id);
}
