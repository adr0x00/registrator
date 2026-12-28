/**
 * @file        ble.cpp
 * @brief       Реализация класса BLE регистратора
 * @details     Реализует NimBLE, GATT-сервис, характеристики и advertising.
 * @author      Benca Roman
 * @date        20 дек. 2026 г.
 */

#include "ble.h"
#include "config.h"

#define DEVICE_NAME "REGISTRATOR"
#define BLE_ADVERTISING_MIN_INTERVAL 160
#define BLE_ADVERTISING_MAX_INTERVAL 240
#define BLE_SERVICE_UUID "395f1c6e-4019-4554-892a-3c3aff338e1c"
#define BLE_CHANNEL_TO_DEVICE_UUID "8f9b0100-4019-4554-892a-3c3aff338e1c"
#define BLE_CHANNEL_FROM_DEVICE_UUID "8f9b0101-4019-4554-892a-3c3aff338e1c"
#define BLE_MILLIS_CHARACTERISTIC_UUID "c9fd2927-0039-4d2f-a724-f568cd83c4fa"
#define BLE_SUPPLY_VOLTAGE_CHARACTERISTIC_UUID "8f9b0010-4019-4554-892a-3c3aff338e1c"
#define BLE_ADC_CHANNEL_1_CHARACTERISTIC_UUID "8f9b0011-4019-4554-892a-3c3aff338e1c"
#define BLE_ADC_CHANNEL_2_CHARACTERISTIC_UUID "8f9b0012-4019-4554-892a-3c3aff338e1c"
#define BLE_ADC_CHANNEL_3_CHARACTERISTIC_UUID "8f9b0013-4019-4554-892a-3c3aff338e1c"
#define BLE_ADC_CHANNEL_4_CHARACTERISTIC_UUID "8f9b0014-4019-4554-892a-3c3aff338e1c"
#define BLE_DEVICE_ID_CHARACTERISTIC_UUID "8f9b0001-4019-4554-892a-3c3aff338e1c"
#define BLE_SOFTWARE_VERSION_CHARACTERISTIC_UUID "8f9b0002-4019-4554-892a-3c3aff338e1c"
#define BLE_BOARD_VERSION_CHARACTERISTIC_UUID "8f9b0003-4019-4554-892a-3c3aff338e1c"
#define BLE_SERIAL_NUMBER_CHARACTERISTIC_UUID "8f9b0004-4019-4554-892a-3c3aff338e1c"
#define BLE_PROTOCOL_VERSION_CHARACTERISTIC_UUID "8f9b0005-4019-4554-892a-3c3aff338e1c"
#define BLE_TIME_SYNC_CHARACTERISTIC_UUID "8f9b0006-4019-4554-892a-3c3aff338e1c"
#define BLE_OBJECT_CHARACTERISTIC_UUID "8f9b0007-4019-4554-892a-3c3aff338e1c"
#define BLE_TOOL_CHARACTERISTIC_UUID "8f9b0008-4019-4554-892a-3c3aff338e1c"

#define BLE_IDLE_THRESHOLD_UUID "8f9b0009-4019-4554-892a-3c3aff338e1c"
#define BLE_TECH_PAUSE_UUID "8f9b000a-4019-4554-892a-3c3aff338e1c"
#define BLE_MICROCYCLE_RATE_UUID "8f9b000b-4019-4554-892a-3c3aff338e1c"
#define BLE_OVERLOAD_CURRENT_UUID "8f9b000c-4019-4554-892a-3c3aff338e1c"
// Объект, инструмент, порог, пауза, частота и перегрузка. 256 означает отсутствие запроса.
static std::atomic<uint16_t> identifier_pending[6] = {256, 256, 256, 256, 256, 256};
static std::atomic<uint8_t> identifier_saved[6] = {0, 0, 0, 0, 0, 0};

/** @brief Извлекает последний запрос перегрузки. @param amps Ток в А. @return Есть запрос. */
bool BLE::pop_overload_current(uint8_t& amps) {
    const uint16_t pending = identifier_pending[5].exchange(256);
    if (pending == 256) return false;
    amps = static_cast<uint8_t>(pending);
    return true;
}

