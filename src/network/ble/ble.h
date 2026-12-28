/**
 * @file        ble.h
 * @brief       Класс BLE-интерфейса регистратора
 * @details     Объявляет единый объект управления BLE, GATT и advertising.
 * @author      Benca Roman
 * @date        20 дек. 2026 г.
 */
#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <atomic>
#include "ble_queue.h"

/** @brief Изменение физического соединения в момент вызова NimBLE. */
struct BleConnectionEvent {
    bool connected;
    uint16_t handle;
    uint32_t time_ms;
    int reason;
};

/**
 * @brief Текущие динамические данные регистратора для передачи по BLE.
 */
struct BleDeviceState {
    float supply_voltage = 0.0f;
    float adc_channel_1_voltage = 0.0f;
    float adc_channel_2_voltage = 0.0f;
    float adc_channel_3_voltage = 0.0f;
    float adc_channel_4_voltage = 0.0f;
};

/**
 * @brief Управляет BLE-стеком, GATT-сервисом и характеристиками регистратора.
 */
class BLE {
public:
    /** @brief Извлекает отложенный номер из BLE.
     * @param tool true для инструмента. @param value Номер. @return Наличие запроса. */
    bool pop_identifier(bool tool, uint8_t& value);
    /** @brief Публикует только сохранённые в NVS номера.
     * @param object Номер объекта. @param tool Номер инструмента. @return Ничего. */
    void set_identifiers(uint8_t object, uint8_t tool);
    /** @brief Забирает запрос изменения порога. @param value Десятые ампера. @return Есть запрос. */
    bool pop_idle_threshold(uint8_t& value);
    /** @brief Публикует сохранённый порог. @param value Десятые ампера. @return Ничего. */
    void set_idle_threshold(uint8_t value);
    /** @brief Забирает запрос изменения паузы. @param seconds Секунды. @return Есть запрос. */
    bool pop_tech_pause(uint8_t& seconds);
    /** @brief Публикует сохранённую паузу. @param seconds Секунды. @return Ничего. */
    void set_tech_pause(uint8_t seconds);
    /** @brief Извлекает частоту. @param rate Записей в секунду. @return Есть запрос. */
    bool pop_microcycle_rate(uint8_t& rate);
    /** @brief Обновляет READ. @param rate Записей в секунду. @return Ничего. */
    void set_microcycle_rate(uint8_t rate);
    /** @brief Забирает запрос порога перегрузки. @param amps Ток в А. @return Есть запрос. */
    bool pop_overload_current(uint8_t& amps);
    /** @brief Публикует сохранённый порог. @param amps Ток в А. @return Ничего. */
    void set_overload_current(uint8_t amps);
    /** @brief Извлекает событие связи без ожидания подписки.
     * @param event Приёмник. @return true при получении события. */
    bool pop_connection(BleConnectionEvent& event);
    /** @brief Извлекает запрос синхронизации времени из очереди.
     * @param unix_time Приёмник. @return true при новом запросе. */
    bool pop_time_sync(uint32_t& unix_time);
    /** @brief Записывает подтверждённое время в характеристику.
     * @param unix_time UNIX-время. */
    void set_time_sync_value(uint32_t unix_time);
    /** @brief Инициализирует BLE-стек и создает GATT-сервер. */
    void init();
    /** @brief Создает основной GATT-сервис регистратора. */
    void create_service();
    /** @brief Создает все GATT-характеристики сервиса. */
    void create_characteristics();
    /** @brief Запускает созданный GATT-сервис. */
    void start_service();
    /** @brief Запускает advertising BLE-устройства. */
    void start_advertising();
    /** @brief Обновляет характеристику времени и отправляет notification. */
    void update_millis();

    /**
     * @brief Обновляет BLE-характеристики актуальными данными приложения.
     * @param state Снимок динамического состояния регистратора.
     */
    void update_state(const BleDeviceState& state);

    /** @brief Возвращает очередь входящих кадров BLE. */
    BLEFrameQueue& frame_queue();
    /** @brief Возвращает очередь исходящих кадров BLE. */
    BLEFrameQueue& outgoing_frame_queue();
    /** @brief Отправляет один ожидающий кадр через notify. */
    void task();

private:
    class ServerCallbacks;
    class ChannelToDeviceCallbacks;
    class ChannelFromDeviceCallbacks;
    class TimeSyncCallbacks;

    /** @brief Передает принятые байты в очередь кадров. */
    void push_received_frame(const uint8_t* data, uint16_t length);

    NimBLECharacteristic* create_read_characteristic(
        const char* uuid,
        const char* value,
        const char* description);
    NimBLECharacteristic* create_channel_to_device_characteristic();
    NimBLECharacteristic* create_channel_from_device_characteristic();
    NimBLECharacteristic* create_millis_characteristic();
    NimBLECharacteristic* create_supply_voltage_characteristic();
    NimBLECharacteristic* create_adc_channel_characteristic(
        const char* uuid,
        const char* description);
    NimBLECharacteristic* create_device_id_characteristic();
    NimBLECharacteristic* create_software_version_characteristic();
    NimBLECharacteristic* create_board_version_characteristic();
    NimBLECharacteristic* create_serial_number_characteristic();
    NimBLECharacteristic* create_protocol_version_characteristic();
    NimBLECharacteristic* create_time_sync_characteristic();

    QueueHandle_t connections_ = nullptr;
    std::atomic<bool> connection_overflow_{false};
    NimBLEServer* ble_server_ = nullptr;
    NimBLEService* ble_service_ = nullptr;
    NimBLECharacteristic* channel_to_device_characteristic_ = nullptr;
    NimBLECharacteristic* channel_from_device_characteristic_ = nullptr;
    NimBLECharacteristic* millis_characteristic_ = nullptr;
    NimBLECharacteristic* supply_voltage_characteristic_ = nullptr;
    NimBLECharacteristic* adc_channel_1_characteristic_ = nullptr;
    NimBLECharacteristic* adc_channel_2_characteristic_ = nullptr;
    NimBLECharacteristic* adc_channel_3_characteristic_ = nullptr;
    NimBLECharacteristic* adc_channel_4_characteristic_ = nullptr;
    NimBLECharacteristic* device_id_characteristic_ = nullptr;
    NimBLECharacteristic* software_version_characteristic_ = nullptr;
    NimBLECharacteristic* board_version_characteristic_ = nullptr;
    NimBLECharacteristic* serial_number_characteristic_ = nullptr;
    NimBLECharacteristic* protocol_version_characteristic_ = nullptr;
    NimBLECharacteristic* time_sync_characteristic_ = nullptr;
    BLEFrameQueue frame_queue_;
    BLEFrameQueue outgoing_frame_queue_;
    std::atomic<uint16_t> subscriber_{BLE_HS_CONN_HANDLE_NONE};
    std::atomic<bool> advertising_restart_pending_{false};
    std::atomic<uint32_t> pending_time_sync_{0};
    std::atomic<bool> time_sync_pending_{false};
};
