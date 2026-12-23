/** @file flash_port.cpp
 * @brief Внешняя SPI NOR регистратора. Интерфейс журнала не зависит от Arduino.
 */
#include "flash_port.h"
#include <Arduino.h>
#include <SPI.h>
#include <string.h>

#ifndef JOURNAL_SERIAL_DEBUG
    #define JOURNAL_SERIAL_DEBUG 1
#endif

/** @brief Переводит код результата в строку для диагностики.
 * @param status Код порта. @return Статическая строка. */
const char* flash_status_name(FlashStatus status)
{
    switch (status) {
        case FlashStatus::Ok: return "OK";
        case FlashStatus::Started: return "STARTED";
        case FlashStatus::Busy: return "BUSY";
        case FlashStatus::NotReady: return "NOT_READY";
        case FlashStatus::InvalidArgument: return "INVALID_ARGUMENT";
        case FlashStatus::Bounds: return "BOUNDS";
        case FlashStatus::Align: return "ALIGN";
        case FlashStatus::Unsupported: return "UNSUPPORTED";
        case FlashStatus::NeedsErase: return "NEEDS_ERASE";
        case FlashStatus::Protected: return "PROTECTED";
        case FlashStatus::Timeout: return "TIMEOUT";
        case FlashStatus::Hardware: return "HARDWARE";
        case FlashStatus::VerifyError: return "VERIFY_ERROR";
        default: return "UNKNOWN";
    }
}

namespace {
constexpr int8_t cs_pin = 5;
constexpr int8_t sck_pin = 18;
constexpr int8_t miso_pin = 19;
constexpr int8_t mosi_pin = 23;
constexpr uint32_t page_size = 256;
constexpr uint32_t sector_size = 4096;
constexpr uint32_t block_size = 65536;
constexpr uint32_t half_block = 32768;
constexpr uint32_t no_address = UINT32_MAX;
using Status = FlashStatus;

/** @brief Описывает проверяемые варианты с 24-битным адресом и общей системой команд. */
struct Chip {
    uint32_t id;
    uint32_t capacity;
};

constexpr Chip chips[] = {
    {0xEF4016, 4U << 20}, {0xEF4017, 8U << 20}, {0xEF4018, 16U << 20},
    {0xEF7016, 4U << 20}, {0xEF7017, 8U << 20}, {0xEF7018, 16U << 20}
};

/** @brief Регистрирует ошибку вне прерывания.
 * @param status Причина. @return Исходный код ошибки. */
Status error(Status status)
{
    #if JOURNAL_SERIAL_DEBUG
        Serial.printf("[FLASH] error=%s (%u)\n", flash_status_name(status), static_cast<unsigned>(status));
    #endif
    return status;
}

/** @brief Драйвер семейства W25Q с проверкой каждой записанной страницы и области стирания. */
class SpiNor final : public FlashPort {
public:
    Status init() override;
    Status get_info(FlashInfo& info) const override;
    Status read(uint64_t offset, uint8_t* data, uint64_t size) override;
    Status write(uint64_t offset, const uint8_t* data, uint64_t size) override;
    Status erase(uint64_t offset, uint64_t size) override;
    Status poll() override;

private:
    Status check(uint64_t offset, uint64_t size) const;
    Status launch();
    Status fail(Status status);
    uint32_t capacity_ = 0;
    uint32_t offset_ = 0;
    uint32_t left_ = 0;
    uint32_t chunk_ = 0;
    uint32_t verified_ = 0;
    uint32_t started_ = 0;
    const uint8_t* source_ = nullptr; // nullptr при стирании.
    uint8_t scratch_[page_size]{};
};

/** @brief Передаёт команду и необязательный адрес под одним CS. Шина свободна между опросами.
 * @param opcode Код команды. @param address Адрес или no_address.
 * @param tx Данные записи или nullptr для чтения. @param rx Приёмник или nullptr.
 * @param size Длина данных. Внутренние вызовы передают буфер нужного размера. */
void command(uint8_t opcode, uint32_t address = no_address, const uint8_t* tx = nullptr,
             uint8_t* rx = nullptr, uint32_t size = 0)
{
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_pin, LOW);
    SPI.transfer(opcode);
    if (address != no_address) {
        SPI.transfer(address >> 16);
        SPI.transfer(address >> 8);
        SPI.transfer(address);
    }
    for (uint32_t i = 0; i < size; ++i) {
        const uint8_t value = SPI.transfer(tx ? tx[i] : 0xFF);
        if (rx) {
            rx[i] = value;
        }
    }
    digitalWrite(cs_pin, HIGH);
    SPI.endTransaction();
}

