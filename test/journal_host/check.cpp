#include "journal/journal.h"
#include "portable/flash_port.h"
#include "portable/rtc_port.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using S = FlashStatus;
using J = JournalStatus;
uint32_t clock_ms = 0;
/** @brief Возвращает фиксированное тестовое UTC. @return Время события. */
uint32_t test_now() { return 1798020000U + clock_ms / 1000U; }

/** @brief Три сектора по 16 записей. Буфер записи читается только при poll. */
class Memory final : public FlashPort {
public:
    uint8_t bytes[1680];
    const uint8_t* source = nullptr;
    unsigned start = 0, length = 0;
    bool broken = false;

    /** @brief Начинает с чистой NOR. */
    Memory() { std::memset(bytes, 255, sizeof(bytes)); }
    /** @brief Подключает память. @return Готовность. */
    S init() override { return length ? S::Busy : S::Ok; }
    /** @brief Возвращает геометрию модели. @param info Приёмник. @return Успех. */
    S get_info(FlashInfo& info) const override {
        info = {sizeof(bytes), 256, 560, 255};
        return S::Ok;
    }
    /** @brief Копирует данные. @param a Адрес. @param p Буфер. @param n Длина. @return Статус. */
    S read(uint64_t a, uint8_t* p, uint64_t n) override {
        assert(p && a < sizeof(bytes) && n <= sizeof(bytes) - a);
        if (length) return S::Busy;
        std::memcpy(p, bytes + a, n);
        return S::Ok;
    }
    /** @brief Запоминает источник. @param a Адрес. @param p Буфер. @param n Длина. @return Статус. */
    S write(uint64_t a, const uint8_t* p, uint64_t n) override {
        assert(!length && p && n == 34 && a + n <= sizeof(bytes));
        assert(a / 560 == (a + n - 1) / 560);
        start = a;
        source = p;
        length = n;
        return S::Started;
    }
    /** @brief Планирует очистку. @param a Адрес. @param n Размер. @return Статус. */
    S erase(uint64_t a, uint64_t n) override {
        assert(!length && a % 560 == 0 && n % 560 == 0 && a + n <= sizeof(bytes));
        start = a;
        source = nullptr;
        length = n;
        return S::Started;
    }
    /** @brief Применяет только часть операции при имитации отключения.
     * @param n Число изменяемых байт. */
    void commit(unsigned n) {
        assert(n <= length);
        for (unsigned i = 0; i < n; ++i) {
            uint8_t& b = bytes[start + i];
            if (source) assert((b & source[i]) == source[i]);
            b = source ? source[i] : 255;
        }
        length = 0;
        source = nullptr;
    }
    /** @brief Подтверждает операцию или возвращает ошибку. @return Статус. */
    S poll() override {
        assert(length);
        commit(broken ? 0 : length);
        return broken ? S::Hardware : S::Ok;
    }
};

Memory memory;
/** @brief Подменяет порт платы. @return Модель NOR. */
FlashPort& flash_port() { return memory; }

/** @brief Ограничивает число шагов для обнаружения зависания. @param j Журнал. */
void drain(Journal& j)
{
    for (unsigned i = 0; i < 2048; ++i) {
        const J status = j.task();
        if (status == J::Ok) return;
        assert(status == J::Busy);
    }
    assert(false);
}

/** @brief Запускает восстановление. @param j Журнал. */
void boot(Journal& j)
{
    assert(j.init() == J::Started);
    drain(j);
}

/** @brief Сравнивает все поля и обе CRC с разделом 6. */
void examples()
{
    Journal j(memory, test_now);
    boot(j);
    JournalRecord r;
    assert(j.read_by_id(42, r) == J::Unavailable);
    JournalEvent e;
    assert(j.write(e) == J::InvalidArgument);
    e.code = EventCode::PowerOn;
    for (unsigned id = 1; id < 42; ++id) {
        assert(j.write(e) == J::Started);
        drain(j);
    }
    clock_ms = 600000;
    e.code = EventCode::WorkEnd;
    e.duration_s = 300;
    e.rms_ca = 1234;
    e.peak_ca = 2500;
    e.energy_wh = 1250;
    e.object_id = 5;
    e.tool_id = 9;
    assert(j.write(e) == J::Started);
    clock_ms = 900000;
    e.code = EventCode::WorkStart;
    e.rms_ca = 1180;
    assert(j.write(e) == J::Started);
    clock_ms += 1000;
    assert(j.get_stats().count == 41);
    drain(j);
    const uint8_t expected[] = {
        42,0,0,0,2,0,0,0xF8,0x9D,0x2B,0x6B,0x2C,1,0,0,0xD2,
        4,0xC4,9,0xE2,4,0,0,0,1,0,0,0,5,9,121,19,74,216,
        43,0,0,0,1,0,0,0x24,0x9F,0x2B,0x6B,0,0,0,0,0x9C,
        4,0,0,0,0,0,0,0,1,0,0,0,5,9,157,118,54,15
    };
    for (unsigned i = 0; i < sizeof(expected); ++i) {
        if (memory.bytes[2 * 560 + 9 * 34 + i] != expected[i])
            std::fprintf(stderr, "byte %u: actual=%u expected=%u\n", i,
                         memory.bytes[2 * 560 + 9 * 34 + i], expected[i]);
    }
    assert(!std::memcmp(memory.bytes + 2 * 560 + 9 * 34, expected, sizeof(expected)));
    for (unsigned sector = 0; sector < 3; ++sector)
        for (unsigned i = 544; i < 560; ++i) assert(memory.bytes[sector * 560 + i] == 255);
}

