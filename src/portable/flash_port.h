#pragma once

#include <stdint.h>

enum class FlashStatus : uint8_t {
    Ok, Started, Busy, NotReady, InvalidArgument, Bounds, Align,
    Unsupported, NeedsErase, Protected, Timeout, Hardware, VerifyError
};

/** @brief Возвращает название статуса без динамического выделения памяти.
 * @param status Статус операции. @return Название или UNKNOWN. */
const char* flash_status_name(FlashStatus status);

/** @brief Доступная область в байтах. Стирание кратно erase_size. */
struct FlashInfo {
    uint32_t total_size;
    uint32_t page_size;
    uint32_t erase_size;
    uint8_t erased_value;
};

/** @brief Контракт хранилища журнала. Один владелец, одна операция изменения за раз. */
class FlashPort {
public:
    /** @brief Проверяет устройство без изменения содержимого. @return Статус запуска. */
    virtual FlashStatus init() = 0;
    /** @brief Копирует геометрию без обращения к шине.
     * @param info Приёмник параметров. @return Статус чтения. */
    virtual FlashStatus get_info(FlashInfo& info) const = 0;
    /** @brief Читает непрерывный диапазон.
     * @param offset Смещение. @param data Приёмник. @param size Размер в байтах.
     * @return Статус чтения. */
    virtual FlashStatus read(uint64_t offset, uint8_t* data, uint64_t size) = 0;
    /** @brief Запускает запись без автоматического стирания.
     * @param offset Смещение. @param data Неизменяемый буфер до завершения poll.
     * @param size Размер в байтах. @return Started при принятии операции. */
    virtual FlashStatus write(uint64_t offset, const uint8_t* data, uint64_t size) = 0;
    /** @brief Запускает стирание целых секторов.
     * @param offset Начало сектора. @param size Размер области в байтах.
     * @return Started при принятии операции. */
    virtual FlashStatus erase(uint64_t offset, uint64_t size) = 0;
    /** @brief Продвигает операцию на один шаг.
     * @return Busy до завершения, затем Ok или причина отказа. */
    virtual FlashStatus poll() = 0;

protected:
    /** @brief Порт принадлежит платформе и не удаляется через интерфейс. */
    ~FlashPort() = default;
};

/** @brief Выбирает драйвер платы. @return Статический экземпляр порта. */
FlashPort& flash_port();
