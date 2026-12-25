/**
 * @file        ble_protocol.cpp
 * @brief       Реализация прикладного Bluetooth-протокола регистратора.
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
    constexpr uint8_t COMMAND_CLEAR_JOURNAL_OPERATION_CODE = 0x12U;
    constexpr uint8_t JOURNAL_READ_OPERATION_CODE = 0x02U;
    constexpr uint8_t JOURNAL_SIZE_OPERATION_CODE = 0x03U;
    constexpr uint8_t JOURNAL_DATA_OPERATION_CODE = 0x04U;
    constexpr uint8_t JOURNAL_END_OPERATION_CODE = 0x06U;
    constexpr uint8_t JOURNAL_DONE_OPERATION_CODE = 0x09U;
    constexpr uint8_t JOURNAL_DATA_SIZE = 12U;

    constexpr uint8_t JOURNAL_ERROR_OPERATION_CODE = 0x08U;
    constexpr uint8_t INVALID_ARGUMENT = 2, BUSY = 3, INTERNAL_ERROR = 5;

    /** @brief Преобразует внутренний статус журнала в статус протокола.
     * @param status Статус журнала. @return Статус ответа BLE. */
    uint8_t protocol_status(JournalStatus status)
    {
        switch (status) {
            case JournalStatus::Ok:
                return 0;
            case JournalStatus::Unsupported:
                return 1;
            case JournalStatus::InvalidArgument:
                return INVALID_ARGUMENT;
            case JournalStatus::Busy:
            case JournalStatus::Started:
                return BUSY;
            case JournalStatus::NotReady:
                return 4;
            default:
                return INTERNAL_ERROR;
        }
    }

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

    /** @brief Добавляет один кадр архива в общую CRC32 до финальной инверсии.
     * @param crc Текущее значение. @param record Запись. @return Новая CRC. */
    uint32_t update_crc32(uint32_t crc, const JournalRecord& record) {
        for (size_t index = 0U; index < sizeof(record.bytes); ++index) {
            crc ^= record.bytes[index];
            for (uint8_t bit = 0U; bit < 8U; ++bit) {
                if ((crc & 1U) != 0U) {
                    crc = (crc >> 1U) ^ 0xEDB88320U;
                } else {
                    crc >>= 1U;
                }
            }
        }

        return crc;
    }
}

/** @brief Создает обработчик прикладного протокола и подключает входную очередь. */
BLEProtocol::BLEProtocol(BLEFrameQueue& frame_queue,
                         BLEFrameQueue& outgoing_frame_queue, Journal& journal)
    : frame_queue_(frame_queue), outgoing_frame_queue_(outgoing_frame_queue), journal_(journal) {
}

/**
 * @brief Извлекает и базово маршрутизирует один входящий кадр.
 * @details Перед чтением Flash ожидает освобождения очереди передачи.
 */
void BLEProtocol::task() {
    if (outgoing_frame_queue_.size()) return;
    BleFrame frame;
    if (frame_queue_.pop(frame)) {
        if (frame.operation_code == SIGNATURE_OPERATION_CODE) {
            #if BLE_SERIAL
                Serial.printf("[BLE Protocol] Phone requests SIGNATURE, request_id=%u\n",
                          frame.request_id);
            #endif

            uint8_t raw_frame[20] = {
                0x00U, 0x01U, frame.request_id, 0x10U,
                0x00U, 0x01U, 0x0AU, 0x14U, 0x00U,
                0x00U, 0x01U, 0x00U, 0x00U, 0x01U, 0x00U,
                0x00U, 0x00U, 0x00U, 0x00U, 0x00U
            };

            outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
        } else if (frame.operation_code == COMMAND_REBOOT_OPERATION_CODE) {
            if (frame.payload_length == 0U) {
                #if BLE_SERIAL
                    Serial.printf("[BLE Protocol] Phone requests COMMAND_REBOOT, request_id=%u\n",
                              frame.request_id);
                #endif
                const uint8_t raw_frame[BLE_FRAME_HEADER_SIZE] = {
                    0x00U, COMMAND_ACK_OPERATION_CODE, frame.request_id, 0x00U
                };
                outgoing_frame_queue_.push_raw(raw_frame, sizeof(raw_frame));
            }
        } else if (frame.operation_code == JOURNAL_READ_OPERATION_CODE) {
            if (!frame.request_id || frame.payload_length != 4U) {
                journal_error(frame.request_id, INVALID_ARGUMENT);
                return;
            }
            if (journal_request_id_ || clear_request_id_) {
                journal_error(frame.request_id, BUSY);
                return;
            }
            journal_request_id_ = frame.request_id;
            journal_offset_ = read_uint32_le(frame);
            size_pending_ = true;
        } else if (frame.operation_code == JOURNAL_DONE_OPERATION_CODE) {
            if (!frame.payload_length && frame.request_id == journal_request_id_) {
                journal_request_id_ = 0;
            }
        } else if (frame.operation_code == COMMAND_CLEAR_JOURNAL_OPERATION_CODE) {
            if (!frame.request_id || frame.payload_length != 0U) {
                command_ack(frame.request_id, INVALID_ARGUMENT);
                return;
            }
            if (clear_request_id_ || journal_request_id_) {
                command_ack(frame.request_id, BUSY);
                return;
            }
            const auto status = journal_.clear();
            if (status == JournalStatus::Started) {
                clear_request_id_ = frame.request_id;
            } else {
                command_ack(frame.request_id, protocol_status(status));
            }
        } else {
            #if BLE_SERIAL
                Serial.printf("[BLE Protocol] Unknown operation: 0x%02X\n", frame.operation_code);
            #endif
        }
    }
    if (clear_request_id_ && journal_.ready() && !outgoing_frame_queue_.size()) {
        command_ack(clear_request_id_, 0);
        clear_request_id_ = 0;
    }
    if (journal_request_id_ && !outgoing_frame_queue_.size()) journal_step();
}

