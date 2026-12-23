/**
 * @file        ble_queue.h
 * @brief       Очереди кадров BLE.
 * @details     Заготовка файла для последующей реализации очередей между
 *              транспортом BLE и прикладным протоколом.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */
#pragma once

#include <stdint.h>
#include "ble_frame.h"

#define BLE_QUEUE_SERIAL 0
#define BLE_SERIAL 0
constexpr uint8_t BLE_FRAME_QUEUE_DEPTH = 8U;

/** @brief Очередь разобранных кадров прикладного BLE-протокола. */
class BLEFrameQueue {
public:
    /** @brief Проверяет сырые данные и помещает кадр в очередь. */
    bool push_raw(const uint8_t* data, uint16_t length);
    /** @brief Извлекает следующий кадр из очереди. */
    bool pop(BleFrame& frame);
    /** @brief Смотрит первый кадр до подтверждения отправки.
     * @return Первый кадр или nullptr при пустой очереди. */
    const BleFrame* front() const { return count_ ? &frames_[read_index_] : nullptr; }
    /** @brief Возвращает количество кадров в очереди. */
    uint8_t size() const;

private:
    BleFrame frames_[BLE_FRAME_QUEUE_DEPTH] = {};
    uint8_t read_index_ = 0U;
    uint8_t write_index_ = 0U;
    uint8_t count_ = 0U;
};