/** @brief Обновляет порог для READ. @param amps Ток в А. @return Ничего. */
void BLE::set_overload_current(uint8_t amps) {
    identifier_saved[5].store(amps);
}

/** @brief Забирает частоту из BLE. @param rate Записей в секунду. @return Есть запрос. */
bool BLE::pop_microcycle_rate(uint8_t& rate) {
    const uint16_t pending = identifier_pending[4].exchange(256);
    if (pending == 256) return false;
    rate = static_cast<uint8_t>(pending);
    return true;
}

/** @brief Публикует сохранённую частоту. @param rate Записей в секунду. @return Ничего. */
void BLE::set_microcycle_rate(uint8_t rate) {
    identifier_saved[4].store(rate);
}

/** @brief Извлекает последний запрос паузы. @param seconds Секунды. @return Есть запрос. */
bool BLE::pop_tech_pause(uint8_t& seconds) {
    const uint16_t pending = identifier_pending[3].exchange(256);
    if (pending == 256) return false;
    seconds = static_cast<uint8_t>(pending);
    return true;
}

/** @brief Обновляет значение для READ. @param seconds Секунды. @return Ничего. */
void BLE::set_tech_pause(uint8_t seconds) {
    identifier_saved[3].store(seconds);
}

/** @brief Извлекает последний запрос порога. @param value Десятые ампера. @return Есть запрос. */
bool BLE::pop_idle_threshold(uint8_t& value) {
    const uint16_t pending = identifier_pending[2].exchange(256);
    if (pending == 256) return false;
    value = static_cast<uint8_t>(pending);
    return true;
}

/** @brief Обновляет значение для READ. @param value Десятые ампера. @return Ничего. */
void BLE::set_idle_threshold(uint8_t value) {
    identifier_saved[2].store(value);
}

/** @brief Извлекает последний запрос без работы с NVS в BLE-задаче.
 * @param tool Выбор инструмента. @param value Номер. @return Наличие запроса. */
bool BLE::pop_identifier(bool tool, uint8_t& value) {
    const uint16_t pending = identifier_pending[tool ? 1 : 0].exchange(256);
    if (pending == 256) return false;
    value = static_cast<uint8_t>(pending);
    return true;
}
/** @brief Публикует подтверждённые номера для чтения.
 * @param object Объект. @param tool Инструмент. @return Ничего. */
void BLE::set_identifiers(uint8_t object, uint8_t tool) {
    identifier_saved[0].store(object);
    identifier_saved[1].store(tool);
}

/** @brief Передаёт идентификатор в основной цикл; чтение возвращает сохранённый номер. */
class IdentifierCallbacks final : public NimBLECharacteristicCallbacks {
public:
    /** @brief Выбирает слот. @param index Индекс настройки 0..5. @return Ничего. */
    explicit IdentifierCallbacks(unsigned index) : index_(index) {}
    /** @brief Возвращает подтверждённое значение.
     * @param characteristic Характеристика. @param info Соединение. @return Ничего. */
    void onRead(NimBLECharacteristic* characteristic, NimBLEConnInfo& info) override {
        (void)info;
        if (!characteristic) return;
        const uint8_t value = identifier_saved[index_].load();
        characteristic->setValue(&value, 1);
    }
    /** @brief Проверяет размер записи без обращения к аппаратуре.
     * @param characteristic Изменённая характеристика. @param info Соединение.
     * @return Ничего. */
    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& info) override {
        (void)info;
        if (characteristic == nullptr) {
            #if BLE_SERIAL
                Serial.println("[BLE] Identifier characteristic is null");
            #endif
            return;
        }
        const auto value = characteristic->getValue();
        if (value.size() == 1) {
            identifier_pending[index_].store(static_cast<uint8_t>(value[0]));
        } else {
            #if BLE_SERIAL
                Serial.println("[BLE] Identifier requires exactly one byte");
            #endif
            const uint8_t saved_value = identifier_saved[index_].load();
            characteristic->setValue(&saved_value, 1);
        }
    }
private:
    unsigned index_;
};

// Ограничение GATT задаёт максимум один байт, callback отклоняет пустую запись.
/** @brief Создаёт идентификатор с начальным значением 0 и правами READ/WRITE.
 * @param service Сервис. @param uuid UUID. @param description Описание.
 * @return Характеристика или nullptr при ошибке. */
