/**
 * @file        ble_queue.cpp
 * @brief       Реализация очередей кадров BLE.
 * @details     Заготовка файла для последующей реализации очередей между
 *              транспортом BLE и прикладным протоколом.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */

#include "ble_queue.h"
#include <Arduino.h>

bool BLEFrameQueue::push_raw(const uint8_t* data, uint16_t length) {
    if (data == nullptr || length < BLE_FRAME_HEADER_SIZE) {
        return false;
    }

    const uint8_t payload_length = data[3];
    if (payload_length > BLE_FRAME_MAX_PAYLOAD_SIZE ||
        length != BLE_FRAME_HEADER_SIZE + payload_length ||
        count_ >= BLE_FRAME_QUEUE_DEPTH) {
        return false;
    }

    BleFrame& frame = frames_[write_index_];
    frame.meta = data[0];
    frame.operation_code = data[1];
    frame.request_id = data[2];
    frame.payload_length = payload_length;

    for (uint8_t index = 0U; index < payload_length; ++index) {
        frame.payload[index] = data[BLE_FRAME_HEADER_SIZE + index];
    }

    write_index_ = (write_index_ + 1U) % BLE_FRAME_QUEUE_DEPTH;
    ++count_;

    #if BLE_QUEUE_SERIAL
        Serial.printf("[BLE Queue] Frame stored, operation=0x%02X, request_id=%u, payload_length=%u, depth=%u/%u\n",
                      frame.operation_code, frame.request_id, frame.payload_length,
                      count_, BLE_FRAME_QUEUE_DEPTH);
    #endif
    return true;
}

bool BLEFrameQueue::pop(BleFrame& frame) {
    if (count_ == 0U) {
        return false;
    }

    frame = frames_[read_index_];
    read_index_ = (read_index_ + 1U) % BLE_FRAME_QUEUE_DEPTH;
    --count_;
    return true;
}

uint8_t BLEFrameQueue::size() const {
    return count_;
}
