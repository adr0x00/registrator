#include "journal.h"
#include "portable/flash_port.h"
#include "portable/rtc_port.h"
#include <string.h>

#ifndef JOURNAL_SERIAL_DEBUG
    #define JOURNAL_SERIAL_DEBUG 0
#endif
#if JOURNAL_SERIAL_DEBUG
    #include <Arduino.h>
#endif

namespace {
using Result = JournalStatus;
constexpr uint32_t width = sizeof(JournalRecord);
constexpr uint32_t last_id = UINT32_MAX - 1;

/** @brief Пропускает оба служебных ID. @param id Текущий номер. @return Следующий номер. */
uint32_t next_id(uint32_t id)
{
    return id == last_id ? 1 : id + 1;
}

/** @brief Сравнивает ID кольца короче половины диапазона номеров.
 * @param a Проверяемый ID. @param b Опорный ID. @return true для более нового ID. */
bool newer(uint32_t a, uint32_t b)
{
    return a != b && a - b < 0x80000000U;
}

/** @brief Пишет младшие байты поля в пределах кадра.
 * @param record Кадр. @param offset Смещение. @param value Значение. @param size Длина. */
void put(JournalRecord& record, unsigned offset, uint32_t value, unsigned size = 4)
{
    for (unsigned i = 0; i < size; ++i) {
        record.bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
    }
}

/** @brief Декодирует поле без невыравненного доступа.
 * @param record Кадр. @param offset Смещение. @return Значение LE32. */
uint32_t get(const JournalRecord& record, unsigned offset = 0)
{
    const auto* p = record.bytes + offset;
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

/** @brief Считает CRC32/IEEE.
 * @param record Кадр. @param length Длина до CRC. @return Контрольная сумма. */
uint32_t crc32(const JournalRecord& record, unsigned length = 30)
{
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < length; ++i) {
        crc ^= record.bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
        }
    }
    return ~crc;
}

/** @brief Проверяет маркер целиком, включая область CRC.
 * @param record Кадр. @param value Значение байта. @return Совпадение всех байтов. */
bool filled(const JournalRecord& record, uint8_t value)
{
    for (uint8_t byte : record.bytes) {
        if (byte != value) return false;
    }
    return true;
}

/** @brief Проверяет ID и CRC. @param record Кадр. @return Достоверность записи. */
bool valid(const JournalRecord& record)
{
    return get(record) != 0 && get(record) != UINT32_MAX && get(record, 30) == crc32(record);
}

/** @brief Заполняет только поля, определённые для конкретного события в разделе 3.
 * @param event Событие. @param id Номер. @param time Время UTC.
 * @param out Кадр в очереди. @return false для неизвестного события. */
bool encode(const JournalEvent& event, uint32_t id, uint32_t time, JournalRecord& out)
{
    out = JournalRecord{};
    put(out, 0, id);
    out.bytes[4] = static_cast<uint8_t>(event.code);
    put(out, 7, time);
    out.bytes[24] = 1; // Версия ВПО 0.1, флаги пока зарезервированы.
    switch (event.code) {
        case EventCode::WorkStart:
            put(out, 15, event.rms_ca, 2);
            break;
        case EventCode::WorkEnd:
        case EventCode::Microcycles:
            put(out, 11, event.duration_s);
            put(out, 15, event.rms_ca, 2);
            put(out, 17, event.peak_ca, 2);
            if (event.code == EventCode::WorkEnd) put(out, 19, event.energy_wh);
            else memcpy(out.bytes + 25, event.extra, 2);
            break;
        case EventCode::PowerOn:
        case EventCode::CaseOpen:
        case EventCode::Overload:
        case EventCode::SessionEnd:
            put(out, 11, event.duration_s);
            if (event.code == EventCode::Overload) put(out, 17, event.peak_ca, 2);
            if (event.code == EventCode::SessionEnd) memcpy(out.bytes + 25, event.extra, 3);
            break;
        case EventCode::LowBattery:
        case EventCode::SessionStart:
        case EventCode::SettingsChanged:
            memcpy(out.bytes + 25, event.extra, event.code == EventCode::LowBattery ? 2 : 3);
            break;
        case EventCode::PowerOff:
        case EventCode::Cleared:
            break;
        default: return false;
    }
    out.bytes[28] = event.object_id;
    out.bytes[29] = event.tool_id;
    put(out, 30, crc32(out));
    return true;
}
} // namespace

/** @brief Подключает штатные порты платы. */
Journal::Journal() : Journal(flash_port(), rtc_now, rtc_port_set_unix) {}