/** @brief Читает первый регистр состояния. @return Биты BUSY, WEL и защиты. */
uint8_t read_status()
{
    uint8_t value = 0;
    command(0x05, no_address, nullptr, &value, 1);
    return value;
}

/** @brief Проверяет BUSY и JEDEC ID до разрешения команд изменения памяти.
 * @return Busy при незавершённой операции, Unsupported для неизвестной модели. */
Status SpiNor::init()
{
    if (left_) {
        return Status::Busy;
    }
    capacity_ = 0;
    pinMode(cs_pin, OUTPUT);
    digitalWrite(cs_pin, HIGH);
    if (!SPI.begin(sck_pin, miso_pin, mosi_pin, cs_pin)) {
        return error(Status::Hardware);
    }
    const uint8_t state = read_status();
    if (state == 0xFF) {
        return error(Status::Hardware);
    }
    if (state & 1U) {
        return Status::Busy;
    }
    uint8_t bytes[3]{};
    command(0x9F, no_address, nullptr, bytes, sizeof(bytes));
    const uint32_t id = (uint32_t(bytes[0]) << 16) | (uint32_t(bytes[1]) << 8) | bytes[2];
    #if JOURNAL_SERIAL_DEBUG
        Serial.printf("[FLASH] JEDEC=%06lX\n", static_cast<unsigned long>(id));
    #endif
    if (!id || id == 0xFFFFFF) {
        return error(Status::Hardware);
    }
    for (const Chip& chip : chips) {
        if (chip.id == id) {
            capacity_ = chip.capacity;
            return Status::Ok;
        }
    }
    return error(Status::Unsupported);
}

/** @brief Возвращает параметры распознанной памяти.
 * @param info Геометрия. @return Статус инициализации. */
Status SpiNor::get_info(FlashInfo& info) const
{
    if (!capacity_) {
        return error(Status::NotReady);
    }
    info = {capacity_, page_size, sector_size, 0xFF};
    return Status::Ok;
}

/** @brief Проверяет диапазон без сложения с возможным переполнением.
 * @param offset Смещение. @param size Размер. @return Допуск к операции. */
Status SpiNor::check(uint64_t offset, uint64_t size) const
{
    if (!capacity_) return error(Status::NotReady);
    if (left_) return Status::Busy;
    if (!size) return error(Status::InvalidArgument);
    if (offset >= capacity_ || size > capacity_ - offset) return error(Status::Bounds);
    return Status::Ok;
}

/** @brief Читает байты без ограничений на выравнивание.
 * @param offset Смещение. @param data Приёмник. @param size Длина. @return Статус. */
Status SpiNor::read(uint64_t offset, uint8_t* data, uint64_t size)
{
    if (!data) return error(Status::InvalidArgument);
    const Status result = check(offset, size);
    if (result != Status::Ok) return result;
    command(0x03, static_cast<uint32_t>(offset), nullptr, data, static_cast<uint32_t>(size));
    return Status::Ok;
}

/** @brief Запускает запись с разбиением на страницы.
 * @param offset Смещение. @param data Источник. @param size Длина. @return Статус запуска. */
Status SpiNor::write(uint64_t offset, const uint8_t* data, uint64_t size)
{
    if (!data) return error(Status::InvalidArgument);
    const Status result = check(offset, size);
    if (result != Status::Ok) return result;
    offset_ = static_cast<uint32_t>(offset);
    source_ = data;
    left_ = static_cast<uint32_t>(size);
    return launch();
}

