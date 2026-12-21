/**
 * @file        ble_protocol.h
 * @brief       Класс прикладного Bluetooth-протокола регистратора.
 * @details     Заготовка класса для последующей обработки кадров BLE.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */
#pragma once

#include "ble_queue.h"

/**
 * @brief Обрабатывает прикладной протокол поверх BLE-транспорта.
 */
class BLEProtocol {
public:
    /**
     * @brief Создает обработчик прикладного протокола.
     * @param frame_queue Очередь входящих кадров BLE.
     * @param outgoing_frame_queue Очередь исходящих кадров BLE.
     */
    BLEProtocol(BLEFrameQueue& frame_queue, BLEFrameQueue& outgoing_frame_queue);

    /** @brief Обрабатывает один кадр из входной очереди, если он есть. */
    void task();

private:
    BLEFrameQueue& frame_queue_;
    BLEFrameQueue& outgoing_frame_queue_;
    bool journal_transfer_active_ = false;
    bool journal_end_pending_ = false;
    uint8_t journal_request_id_ = 0U;
    uint32_t journal_offset_ = 0U;
};