static NimBLECharacteristic* create_identifier_characteristic(
    NimBLEService* service, const char* uuid, const char* description) {
    if (service == nullptr || uuid == nullptr || description == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Invalid identifier arguments");
        #endif
        return nullptr;
    }
    auto* characteristic = service->createCharacteristic(
        uuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE, 1);
    if (characteristic == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Identifier creation failed");
        #endif
        return nullptr;
    }
    const uint8_t initial_value = 0;
    characteristic->setValue(&initial_value, 1);
    characteristic->setCallbacks(new IdentifierCallbacks(
        strcmp(uuid, BLE_OVERLOAD_CURRENT_UUID) == 0 ? 5 :
        strcmp(uuid, BLE_MICROCYCLE_RATE_UUID) == 0 ? 4 :
        strcmp(uuid, BLE_TECH_PAUSE_UUID) == 0 ? 3 :
        strcmp(uuid, BLE_IDLE_THRESHOLD_UUID) == 0 ? 2 :
        strcmp(uuid, BLE_TOOL_CHARACTERISTIC_UUID) == 0 ? 1 : 0));
    auto* descriptor = characteristic->createDescriptor("2901", NIMBLE_PROPERTY::READ, 64);
    if (descriptor != nullptr) descriptor->setValue(description);
    return characteristic;
}

/** @brief Передаёт изменения связи в основной цикл через очередь FreeRTOS. */
class BLE::ServerCallbacks final : public NimBLEServerCallbacks {
public:
    /** @brief Связывает обработчики с транспортом. @param owner Владелец очереди. */
    explicit ServerCallbacks(BLE& owner) : owner_(owner) {}

    /** @brief Фиксирует подключение. @param info Данные соединения. */
    void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
        owner_.advertising_restart_pending_ = false;
        push({true, info.getConnHandle(), static_cast<uint32_t>(millis()), 0});
    }

    /** @brief Фиксирует разрыв. @param info Соединение. @param reason Причина. */
    void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
        uint16_t handle = info.getConnHandle();
        owner_.subscriber_.compare_exchange_strong(handle, BLE_HS_CONN_HANDLE_NONE);
        owner_.advertising_restart_pending_ = true;
        push({false, info.getConnHandle(), static_cast<uint32_t>(millis()), reason});
    }

private:
    /** @brief Отправляет копию без ожидания. @param event Изменение связи. */
    void push(const BleConnectionEvent& event) {
        if (xQueueSend(owner_.connections_, &event, 0) != pdTRUE) {
            owner_.connection_overflow_ = true;
        }
    }
    BLE& owner_;
};

/** @brief Получает событие из задачи NimBLE. @param event Приёмник.
 * @return true, когда в очереди было событие. */
bool BLE::pop_connection(BleConnectionEvent& event)
{
    if (connection_overflow_.exchange(false)) {
        Serial.println("[BLE] Connection event queue overflow");
    }
    return connections_ && xQueueReceive(connections_, &event, 0) == pdTRUE;
}

/** @brief Извлекает последнее принятое время из атомарного слота.
 * @param unix_time Приёмник. @return true при наличии запроса. */
bool BLE::pop_time_sync(uint32_t& unix_time)
{
    if (!time_sync_pending_.exchange(false)) return false;
    unix_time = pending_time_sync_.load();
    return true;
}

/** @brief Обновляет значение характеристики после успешной синхронизации.
 * @param unix_time Подтверждённое UNIX-время. */
void BLE::set_time_sync_value(uint32_t unix_time)
{
    if (time_sync_characteristic_ != nullptr) {
        time_sync_characteristic_->setValue(unix_time);
    }
}

/**
 * @brief Выводит байты, принятые от смартфона через транспортный канал.
 */
class BLE::ChannelToDeviceCallbacks final : public NimBLECharacteristicCallbacks {
public:
    explicit ChannelToDeviceCallbacks(BLE* ble) : ble_(ble) {}

    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
        if (ble_ == nullptr || characteristic == nullptr) {
            return;
        }

        const std::string value = characteristic->getValue();
        ble_->push_received_frame(
            reinterpret_cast<const uint8_t*>(value.data()),
            static_cast<uint16_t>(value.size()));
    }

