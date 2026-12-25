/**
 * @file        ble_protocol.h
 * @brief       Класс прикладного Bluetooth-протокола регистратора.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */
#pragma once

#include "ble_queue.h"
#include "journal/journal.h"

/**
 * @brief Обрабатывает прикладной протокол поверх BLE-транспорта.
 */
class BLEProtocol {
public:
    /**
     * @brief Создает обработчик прикладного протокола.
     * @param frame_queue Очередь входящих кадров BLE.
     * @param outgoing_frame_queue Очередь исходящих кадров BLE.
     * @param journal Журнал приложения.
     */
    BLEProtocol(BLEFrameQueue& frame_queue, BLEFrameQueue& outgoing_frame_queue, Journal& journal);

    /** @brief Обрабатывает один кадр из входной очереди, если он есть. */
    void task();
    /** @brief Останавливает выгрузку при отключении. @return Ничего. */
    void reset_session();

private:
    BLEFrameQueue& frame_queue_;
    BLEFrameQueue& outgoing_frame_queue_;
    void journal_step();
    void journal_error(uint8_t request_id, uint8_t status);
    void command_ack(uint8_t request_id, uint8_t status);
    Journal& journal_;
    JournalCursor cursor_{};
    JournalRecord record_{};
    bool size_pending_ = false;
    uint8_t journal_request_id_ = 0U;
    uint32_t journal_offset_ = 0U;
    uint32_t journal_size_ = 0U;
    uint32_t journal_crc_ = UINT32_MAX;
    uint32_t processed_ = 0U;
    uint8_t clear_request_id_ = 0U;
};