/** @brief Проверяет очередь, обрыв стирания, границу кольца и поиск через битые ячейки. */
void ring()
{
    Journal j;
    boot(j);
    JournalEvent e;
    e.code = EventCode::PowerOff;
    for (int i = 0; i < 8; ++i) assert(j.write(e) == J::Started);
    assert(j.write(e) == J::Busy && j.clear() == J::Busy);
    while (!memory.length || memory.source) assert(j.task() == J::Busy);
    assert(j.write(e) == J::Busy);
    JournalRecord data[48];
    assert(j.read_by_id(42, data[0]) == J::Busy);
    memory.commit(42);
    Journal recovered;
    boot(recovered);
    assert(recovered.get_stats().newest_id == 48);
    for (unsigned id = 49; id <= 102; ++id) {
        assert(recovered.write(e) == J::Started);
        drain(recovered);
        assert(recovered.get_stats().newest_id == id);
    }
    memory.bytes[560 + 4 * 34 + 2] ^= 1;
    Journal scan;
    boot(scan);
    assert(scan.get_stats().oldest_id == 65 && scan.get_stats().damaged == 1);
    uint32_t n = 0;
    assert(scan.read_batch(0, data, 48, n) == J::Ok && n == 37);
    for (unsigned i = 0; i < n; ++i) {
        const unsigned id = 65 + i + (i >= 4);
        assert(data[i].bytes[0] == id && scan.read_by_id(id, data[i]) == J::Ok);
    }
    assert(scan.read_by_id(69, data[0]) == J::Unavailable);
    assert(scan.read_by_id(64, data[0]) == J::Unavailable);
    assert(scan.read_latest(data, 48, n) == J::Ok && n == 8);
    assert(data[0].bytes[0] == 95 && data[7].bytes[0] == 102);
    assert(scan.clear() == J::Started);
    drain(scan);
    assert(scan.read_by_id(103, data[0]) == J::Ok && data[0].bytes[4] == 13);
    assert(scan.clear(true) == J::Started);
    drain(scan);
    assert(scan.get_stats().count == 1 && scan.get_stats().oldest_id == 1);
}

/** @brief Проверяет обрыв записи, нулевой маркер, переход ID и сбой порта. */
void recovery()
{
    Journal j;
    boot(j);
    JournalEvent e;
    e.code = EventCode::CaseOpen;
    assert(j.write(e) == J::Started);
    while (!memory.length) assert(j.task() == J::Busy);
    memory.commit(12);
    Journal recovered;
    boot(recovered);
    assert(recovered.get_stats().damaged == 1);
    for (unsigned i = 34; i < 68; ++i) assert(memory.bytes[i] == 0);
    assert(recovered.write(e) == J::Started);
    drain(recovered);
    assert(memory.bytes[68] == 2);

    memory = Memory{};
    const uint8_t last[] = {254,255,255,255,3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,170,34,148,250};
    std::memcpy(memory.bytes, last, sizeof(last));
    Journal wrap;
    boot(wrap);
    assert(wrap.get_stats().newest_id == UINT32_MAX - 1);
    assert(wrap.write(e) == J::Started);
    drain(wrap);
    Journal again;
    boot(again);
    assert(again.get_stats().newest_id == 1 && again.get_stats().oldest_id == UINT32_MAX - 1);
    memory.broken = true;
    assert(again.write(e) == J::Started);
    assert(again.task() == J::Busy && again.task() == J::StorageError);
    assert(again.get_stats().newest_id == 1);
}

/** @brief Проверяет очистку старого архива и сохранение ожидающих событий. @return Ничего. */
void legacy()
{
    memory = Memory{};
    const uint8_t old[] = {254,255,255,255,3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,175,204,232,30};
    memcpy(memory.bytes, old, sizeof(old));
    Journal j;
    assert(j.init() == J::Started);
    JournalEvent event;
    event.code = EventCode::PowerOn;
    event.object_id = 6;
    event.tool_id = 5;
    assert(j.write(event, true) == J::Started);
    assert(j.task() == J::Busy);
    assert(memory.length == sizeof(memory.bytes) && !memory.source);
    event.code = EventCode::SessionStart;
    assert(j.write(event) == J::Busy);
    assert(j.write(event, true) == J::Started);
    drain(j);
    JournalRecord record;
    assert(j.get_stats().count == 2);
    assert(j.read_by_id(2, record) == J::Ok);
    assert(record.bytes[4] == 10 && record.bytes[28] == 6 && record.bytes[29] == 5);
    Journal reboot;
    boot(reboot);
    assert(reboot.get_stats().count == 2);
    assert(reboot.read_by_id(2, record) == J::Ok);
    assert(record.bytes[28] == 6 && record.bytes[29] == 5);
}

/** @brief Выполняет проверки без платы. @return Ноль при успехе. */
int main()
{
    examples();
    ring();
    recovery();
    legacy();
    std::puts("Journal OK");
}