private:
    BLE* ble_ = nullptr;
};

/**
 * @brief Отслеживает подписку смартфона на уведомления исходящего канала.
 */
class BLE::ChannelFromDeviceCallbacks final : public NimBLECharacteristicCallbacks {
public:
    explicit ChannelFromDeviceCallbacks(BLE* ble) : ble_(ble) {}

    void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& info, uint16_t sub_value) override {
        if (ble_ == nullptr) {
            return;
        }

        ble_->subscriber_ = (sub_value & 1U) ? info.getConnHandle() : BLE_HS_CONN_HANDLE_NONE;

        #if BLE_SERIAL
            if (sub_value & 1U) {
                Serial.println("[BLE] Smartphone subscribed to CHANNEL_FROM_DEVICE notifications.");
            } else {
                Serial.println("[BLE] Smartphone unsubscribed from CHANNEL_FROM_DEVICE notifications.");
            }
        #endif
    }

private:
    BLE* ble_ = nullptr;
};

/** @brief Принимает UNIX-время и передаёт его в основной цикл без работы с RTC. */
class BLE::TimeSyncCallbacks final : public NimBLECharacteristicCallbacks {
public:
    /** @brief Сохраняет входные четыре байта для обработки в loop.
     * @param owner Владелец BLE. */
    explicit TimeSyncCallbacks(BLE& owner) : owner_(owner) {}

    /** @brief Принимает ровно один uint32_t в little-endian.
     * @param characteristic Характеристика с данными. @param info Данные соединения. */
    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
        if (characteristic == nullptr) return;
        const std::string value = characteristic->getValue();
        if (value.size() != sizeof(uint32_t)) return;
        const auto* bytes = reinterpret_cast<const uint8_t*>(value.data());
        const uint32_t unix_time = uint32_t(bytes[0]) |
                                   (uint32_t(bytes[1]) << 8U) |
                                   (uint32_t(bytes[2]) << 16U) |
                                   (uint32_t(bytes[3]) << 24U);
        if (!unix_time) return;
        owner_.pending_time_sync_.store(unix_time);
        owner_.time_sync_pending_.store(true);
    }

private:
    BLE& owner_;
};

/** @brief Передает байты от BLE-транспорта парсеру очереди кадров. */
void BLE::push_received_frame(const uint8_t* data, uint16_t length) {
    frame_queue_.push_raw(data, length);
}

/** @brief Возвращает очередь, в которую транспорт помещает входящие кадры. */
BLEFrameQueue& BLE::frame_queue() {
    return frame_queue_;
}

/** @brief Возвращает очередь кадров, ожидающих отправки смартфону. */
BLEFrameQueue& BLE::outgoing_frame_queue() {
    return outgoing_frame_queue_;
}

/**
 * @brief Отправляет максимум один кадр из TX-очереди через BLE notification.
 * @details Кадр отправляется только после подключения и подписки смартфона.
 */
void BLE::task() {
    if (advertising_restart_pending_ && ble_server_ != nullptr &&
        ble_server_->getConnectedCount() == 0) {
        advertising_restart_pending_ = false;
        ble_server_->startAdvertising();
        #if BLE_SERIAL
            Serial.println("[BLE] Advertising restarted after disconnect.");
        #endif
    }

    const uint16_t handle = subscriber_.load();
    if (handle == BLE_HS_CONN_HANDLE_NONE || ble_server_ == nullptr ||
        channel_from_device_characteristic_ == nullptr ||
        ble_server_->getConnectedCount() == 0) {
        return;
    }

    const auto* pending = outgoing_frame_queue_.front();
    if (!pending) {
        return;
    }
    BleFrame frame = *pending;

    uint8_t raw_frame[BLE_FRAME_HEADER_SIZE + BLE_FRAME_MAX_PAYLOAD_SIZE] = {};
    raw_frame[0] = frame.meta;
    raw_frame[1] = frame.operation_code;
    raw_frame[2] = frame.request_id;
    raw_frame[3] = frame.payload_length;

    for (uint8_t index = 0U; index < frame.payload_length; ++index) {
        raw_frame[BLE_FRAME_HEADER_SIZE + index] = frame.payload[index];
    }

    // При нехватке буферов NimBLE повторяем этот же кадр на следующем проходе.
    if (!channel_from_device_characteristic_->notify(
            raw_frame, BLE_FRAME_HEADER_SIZE + frame.payload_length, handle)) return;
    outgoing_frame_queue_.pop(frame);

    #if BLE_SERIAL
        Serial.printf("[BLE] Frame sent, operation=0x%02X, request_id=%u, length=%u\n",
                      frame.operation_code, frame.request_id,
                      BLE_FRAME_HEADER_SIZE + frame.payload_length);
    #endif
}

