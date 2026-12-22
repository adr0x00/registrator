/**
 * @file        i_sens.h
 * @brief       Драйвер датчика тока
 *
 * @details     Предоставляет API для работы с датчиком тока.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */
#pragma  once
#include <stdint.h>
#include <Arduino.h>
#include "portable/adc_port.h"

/** @brief Параметры одного входа. Диапазон в В, чувствительность в А/В. */
struct CsChannelSettings {
    float pga_range = 2.048f;
    float g_amp = 1.0f; 
    float k_calib = 8.0f;
    float k_sens = 10.0f;
};

enum class CsStatus : uint8_t { Ok, NotReady, InvalidArgument, AdcError, Clipped };

/** @brief Снимок входных напряжений для существующей телеметрии BLE. */
struct CurrentMeasurement {
    float voltage[ADC_PORT_CHANNEL_COUNT]{};
    bool valid = false;
};

/** @brief Измерение среднего модуля переменной составляющей тока на AIN1. */
class CurrentSensor {
    public:
        volatile bool data_ready = false; // ISR устанавливает, task сбрасывает перед запуском.
        /** @brief Обслуживает очередное событие АЦП без ожидания. */
        void task();
        /** @brief Задаёт параметры канала.
         * @param channel Индекс от нуля. @param value Настройки.
         * @return Статус проверки. */
        CsStatus set_settings(uint8_t channel, const CsChannelSettings& value);
        /** @brief Читает настройки.
         * @param channel Индекс от нуля. @param value Приёмник настроек.
         * @return Статус чтения. */
        CsStatus get_settings(uint8_t channel, CsChannelSettings& value) const;
        /** @brief Читает готовый результат.
         * @param channel Индекс от нуля. @param amps Ток в А при успехе.
         * @return Статус окна. */
        CsStatus cs_get_mean_abs(uint8_t channel, float& amps) const;
        /** @brief Читает телеметрию. @return Последние напряжения. */
        const CurrentMeasurement& measurement() const { return measurement_; }

    private:
        /** @brief Настройки и результат одного входа. */
        struct Channel {
            CsChannelSettings settings{};
            CsStatus status = CsStatus::NotReady;
            float amps = 0;
        };
        Channel channels_[ADC_PORT_CHANNEL_COUNT]{};
        CurrentMeasurement measurement_{};
        static constexpr uint8_t channel_ = 1; // AIN1, нумерация с нуля.
        static constexpr uint16_t sample_count_ = 128;
        int16_t samples_[sample_count_]{};
        int32_t sum_ = 0;
        uint16_t count_ = 0;
        uint32_t started_ms_ = 0;
        bool pending_ = false;
};