/** @brief Сохраняет зависимости. @param storage Хранилище. @param clock Источник UTC. */
Journal::Journal(FlashPort& storage, uint32_t (*clock)())
    : Journal(storage, clock, nullptr) {}

/** @brief Сохраняет зависимости журнала и порт установки времени.
 * @param storage Хранилище. @param clock Источник UTC. @param time_setter Порт RTC. */
Journal::Journal(FlashPort& storage, uint32_t (*clock)(), JournalTimeSetter time_setter)
    : flash_(storage), clock_(clock), time_setter_(time_setter) {}

/** @brief Останавливает журнал до повторного init при отказе носителя.
 * @param status Ответ порта. @return Статус журнала. */
Result Journal::failure(FlashStatus status)
{
    if (status == FlashStatus::Busy) return Result::Busy;
    #if JOURNAL_SERIAL_DEBUG
        Serial.printf("[JOURNAL] Flash: %s\n", flash_status_name(status));
    #endif
    step_ = Step::Offline;
    return Result::StorageError;
}

/** @brief Получает геометрию, затем передаёт восстановление основному циклу.
 * @return Started при начале сканирования. */
Result Journal::init()
{
    if (!clock_) return Result::InvalidArgument;
    if (step_ != Step::Offline) return Result::Busy;
    FlashInfo info{};
    auto status = flash_.init();
    if (status != FlashStatus::Ok) return failure(status);
    status = flash_.get_info(info);
    if (status != FlashStatus::Ok) return failure(status);
    if (!info.erase_size || !info.page_size || info.erased_value != 0xFF ||
        info.erase_size < width || info.total_size % info.erase_size ||
        info.total_size / info.erase_size < 2) return Result::Unsupported;
    sector_ = info.erase_size / width;
    erase_size_ = info.erase_size;
    total_size_ = info.total_size;
    if (total_size_ / erase_size_ > UINT32_MAX / sector_) return Result::Unsupported;
    slots_ = (total_size_ / erase_size_) * sector_;
    format_offset_ = 0;
    stats_ = JournalStats{};
    front_ = pending_ = 0;
    cursor_ = oldest_ = newest_ = head_ = 0;
    step_ = Step::FormatCheck;
    return Result::Started;
}

/** @brief Проверяет до восьми ячеек за проход для точного подсчёта ошибок CRC.
 * @return Busy до окончания восстановления. */
Result Journal::scan()
{
    JournalRecord records[8];
    const uint32_t left = sector_ - cursor_ % sector_;
    const uint32_t n = left < 8 ? left : 8;
    const auto status = flash_.read(address(cursor_), reinterpret_cast<uint8_t*>(records), n * width);
    if (status != FlashStatus::Ok) return failure(status);
    for (uint32_t i = 0; i < n; ++i, ++cursor_) {
        const auto& r = records[i];
        if (filled(r, 0xFF)) continue;
        if (!valid(r)) {
            ++stats_.damaged;
            continue;
        }
        const uint32_t id = get(r);
        if (!stats_.count || newer(id, stats_.newest_id)) {
            newest_ = cursor_;
            stats_.newest_id = id;
        }
        if (!stats_.count || newer(stats_.oldest_id, id)) {
            oldest_ = cursor_;
            stats_.oldest_id = id;
        }
        ++stats_.count;
    }
    if (cursor_ == slots_) {
        head_ = stats_.count ? (newest_ + 1) % slots_ : 0;
        cursor_ = 0;
        step_ = Step::Recover;
    }
    return Result::Busy;
}

/** @brief Фиксирует время сейчас, номер назначает после восстановления границ.
 * @param event Входные данные. @param defer Разрешить отложенную запись.
 * @return Started при копировании в очередь. */
Result Journal::write(const JournalEvent& event, bool defer)
{
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ == Step::Clear || pending_ == queue_size) return Result::Busy;
    // Резерв для завершения работы и потери питания при высокой частоте.
    if (event.code == EventCode::Microcycles && pending_ >= queue_size - 2) return Result::Busy;
    if (!defer && (step_ == Step::FormatCheck || step_ == Step::FormatErase || step_ == Step::Scan || step_ == Step::Recover ||
                   step_ == Step::Mark || step_ == Step::Erase)) return Result::Busy;
    if (event.code == EventCode::Cleared) return Result::InvalidArgument;
    const unsigned tail = (front_ + pending_) % queue_size;
    if (!encode(event, 0, clock_(), queue_[tail])) return Result::InvalidArgument;
    ++pending_;
    return Result::Started;
}