/** @brief Инициализирует BLE-стек и создает GATT-сервер. */
void BLE::init() {
    #if BLE_SERIAL
        Serial.println("[BLE] Initializing...");
    #endif

    NimBLEDevice::init(DEVICE_NAME);
    NimBLEDevice::setDeviceName(DEVICE_NAME);       /** @warning не удалять, либа не рекламирует имя пока не установить его */
    ble_server_ = NimBLEDevice::createServer();
    connections_ = xQueueCreate(16, sizeof(BleConnectionEvent));
    if (!ble_server_ || !connections_) {
        Serial.println("[BLE] Server or connection queue unavailable");
        ble_server_ = nullptr;
        return;
    }
    ble_server_->setCallbacks(new ServerCallbacks(*this));
    ble_server_->advertiseOnDisconnect(true);

    #if BLE_SERIAL
        Serial.println("[BLE] Initialized.");
    #endif
}

/** @brief Создает основной GATT-сервис регистратора. */
void BLE::create_service() {
    if (ble_server_ == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Service creation failed: server is not initialized.");
        #endif
        return;
    }

    ble_service_ = ble_server_->createService(BLE_SERVICE_UUID);

    #if BLE_SERIAL
        Serial.println(ble_service_ != nullptr
            ? "[BLE] GATT service created."
            : "[BLE] Service creation failed.");
    #endif
}

NimBLECharacteristic* BLE::create_read_characteristic(
    const char* uuid,
    const char* value,
    const char* description)
{
    if (ble_service_ == nullptr || uuid == nullptr || value == nullptr || description == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        uuid, NIMBLE_PROPERTY::READ);
    characteristic->setValue(value);

    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue(description);

    return characteristic;
}

/**
 * @brief Создает канал приема кадров от смартфона.
 * @return Указатель на характеристику записи или nullptr при ошибке.
 */
NimBLECharacteristic* BLE::create_channel_to_device_characteristic() {
    if (ble_service_ == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        BLE_CHANNEL_TO_DEVICE_UUID, NIMBLE_PROPERTY::WRITE);
    characteristic->setCallbacks(new ChannelToDeviceCallbacks(this));
    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue("Application frames from smartphone to device");

    return characteristic;
}

/**
 * @brief Создает канал передачи кадров от регистратора к смартфону.
 * @return Указатель на характеристику уведомлений или nullptr при ошибке.
 */
NimBLECharacteristic* BLE::create_channel_from_device_characteristic() {
    if (ble_service_ == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        BLE_CHANNEL_FROM_DEVICE_UUID, NIMBLE_PROPERTY::NOTIFY);
    characteristic->setCallbacks(new ChannelFromDeviceCallbacks(this));
    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue("Application frames from device to smartphone");

    return characteristic;
}

