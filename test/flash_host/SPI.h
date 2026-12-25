#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>

constexpr int MSBFIRST = 1, SPI_MODE0 = 0;
/** @brief Заглушка параметров SPI. */
struct SPISettings {
    /** @brief Принимает частоту, порядок битов и режим. */
    SPISettings(int, int, int) {}
};

/** @brief Модель SPI NOR для теста команд, границ страниц, WEL и BUSY. */
struct FakeSpi {
    uint8_t bytes[1U << 24];
    uint32_t id = 0xEF4017;
    bool writable = true;
    bool enabled = false;
    bool busy = false;
    uint8_t op = 0;
    uint32_t pos = 0;
    uint32_t address = 0;
    unsigned writes = 0;
    unsigned erases = 0;

    /** @brief Проверяет распиновку платы. @return Результат проверки. */
    bool begin(int sck, int miso, int mosi, int cs) {
        return sck == 18 && miso == 19 && mosi == 23 && cs == 5;
    }
    /** @brief Начинает новую команду. */
    void beginTransaction(SPISettings) { pos = address = 0; }

    /** @brief Разбирает команду, затем адрес и данные.
     * @param value Байт MOSI. @return Байт MISO. */
    uint8_t transfer(uint8_t value) {
        if (pos++ == 0) {
            op = value;
            assert(!busy || op == 0x05);
            return 0;
        }
        if (op == 0x05) return (enabled ? 2 : 0) | (busy ? 1 : 0);
        if (op == 0x9F) return id >> (8 * (4 - pos));
        if (pos <= 4) {
            address = (address << 8) | value;
            return 0;
        }
        assert(address < sizeof(bytes));
        if (op == 0x03) return bytes[address++];
        assert(op == 0x02 && enabled);
        bytes[address] &= value;
        address = (address & ~255U) | ((address + 1U) & 255U);
        return 0;
    }

    /** @brief На завершении транзакции выполняет стирание или запускает BUSY. */
    void endTransaction() {
        if (op == 0x06) enabled = writable;
        if (op == 0x04) enabled = false;
        const unsigned size = op == 0x20 ? 4096 : op == 0x52 ? 32768 : op == 0xD8 ? 65536 : 0;
        if (size) {
            assert(enabled && address % size == 0 && address <= sizeof(bytes) - size);
            std::memset(bytes + address, 0xFF, size);
            ++erases;
        }
        if (op == 0x02) ++writes;
        if (size || op == 0x02) {
            enabled = false;
            busy = true;
        }
    }
};
extern FakeSpi SPI;