/** @brief Принимает явную очистку только для свободного журнала.
 * @param reset_id Сброс нумерации. @return Статус запуска. */
Result Journal::clear(bool reset_id)
{
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle || pending_) return Result::Busy;
    JournalEvent event;
    event.code = EventCode::Cleared;
    encode(event, reset_id ? 1 : next_id(stats_.newest_id), clock_(), queue_[0]);
    const auto status = flash_.erase(0, total_size_);
    if (status != FlashStatus::Started) return failure(status);
    front_ = 0;
    pending_ = 1;
    step_ = Step::Clear;
    return Result::Started;
}

/** @brief Передаёт новое время в скрытый порт RTC только в состоянии покоя.
 * @param unix_time Новое время UTC. @return Статус синхронизации. */
Result Journal::update_time(uint32_t unix_time)
{
    if (!unix_time) return Result::InvalidArgument;
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle || pending_) return Result::Busy;
    if (!time_setter_) return Result::Unsupported;
    return time_setter_(unix_time) ? Result::Ok : Result::InvalidArgument;
}

/** @brief Читает ячейку по внутреннему индексу.
 * @param slot Индекс. @param record Приёмник. @return Статус обмена. */
Result Journal::fetch(uint32_t slot, JournalRecord& record)
{
    if (slot >= slots_) return Result::InvalidArgument;
    const auto status = flash_.read(address(slot), record.bytes, width);
    return status == FlashStatus::Ok ? Result::Ok : failure(status);
}

/** @brief Учитывает неиспользуемый хвост каждого сектора.
 * @param slot Номер ячейки. @return Физический адрес. */
uint64_t Journal::address(uint32_t slot) const
{
    return uint64_t(slot / sector_) * erase_size_ + uint64_t(slot % sector_) * width;
}

/** @brief Обрабатывает один шаг подготовки ячейки между операциями порта.
 * Перед стиранием считает вытесняемые записи, после него ищет начало оставшегося архива.
 * @return Busy при продолжении или Ok после восстановления. */
Result Journal::advance()
{
    JournalRecord record;
    if (step_ == Step::Recover) {
        // На границе кольца старый сектор проверяется только при фактической записи.
        if (head_ % sector_ == 0 && cursor_) {
            step_ = Step::Idle;
            return pending_ ? Result::Busy : Result::Ok;
        }
        const Result result = fetch(head_, record);
        if (result != Result::Ok) return result;
        if (filled(record, 0xFF) || valid(record) ||
            (head_ % sector_ == 0 && stats_.count && oldest_ / sector_ == head_ / sector_)) {
            step_ = Step::Idle;
            return pending_ ? Result::Busy : Result::Ok;
        }
        // Только оборванный хвост помечаем нулями. Остальные повреждения учитываем
        // при сканировании, не меняя произвольные данные дальше по кольцу.
        if (!filled(record, 0) && cursor_ == 0 && stats_.count) {
            const auto status = flash_.write(address(head_), marker_.bytes, width);
            if (status != FlashStatus::Started) return failure(status);
            step_ = Step::Mark;
        } else {
            head_ = (head_ + 1) % slots_;
            ++cursor_;
        }
        return Result::Busy;
    }

    if (step_ == Step::Idle) {
        if (!pending_) return Result::Ok;
        if (head_ % sector_ == 0) {
            cursor_ = retired_ = bad_ = 0;
            step_ = Step::Inspect;
        } else {
            step_ = Step::Ready;
        }
    }
    if (step_ == Step::Inspect) {
        const Result result = fetch(head_ + cursor_, record);
        if (result != Result::Ok) return result;
        if (valid(record)) ++retired_;
        else if (!filled(record, 0xFF)) ++bad_;
        if (++cursor_ < sector_) return Result::Busy;
        if (!retired_ && !bad_) {
            step_ = Step::Ready;
            return Result::Busy;
        }
        // Не стираем сектор с последней достоверной записью при нарушенной разметке.
        if (retired_ > stats_.count || bad_ > stats_.damaged ||
            (stats_.count && newest_ / sector_ == head_ / sector_)) {
            return failure(FlashStatus::VerifyError);
        }
        const auto status = flash_.erase(address(head_), erase_size_);
        if (status != FlashStatus::Started) {
            cursor_ = retired_ = bad_ = 0;
            return failure(status);
        }
        step_ = Step::Erase;
        return Result::Busy;
    }
    if (step_ == Step::FindOldest) {
        if (cursor_ >= slots_) return failure(FlashStatus::VerifyError);
        const uint32_t slot = (head_ + cursor_) % slots_;
        const Result result = fetch(slot, record);
        if (result != Result::Ok) return result;
        ++cursor_;
        if (valid(record)) {
            oldest_ = slot;
            stats_.oldest_id = get(record);
            stats_.count -= retired_;
            stats_.damaged -= bad_;
            step_ = Step::Ready;
        }
        return Result::Busy;
    }
    if (step_ == Step::Ready) {
        const Result result = fetch(head_, record);
        if (result != Result::Ok) return result;
        if (!filled(record, 0xFF)) {
            if (valid(record)) return failure(FlashStatus::VerifyError);
            head_ = (head_ + 1) % slots_;
            step_ = Step::Idle;
            return Result::Busy;
        }
        auto& frame = queue_[front_];
        if (!get(frame)) {
            put(frame, 0, next_id(stats_.newest_id));
            put(frame, 30, crc32(frame));
        }
        const auto status = flash_.write(address(head_), frame.bytes, width);
        if (status != FlashStatus::Started) return failure(status);
        step_ = Step::Program;
    }
    return Result::Busy;
}

