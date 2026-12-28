#pragma once
#include <stdint.h>

class FlashPort;
enum class FlashStatus : uint8_t;
using JournalTimeSetter = bool (*)(uint32_t);

enum class JournalStatus : uint8_t {
    Ok, Started, Busy, NotReady, InvalidArgument, Unsupported, Unavailable, StorageError
};

enum class EventCode : uint8_t {
    WorkStart = 1, WorkEnd, PowerOff, PowerOn, CaseOpen, Overload, LowBattery,
    SessionStart = 10, SessionEnd, SettingsChanged, Cleared, Microcycles = 15
};

/** @brief Данные события. Токи заданы в сотых долях ампера, энергия в Вт·ч. */
struct JournalEvent {
    EventCode code{};
    uint32_t duration_s = 0;
    uint16_t rms_ca = 0;
    uint16_t peak_ca = 0;
    uint32_t energy_wh = 0;
    uint8_t extra[3]{};
    // Снимок принадлежности события.
    uint8_t object_id = 0;
    uint8_t tool_id = 0;
};

/** @brief Кадр журнала в формате выгрузки, включая CRC32. */
struct JournalRecord {
    uint8_t bytes[34]{};
};
static_assert(sizeof(JournalRecord) == 34, "Journal record size");

/** @brief Статистика подтверждённых записей, доступная без чтения Flash. */
struct JournalStats {
    uint32_t count = 0;
    uint32_t oldest_id = 0;
    uint32_t newest_id = 0;
    uint32_t damaged = 0;
};

/** @brief Позиция последовательного чтения в пределах исходного архива. */
struct JournalCursor {
    uint32_t slot = 0, slots_left = 0, oldest_id = 0, remaining = 0;
};

/** @brief Кольцевой журнал. Все вызовы выполняются из одного основного цикла. */
class Journal {
public:
    /** @brief Использует порт платы и часы регистратора. */
    Journal();
    /** @brief Подключает сменные источники памяти и времени.
     * @param storage Хранилище журнала. @param clock Источник UTC. */
    Journal(FlashPort& storage, uint32_t (*clock)());
    Journal(FlashPort& storage, uint32_t (*clock)(), JournalTimeSetter time_setter);
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;

    /** @brief Запускает восстановление. @return Started или ошибка. */
    JournalStatus init();
    /** @brief Выполняет шаг работы. @return Busy до завершения, Ok при простое или ошибка. */
    JournalStatus task();
    /** @brief Проверяет завершение текущей операции журнала.
     * @return true, если журнал готов принимать следующую операцию. */
    bool ready() const;
    /** @brief Принимает копию события и фиксирует время.
     * @param event Данные события.
     * @param defer Разрешить очередь при восстановлении и стирании сектора.
     * @return Started при приёме, Busy для повтора. */
    JournalStatus write(const JournalEvent& event, bool defer = false);
    /** @brief Стирает журнал и создаёт событие 0x0D.
     * @param reset_id Начать с единицы. @return Статус запуска. */
    JournalStatus clear(bool reset_id = false);
    /** @brief Обновляет время через порт часов, скрытый от приложения.
     * @param unix_time Новое время UTC. @return Статус операции. */
    JournalStatus update_time(uint32_t unix_time);
    /** @brief Возвращает снимок статистики. @return Подтверждённые границы. */
    JournalStats get_stats() const { return stats_; }
    /** @brief Счётчик подтверждений за время работы журнала. @return Число записанных микроциклов. */
    uint32_t saved_microcycles() const { return saved_microcycles_; }
    /** @brief Фиксирует границы выгрузки. @param cursor Начало архива.
     * @return Busy до завершения восстановления и записи. */
    JournalStatus begin_read(JournalCursor& cursor) const;
    /** @brief Проверяет одну ячейку. @param cursor Позиция. @param out Проверенный кадр.
     * @return Busy для повтора, Unavailable при вытеснении данных. */
    JournalStatus read_next(JournalCursor& cursor, JournalRecord& out);
    /** @brief Читает запись. @param id Номер. @param out Приёмник. @return Статус. */
    JournalStatus read_by_id(uint32_t id, JournalRecord& out);
    /** @brief Читает от указанного ID или от старейшей записи при нуле.
     * @param id Начало. @param out Массив. @param capacity Вместимость в записях.
     * @param count Получено записей. @return Статус чтения. */
    JournalStatus read_batch(uint32_t id, JournalRecord* out, uint32_t capacity, uint32_t& count);
    /** @brief Читает до восьми последних записей в хронологическом порядке.
     * @param out Массив. @param capacity Вместимость. @param count Получено записей.
     * @return Статус чтения. */
    JournalStatus read_latest(JournalRecord* out, uint32_t capacity, uint32_t& count);

private:
    enum class Step { Offline, FormatCheck, FormatErase, Scan, Recover, Mark, Idle, Inspect, Erase, FindOldest, Ready, Program, Clear };
    /** @brief Вычисляет адрес ячейки с учётом остатка сектора.
     * @param slot Номер ячейки. @return Адрес Flash. */
    uint64_t address(uint32_t slot) const;
    uint32_t erase_size_ = 0;
    uint64_t total_size_ = 0, format_offset_ = 0;
    JournalStatus failure(FlashStatus status);
    JournalStatus scan();
    JournalStatus advance();
    JournalStatus locate(uint32_t id, uint32_t& slot);
    JournalStatus fetch(uint32_t slot, JournalRecord& record);
    FlashPort& flash_;
    uint32_t (*clock_)();
    JournalTimeSetter time_setter_ = nullptr;
    Step step_ = Step::Offline;
    JournalStats stats_{};
    uint32_t saved_microcycles_ = 0;
    uint32_t slots_ = 0, sector_ = 0;
    uint32_t oldest_ = 0, newest_ = 0, head_ = 0, cursor_ = 0;
    uint32_t retired_ = 0, bad_ = 0;
    static constexpr uint8_t queue_size = 8;
    JournalRecord queue_[queue_size]{};
    uint8_t front_ = 0, pending_ = 0;
    JournalRecord marker_{};
};
