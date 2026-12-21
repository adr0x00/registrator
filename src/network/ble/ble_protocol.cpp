/**
 * @file        ble_protocol.cpp
 * @brief       Реализация прикладного Bluetooth-протокола регистратора.
 * @details     На текущем этапе содержит только заготовку класса протокола.
 * @author      Benca Roman
 * @date        21 дек. 2026 г.
 */

#include "ble_protocol.h"
#include <Arduino.h>
#include <cstring>

namespace {
    constexpr uint8_t SIGNATURE_OPERATION_CODE = 0x01U;
    constexpr uint8_t COMMAND_REBOOT_OPERATION_CODE = 0x10U;
    constexpr uint8_t COMMAND_ACK_OPERATION_CODE = 0x11U;
    constexpr uint8_t JOURNAL_READ_OPERATION_CODE = 0x02U;
    constexpr uint8_t JOURNAL_SIZE_OPERATION_CODE = 0x03U;
    constexpr uint8_t JOURNAL_DATA_OPERATION_CODE = 0x04U;
    constexpr uint8_t JOURNAL_END_OPERATION_CODE = 0x06U;
    constexpr uint8_t JOURNAL_DONE_OPERATION_CODE = 0x09U;
    constexpr uint8_t JOURNAL_DATA_SIZE = 12U;

    constexpr char TEST_JOURNAL[] =
        "HAMLET: There are more things in heaven and earth, Horatio, "
        "Than are dreamt of in your philosophy.\n"
        "HORATIO: O day and night, but this is wondrous strange.\n"
        "HAMLET: And therefore as a stranger give it welcome.\n";

    /** @brief Записывает 32-битное число в little-endian буфер. */
    void write_uint32_le(uint8_t* data, uint32_t value) {
        data[0] = static_cast<uint8_t>(value & 0xFFU);
        data[1] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
        data[2] = static_cast<uint8_t>((value >> 16U) & 0xFFU);
        data[3] = static_cast<uint8_t>((value >> 24U) & 0xFFU);
    }

    /** @brief Читает 32-битное little-endian число из payload кадра. */
    uint32_t read_uint32_le(const BleFrame& frame) {
        return static_cast<uint32_t>(frame.payload[0]) |
               (static_cast<uint32_t>(frame.payload[1]) << 8U) |
               (static_cast<uint32_t>(frame.payload[2]) << 16U) |
               (static_cast<uint32_t>(frame.payload[3]) << 24U);
    }