/** @brief Завершает только подтверждённые операции, не ожидая готовности в цикле.
 * @return Ok в простое, Busy при незавершённых запросах или причина отказа. */
Result Journal::task()
{
    if (step_ == Step::Offline) return Result::NotReady;
    // Старый архив разрешено удалить при переходе на 34 байта; очередь сохраняем.
    if (step_ == Step::FormatCheck) {
        for (unsigned i = 0; i < 8 && format_offset_ + 32 <= total_size_; ++i) {
            JournalRecord old{};
            const auto result = flash_.read(format_offset_, old.bytes, 32);
            if (result != FlashStatus::Ok) return failure(result);
            if (get(old) && get(old) != UINT32_MAX && get(old, 28) == crc32(old, 28)) {
                const auto erase_status = flash_.erase(0, total_size_);
                if (erase_status != FlashStatus::Started) return failure(erase_status);
                step_ = Step::FormatErase;
                #if JOURNAL_SERIAL_DEBUG
                    Serial.println("[JOURNAL] Old format: erasing archive for 34-byte records");
                #endif
                return Result::Busy;
            }
            format_offset_ += 32;
        }
        if (format_offset_ + 32 > total_size_) step_ = Step::Scan;
        return Result::Busy;
    }
    if (step_ == Step::Scan) return scan();
    if (step_ != Step::Program && step_ != Step::Erase && step_ != Step::Mark &&
        step_ != Step::Clear && step_ != Step::FormatErase) return advance();

    const auto status = flash_.poll();
    if (status != FlashStatus::Ok) return failure(status);
    if (step_ == Step::FormatErase) {
        stats_ = JournalStats{};
        head_ = oldest_ = newest_ = cursor_ = 0;
        // События, принятые до и во время очистки, получат новые ID при записи.
        step_ = Step::Idle;
        #if JOURNAL_SERIAL_DEBUG
            Serial.println("[JOURNAL] New format ready; saving queued events");
        #endif
    } else if (step_ == Step::Mark) {
        head_ = (head_ + 1) % slots_;
        ++cursor_;
        step_ = Step::Recover;
    } else if (step_ == Step::Clear) {
        stats_ = JournalStats{};
        head_ = 0;
        step_ = Step::Ready;
    } else if (step_ == Step::Erase) {
        if (!retired_) stats_.damaged -= bad_;
        cursor_ = sector_;
        step_ = retired_ ? Step::FindOldest : Step::Ready;
    } else {
        stats_.newest_id = get(queue_[front_]);
        if (queue_[front_].bytes[4] == static_cast<uint8_t>(EventCode::Microcycles)) {
            ++saved_microcycles_;
        }
        newest_ = head_;
        if (!stats_.count) {
            oldest_ = head_;
            stats_.oldest_id = stats_.newest_id;
        }
        ++stats_.count;
        head_ = (head_ + 1) % slots_;
        front_ = (front_ + 1) % queue_size;
        --pending_;
        step_ = Step::Idle;
        #if JOURNAL_SERIAL_DEBUG
            Serial.printf("[JOURNAL] saved id=%lu\n", static_cast<unsigned long>(stats_.newest_id));
        #endif
    }
    return step_ == Step::Idle && !pending_ ? Result::Ok : Result::Busy;
}

/** @brief Возвращает готовность журнала после стирания и записи служебного кадра.
 * @return true только в состоянии Idle без ожидающих записей. */
bool Journal::ready() const
{
    return step_ == Step::Idle && pending_ == 0;
}

/** @brief Фиксирует длину и границы кольца без копирования данных.
 * @param cursor Начало чтения. @return Статус готовности архива. */