NimBLECharacteristic* BLE::create_millis_characteristic() {
    if (ble_service_ == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        BLE_MILLIS_CHARACTERISTIC_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    characteristic->setValue(static_cast<uint32_t>(0));

    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue("Device uptime in milliseconds");

    return characteristic;
}

NimBLECharacteristic* BLE::create_supply_voltage_characteristic()
{
    if (ble_service_ == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        BLE_SUPPLY_VOLTAGE_CHARACTERISTIC_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    characteristic->setValue(0.0f);

    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue("Supply voltage in volts");

    return characteristic;
}

NimBLECharacteristic* BLE::create_adc_channel_characteristic(
    const char* uuid,
    const char* description)
{
    if (ble_service_ == nullptr || uuid == nullptr || description == nullptr) {
        return nullptr;
    }

    NimBLECharacteristic* characteristic = ble_service_->createCharacteristic(
        uuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    characteristic->setValue(0.0f);

    NimBLEDescriptor* descriptor = characteristic->createDescriptor(
        "2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue(description);

    return characteristic;
}

NimBLECharacteristic* BLE::create_device_id_characteristic() {
    return create_read_characteristic(
        BLE_DEVICE_ID_CHARACTERISTIC_UUID, DEVICE_IDENTIFIER, "Device identifier");
}

NimBLECharacteristic* BLE::create_software_version_characteristic() {
    return create_read_characteristic(
        BLE_SOFTWARE_VERSION_CHARACTERISTIC_UUID, DEVICE_SOFTWARE_VERSION, "Software version");
}

NimBLECharacteristic* BLE::create_board_version_characteristic() {
    return create_read_characteristic(
        BLE_BOARD_VERSION_CHARACTERISTIC_UUID, DEVICE_BOARD_VERSION, "Board version");
}

NimBLECharacteristic* BLE::create_serial_number_characteristic() {
    return create_read_characteristic(
        BLE_SERIAL_NUMBER_CHARACTERISTIC_UUID, DEVICE_SERIAL_NUMBER, "Device serial number");
}

NimBLECharacteristic* BLE::create_protocol_version_characteristic() {
    return create_read_characteristic(
        BLE_PROTOCOL_VERSION_CHARACTERISTIC_UUID,
        DEVICE_PROTOCOL_VERSION,
        "Application protocol version");
}

/** @brief Создаёт характеристику записи UNIX-времени.
 * @return Указатель на характеристику или nullptr при ошибке. */
NimBLECharacteristic* BLE::create_time_sync_characteristic()
{
    if (ble_service_ == nullptr) return nullptr;
    auto* characteristic = ble_service_->createCharacteristic(
        BLE_TIME_SYNC_CHARACTERISTIC_UUID, NIMBLE_PROPERTY::WRITE);
    characteristic->setCallbacks(new TimeSyncCallbacks(*this));
    auto* descriptor = characteristic->createDescriptor("2901", NIMBLE_PROPERTY::READ, 64);
    descriptor->setValue("Set RTC UNIX time, uint32 little-endian");
    return characteristic;
}

/** @brief Создает тестовую характеристику времени и Device Information. */
void BLE::create_characteristics() {
    if (ble_service_ == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Characteristic creation failed: service is not initialized.");
        #endif
        return;
    }

    channel_to_device_characteristic_ = create_channel_to_device_characteristic();
    channel_from_device_characteristic_ = create_channel_from_device_characteristic();
    millis_characteristic_ = create_millis_characteristic();
    supply_voltage_characteristic_ = create_supply_voltage_characteristic();
    adc_channel_1_characteristic_ = create_adc_channel_characteristic(
        BLE_ADC_CHANNEL_1_CHARACTERISTIC_UUID, "ADC channel 1 voltage");
    adc_channel_2_characteristic_ = create_adc_channel_characteristic(
        BLE_ADC_CHANNEL_2_CHARACTERISTIC_UUID, "ADC channel 2 voltage");
    adc_channel_3_characteristic_ = create_adc_channel_characteristic(
        BLE_ADC_CHANNEL_3_CHARACTERISTIC_UUID, "ADC channel 3 voltage");
    adc_channel_4_characteristic_ = create_adc_channel_characteristic(
        BLE_ADC_CHANNEL_4_CHARACTERISTIC_UUID, "ADC channel 4 voltage");
    device_id_characteristic_ = create_device_id_characteristic();
    software_version_characteristic_ = create_software_version_characteristic();
    board_version_characteristic_ = create_board_version_characteristic();
    serial_number_characteristic_ = create_serial_number_characteristic();
    protocol_version_characteristic_ = create_protocol_version_characteristic();
    time_sync_characteristic_ = create_time_sync_characteristic();
    create_identifier_characteristic(ble_service_, BLE_OBJECT_CHARACTERISTIC_UUID, "Object identifier");
    create_identifier_characteristic(ble_service_, BLE_TOOL_CHARACTERISTIC_UUID, "Tool identifier");
    create_identifier_characteristic(ble_service_, BLE_IDLE_THRESHOLD_UUID, "Idle current threshold (0.1 A)");
    create_identifier_characteristic(ble_service_, BLE_TECH_PAUSE_UUID, "Technology pause (seconds)");
    create_identifier_characteristic(ble_service_, BLE_MICROCYCLE_RATE_UUID, "Microcycle records per second");
    create_identifier_characteristic(ble_service_, BLE_OVERLOAD_CURRENT_UUID, "Overload current (A)");

    #if BLE_SERIAL
        const bool created = channel_to_device_characteristic_ != nullptr &&
                             channel_from_device_characteristic_ != nullptr &&
                             millis_characteristic_ != nullptr &&
                             supply_voltage_characteristic_ != nullptr &&
                             adc_channel_1_characteristic_ != nullptr &&
                             adc_channel_2_characteristic_ != nullptr &&
                             adc_channel_3_characteristic_ != nullptr &&
                             adc_channel_4_characteristic_ != nullptr &&
                             device_id_characteristic_ != nullptr &&
                             software_version_characteristic_ != nullptr &&
                             board_version_characteristic_ != nullptr &&
                             serial_number_characteristic_ != nullptr &&
                             protocol_version_characteristic_ != nullptr &&
                             time_sync_characteristic_ != nullptr;
        Serial.println(created
            ? "[BLE] GATT characteristics created."
            : "[BLE] Characteristic creation failed.");
    #endif
}

/** @brief Запускает созданный GATT-сервис регистратора. */
void BLE::start_service() {
    if (ble_server_ == nullptr || ble_service_ == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Service start failed: BLE objects are not initialized.");
        #endif
        return;
    }

    ble_server_->start();

    #if BLE_SERIAL
        Serial.println("[BLE] GATT service started.");
    #endif
}

/** @brief Запускает рекламу BLE-устройства. */
void BLE::start_advertising() {
    if (ble_server_ == nullptr || ble_service_ == nullptr || millis_characteristic_ == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] Advertising start failed: BLE objects are not initialized.");
        #endif
        return;
    }

    NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
    advertising->setName(DEVICE_NAME);
    advertising->addServiceUUID(BLE_SERVICE_UUID);
    advertising->enableScanResponse(false);
    advertising->setMinInterval(BLE_ADVERTISING_MIN_INTERVAL);
    advertising->setMaxInterval(BLE_ADVERTISING_MAX_INTERVAL);

    const bool started = advertising->start();

    #if BLE_SERIAL
        Serial.println(started
            ? "[BLE] Advertising started."
            : "[BLE] Advertising start failed.");
        Serial.printf("[BLE] Advertising state: %s\n",
            advertising->isAdvertising() ? "ACTIVE" : "INACTIVE");
    #endif
}

/** @brief Обновляет характеристику времени и отправляет ее по уведомлению. */
void BLE::update_millis() {
    if (millis_characteristic_ == nullptr) {
        return;
    }

    millis_characteristic_->setValue(millis());

    if (ble_server_ != nullptr && ble_server_->getConnectedCount() > 0) {
        millis_characteristic_->notify();
    }
}

/**
 * @brief Обновляет динамические характеристики данными приложения.
 * @param state Снимок актуального состояния регистратора.
 */
void BLE::update_state(const BleDeviceState& state)
{
    if (supply_voltage_characteristic_ == nullptr) {
        #if BLE_SERIAL
            Serial.println("[BLE] State update skipped: supply voltage characteristic is not initialized.");
        #endif
        return;
    }

    supply_voltage_characteristic_->setValue(state.supply_voltage);
    adc_channel_1_characteristic_->setValue(state.adc_channel_1_voltage);
    adc_channel_2_characteristic_->setValue(state.adc_channel_2_voltage);
    adc_channel_3_characteristic_->setValue(state.adc_channel_3_voltage);
    adc_channel_4_characteristic_->setValue(state.adc_channel_4_voltage);

    if (ble_server_ != nullptr && ble_server_->getConnectedCount() > 0) {
        supply_voltage_characteristic_->notify();
        adc_channel_1_characteristic_->notify();
        adc_channel_2_characteristic_->notify();
        adc_channel_3_characteristic_->notify();
        adc_channel_4_characteristic_->notify();
    }
}