/** @brief Удаляет остаток ответа предыдущей сессии. @return Ничего. */
void BLEProtocol::reset_session() {
    journal_request_id_ = 0;
    clear_request_id_ = 0;
    BleFrame discarded;
    while (outgoing_frame_queue_.pop(discarded)) {}
}

/** @brief Передаёт причину отказа мастеру.
 * @param request_id Номер запроса. @param status Статус протокола. @return Ничего. */
void BLEProtocol::journal_error(uint8_t request_id, uint8_t status) {
    #if BLE_SERIAL
        Serial.printf("[BLE] Journal error request=%u status=%u\n", request_id, status);
    #endif
    const uint8_t error[] = {status, JOURNAL_ERROR_OPERATION_CODE, request_id, 0};
    outgoing_frame_queue_.push_raw(error, sizeof(error));
}

/** @brief Формирует единый ответ на команду.
 * @param request_id Идентификатор запроса. @param status Статус выполнения. */
void BLEProtocol::command_ack(uint8_t request_id, uint8_t status)
{
    const uint8_t response[] = {status, COMMAND_ACK_OPERATION_CODE, request_id, 0};
    outgoing_frame_queue_.push_raw(response, sizeof(response));
}

/** @brief Передаёт один фрагмент архива за проход без загрузки всей Flash в ОЗУ.
 * Даже при ненулевом смещении CRC охватывает все записи, включая пропущенное начало.
 * @return Ничего. */
void BLEProtocol::journal_step() {
    uint8_t raw[BLE_FRAME_HEADER_SIZE + BLE_FRAME_MAX_PAYLOAD_SIZE] = {};
    raw[2] = journal_request_id_;
    auto* payload = raw + BLE_FRAME_HEADER_SIZE;
    if (size_pending_) {
        const auto status = journal_.begin_read(cursor_);
        if (status != JournalStatus::Ok) {
            journal_error(journal_request_id_, status == JournalStatus::Busy ? BUSY : INTERNAL_ERROR);
            journal_request_id_ = 0;
            return;
        }
        journal_size_ = cursor_.remaining * sizeof(record_);
        if (journal_offset_ > journal_size_) {
            journal_error(journal_request_id_, INVALID_ARGUMENT);
            journal_request_id_ = 0;
            return;
        }
        processed_ = 0;
        journal_crc_ = UINT32_MAX;
        raw[1] = JOURNAL_SIZE_OPERATION_CODE;
        raw[3] = 4;
        write_uint32_le(payload, journal_size_);
        if (outgoing_frame_queue_.push_raw(raw, BLE_FRAME_HEADER_SIZE + 4)) size_pending_ = false;
        return;
    }

    if (processed_ <= journal_offset_ && processed_ < journal_size_) {
        const auto status = journal_.read_next(cursor_, record_);
        if (status == JournalStatus::Busy) return;
        if (status != JournalStatus::Ok) {
            journal_error(journal_request_id_, INTERNAL_ERROR);
            journal_request_id_ = 0;
            return;
        }
        journal_crc_ = update_crc32(journal_crc_, record_);
        processed_ += sizeof(record_);
        if (processed_ <= journal_offset_) return;
    }

    if (journal_offset_ == journal_size_) {
        raw[1] = JOURNAL_END_OPERATION_CODE;
        raw[3] = 8;
        write_uint32_le(payload, journal_size_);
        write_uint32_le(payload + 4, ~journal_crc_);
        if (outgoing_frame_queue_.push_raw(raw, BLE_FRAME_HEADER_SIZE + 8)) journal_request_id_ = 0;
        return;
    }

    const uint32_t available = processed_ - journal_offset_;
    const uint8_t length = available < JOURNAL_DATA_SIZE ? available : JOURNAL_DATA_SIZE;
    raw[1] = JOURNAL_DATA_OPERATION_CODE;
    raw[3] = 4 + length;
    write_uint32_le(payload, journal_offset_);
    memcpy(payload + 4, record_.bytes + journal_offset_ % sizeof(record_), length);
    if (outgoing_frame_queue_.push_raw(raw, BLE_FRAME_HEADER_SIZE + raw[3])) {
        journal_offset_ += length;
    }
}