/** @brief Стирает только явно заданные полные секторы.
 * @param offset Смещение. @param size Длина. @return Статус запуска. */
Status SpiNor::erase(uint64_t offset, uint64_t size)
{
    const Status result = check(offset, size);
    if (result != Status::Ok) return result;
    if (offset % sector_size || size % sector_size) return error(Status::Align);
    offset_ = static_cast<uint32_t>(offset);
    source_ = nullptr;
    left_ = static_cast<uint32_t>(size);
    return launch();
}

/** @brief Прекращает операцию. После аппаратного отказа нужна повторная идентификация.
 * @param status Причина. @return Код отказа. */
Status SpiNor::fail(Status status)
{
    left_ = 0;
    source_ = nullptr;
    if (status != Status::NeedsErase && status != Status::Protected) capacity_ = 0;
    return error(status);
}

/** @brief Выбирает одну страницу или самый крупный выровненный блок внутри запроса.
 * Проверяет допустимость переходов битов и разрешение записи WEL перед командой.
 * @return Started или причина отказа. */
Status SpiNor::launch()
{
    uint8_t opcode = 0x02;
    verified_ = 0;
    if (source_) {
        const uint32_t room = page_size - offset_ % page_size;
        chunk_ = left_ < room ? left_ : room;
        command(0x03, offset_, nullptr, scratch_, chunk_);
        for (uint32_t i = 0; i < chunk_; ++i) {
            if ((scratch_[i] & source_[i]) != source_[i]) return fail(Status::NeedsErase);
        }
    } else if (left_ >= block_size && offset_ % block_size == 0) {
        opcode = 0xD8;
        chunk_ = block_size;
    } else if (left_ >= half_block && offset_ % half_block == 0) {
        opcode = 0x52;
        chunk_ = half_block;
    } else {
        opcode = 0x20;
        chunk_ = sector_size;
    }

    command(0x06);
    const uint8_t state = read_status();
    if (state == 0xFF || (state & 1U)) return fail(Status::Hardware);
    if (!(state & 2U)) return fail(Status::Protected);
    command(opcode, offset_, source_, nullptr, source_ ? chunk_ : 0);
    started_ = millis();
    return Status::Started;
}

/** @brief За вызов проверяет BUSY и не более страницы результата.
 * После подтверждения блока продолжает запрос со следующего адреса.
 * @return Busy, Ok или ошибка текущего запроса. */
Status SpiNor::poll()
{
    if (!capacity_) return error(Status::NotReady);
    if (!left_) return Status::Ok;
    if (!verified_) {
        const uint8_t state = read_status();
        if (state == 0xFF) return fail(Status::Hardware);
        if (state & 1U) {
            const uint32_t timeout_ms = source_ ? 20U : 5000U;
            if (millis() - started_ >= timeout_ms) return fail(Status::Timeout);
            return Status::Busy;
        }
        if (state & 2U) {
            command(0x04);
            return fail(Status::Protected);
        }
    }
    const uint32_t remaining = chunk_ - verified_;
    const uint32_t size = remaining < page_size ? remaining : page_size;
    command(0x03, offset_ + verified_, nullptr, scratch_, size);
    for (uint32_t i = 0; i < size; ++i) {
        const uint8_t expected = source_ ? source_[verified_ + i] : 0xFF;
        if (scratch_[i] != expected) return fail(Status::VerifyError);
    }
    verified_ += size;
    if (verified_ < chunk_) return Status::Busy;
    left_ -= chunk_;
    offset_ += chunk_;
    if (!left_) {
        source_ = nullptr;
        return Status::Ok;
    }
    if (source_) source_ += chunk_;
    const Status result = launch();
    return result == Status::Started ? Status::Busy : result;
}
} // namespace

/** @brief Возвращает единственный экземпляр внешней памяти платы.
 * @return Интерфейс без зависимости от SPI и конкретного производителя. */
FlashPort& flash_port()
{
    static SpiNor device;
    return device;
}