Result Journal::begin_read(JournalCursor& cursor) const
{
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle || pending_) return Result::Busy;
    cursor.slot = oldest_;
    cursor.oldest_id = stats_.oldest_id;
    cursor.remaining = stats_.count;
    cursor.slots_left = stats_.count ? (newest_ + slots_ - oldest_) % slots_ + 1 : 0;
    return Result::Ok;
}

/** @brief Пропускает повреждённую ячейку за один проход основного цикла.
 * @param cursor Позиция выгрузки. @param out Достоверный кадр. @return Статус чтения. */
Result Journal::read_next(JournalCursor& cursor, JournalRecord& out)
{
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle) return Result::Busy;
    if (!cursor.remaining || !cursor.slots_left || cursor.oldest_id != stats_.oldest_id)
        return Result::Unavailable;
    const Result result = fetch(cursor.slot, out);
    if (result != Result::Ok) return result;
    cursor.slot = (cursor.slot + 1) % slots_;
    --cursor.slots_left;
    if (!valid(out)) return Result::Busy;
    --cursor.remaining;
    return Result::Ok;
}

/** @brief Делит логический диапазон пополам и пропускает повреждённые ячейки вправо.
 * @param id Искомый номер. @param slot Физический индекс. @return Статус поиска. */
Result Journal::locate(uint32_t id, uint32_t& slot)
{
    uint32_t left = 0;
    uint32_t right = (newest_ + slots_ - oldest_) % slots_ + 1;
    while (left < right) {
        const uint32_t mid = left + (right - left) / 2;
        uint32_t index = mid;
        JournalRecord record;
        while (index < right) {
            slot = (oldest_ + index) % slots_;
            const Result result = fetch(slot, record);
            if (result != Result::Ok) return result;
            if (valid(record)) break;
            ++index;
        }
        if (index == right || newer(get(record), id)) right = mid;
        else if (get(record) == id) return Result::Ok;
        else left = index + 1;
    }
    return Result::Unavailable;
}

/** @brief Ищет ровно один ID.
 * @param id Номер. @param out Приёмник. @return Unavailable для утраченного кадра. */
Result Journal::read_by_id(uint32_t id, JournalRecord& out)
{
    if (!id || id == UINT32_MAX) return Result::InvalidArgument;
    uint32_t count = 0;
    return read_batch(id, &out, 1, count);
}

/** @brief Читает последовательность без перехода за последний подтверждённый ID.
 * @param id Начальный номер или 0. @param out Буфер. @param capacity Вместимость.
 * @param count Количество результатов. @return Статус чтения. */
Result Journal::read_batch(uint32_t id, JournalRecord* out, uint32_t capacity, uint32_t& count)
{
    count = 0;
    if (!out || !capacity || id == UINT32_MAX) return Result::InvalidArgument;
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle) return Result::Busy;
    if (!stats_.count) return Result::Unavailable;
    uint32_t slot = oldest_;
    if (id) {
        const Result result = locate(id, slot);
        if (result != Result::Ok) return result;
    }
    while (count < capacity) {
        JournalRecord record;
        const Result result = fetch(slot, record);
        if (result != Result::Ok) return result;
        if (valid(record)) out[count++] = record;
        else if (id && !count) return Result::Unavailable;
        if (slot == newest_) break;
        slot = (slot + 1) % slots_;
    }
    return count ? Result::Ok : Result::Unavailable;
}

/** @brief Идёт от конца назад, затем возвращает кадры от старого к новому.
 * @param out Буфер. @param capacity Вместимость. @param count Число кадров.
 * @return Статус чтения. */
Result Journal::read_latest(JournalRecord* out, uint32_t capacity, uint32_t& count)
{
    count = 0;
    if (!out || !capacity) return Result::InvalidArgument;
    if (step_ == Step::Offline) return Result::NotReady;
    if (step_ != Step::Idle) return Result::Busy;
    if (!stats_.count) return Result::Unavailable;
    uint32_t slot = newest_;
    while (count < capacity && count < 8) {
        JournalRecord record;
        const Result result = fetch(slot, record);
        if (result != Result::Ok) return result;
        if (valid(record)) out[count++] = record;
        if (slot == oldest_) break;
        slot = slot ? slot - 1 : slots_ - 1;
    }
    for (uint32_t i = 0; i < count / 2; ++i) {
        const auto temp = out[i];
        out[i] = out[count - 1 - i];
        out[count - 1 - i] = temp;
    }
    return count ? Result::Ok : Result::Unavailable;
}