    /** @brief Вычисляет CRC32/ISO-HDLC для блока журнала. */
    uint32_t calculate_crc32(const char* data, size_t length) {
        uint32_t crc = 0xFFFFFFFFU;

        for (size_t index = 0U; index < length; ++index) {
            crc ^= static_cast<uint8_t>(data[index]);
            for (uint8_t bit = 0U; bit < 8U; ++bit) {
                if ((crc & 1U) != 0U) {
                    crc = (crc >> 1U) ^ 0xEDB88320U;
                } else {
                    crc >>= 1U;
                }
            }
        }

        return crc ^ 0xFFFFFFFFU;
    }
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
    if (frame_queue_.pop(frame)) {
        if (frame.operation_code == SIGNATURE_OPERATION_CODE) {
            Serial.printf("[BLE Protocol] Phone requests SIGNATURE, request_id=%u\n",
                          frame.request_id);

            uint8_t raw_frame[20] = {
                0x00U, 0x01U, frame.request_id, 0x10U,
                0x00U, 0x01U, 0x0AU, 0x14U, 0x00U,
                0x00U, 0x01U, 0x00U, 0x00U, 0x01U, 0x00U,
                0x00U, 0x00U, 0x00U, 0x00U, 0x00U
            };

            outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
        } else if (frame.operation_code == COMMAND_REBOOT_OPERATION_CODE) {
            if (frame.payload_length == 0U) {
                Serial.printf("[BLE Protocol] Phone requests COMMAND_REBOOT, request_id=%u\n",
                              frame.request_id);
                const uint8_t raw_frame[BLE_FRAME_HEADER_SIZE] = {
                    0x00U, COMMAND_ACK_OPERATION_CODE, frame.request_id, 0x00U
                };
                outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
            }
        } else if (frame.operation_code == JOURNAL_READ_OPERATION_CODE) {
            if (frame.payload_length == 4U) {
                const uint32_t offset = read_uint32_le(frame);
                if (offset <= strlen(TEST_JOURNAL)) {
                    journal_transfer_active_ = true;
                    journal_end_pending_ = false;
                    journal_request_id_ = frame.request_id;
                    journal_offset_ = offset;

                    uint8_t raw_frame[8] = {};
                    raw_frame[0] = 0x00U;
                    raw_frame[1] = JOURNAL_SIZE_OPERATION_CODE;
                    raw_frame[2] = frame.request_id;
                    raw_frame[3] = 0x04U;
                    write_uint32_le(raw_frame + BLE_FRAME_HEADER_SIZE,
                                    static_cast<uint32_t>(strlen(TEST_JOURNAL)));
                    outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
                    Serial.printf("[BLE Protocol] JOURNAL_READ accepted, size=%u, offset=%u\n",
                                  static_cast<unsigned int>(strlen(TEST_JOURNAL)),
                                  static_cast<unsigned int>(offset));
                }
            }
        } else if (frame.operation_code == JOURNAL_DONE_OPERATION_CODE) {
            if (frame.payload_length == 0U) {
                journal_transfer_active_ = false;
                journal_end_pending_ = false;
                Serial.printf("[BLE Protocol] JOURNAL_DONE accepted, request_id=%u\n",
                              frame.request_id);
            } else {
                Serial.printf("[BLE Protocol] JOURNAL_DONE has invalid payload, length=%u\n",
                              frame.payload_length);
            }
        } else {
            Serial.printf("[BLE Protocol] Unknown operation: 0x%02X, request_id=%u\n",
                          frame.operation_code, frame.request_id);
        }
    }

    if (outgoing_frame_queue_.size() != 0U) {
        return;
    }

    const uint32_t journal_size = static_cast<uint32_t>(strlen(TEST_JOURNAL));

    if (journal_end_pending_) {
        uint8_t raw_frame[BLE_FRAME_HEADER_SIZE + 8U] = {};
        raw_frame[0] = 0x00U;
        raw_frame[1] = JOURNAL_END_OPERATION_CODE;
        raw_frame[2] = journal_request_id_;
        raw_frame[3] = 0x08U;
        write_uint32_le(raw_frame + BLE_FRAME_HEADER_SIZE, journal_size);
        write_uint32_le(raw_frame + BLE_FRAME_HEADER_SIZE + 4U,
                        calculate_crc32(TEST_JOURNAL, journal_size));
        outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
        journal_end_pending_ = false;
        journal_transfer_active_ = false;
        Serial.println("[BLE Protocol] JOURNAL_END queued.");
        return;
    }

    if (!journal_transfer_active_) {
        return;
    }

    if (journal_offset_ >= journal_size) {
        journal_end_pending_ = true;
        return;
    }

    const uint8_t chunk_size = static_cast<uint8_t>(
        min<uint32_t>(JOURNAL_DATA_SIZE, journal_size - journal_offset_));
    uint8_t raw_frame[BLE_FRAME_HEADER_SIZE + 16U] = {};
    raw_frame[0] = 0x00U;
    raw_frame[1] = JOURNAL_DATA_OPERATION_CODE;
    raw_frame[2] = journal_request_id_;
    raw_frame[3] = static_cast<uint8_t>(chunk_size + 4U);
    write_uint32_le(raw_frame + BLE_FRAME_HEADER_SIZE, journal_offset_);
    memcpy(raw_frame + BLE_FRAME_HEADER_SIZE + 4U,
           TEST_JOURNAL + journal_offset_, chunk_size);
    outgoing_frame_queue_.push_raw(raw_frame, BLE_FRAME_HEADER_SIZE + 4U + chunk_size);
    journal_offset_ += chunk_size;

    if (journal_offset_ >= journal_size) {
        journal_end_pending_ = true;
    }
}
