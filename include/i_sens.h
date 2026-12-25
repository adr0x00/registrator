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
    float k_calib = 1.0f;
    float k_sens = 41.7f; // Измеренный коэффициент текущего тракта по первой серии испытаний, А/В.
    // Отсечка собственного шума на входе АЦП, 1 мВ RMS.
    float zero_current_cutoff_v = 0.001f;
};

enum class CsStatus : uint8_t { Ok, NotReady, InvalidArgument, AdcError, Clipped };

/** @brief Снимок входных напряжений для существующей телеметрии BLE. */
struct CurrentMeasurement {
    /** @brief Восстанавливает питание до делителя по паре 5 В → 3,3 В.
     * @return Напряжение питания в вольтах при достоверном AIN0. */
    float supply_voltage() const { return voltage[0] * (5.0f / 3.3f); }

    float voltage[ADC_PORT_CHANNEL_COUNT]{};
    float rms_a[ADC_PORT_CHANNEL_COUNT]{}; // Индексы AIN1…AIN3.
    bool channel_valid[ADC_PORT_CHANNEL_COUNT]{};
    bool valid = false;
};

/** @brief Измеряет три фазных тока и постоянное напряжение на AIN0. */
class CurrentSensor {
    public:
        /** @brief Выбирает диапазон питания отдельно от токовых входов. */
        CurrentSensor() { channels_[0].settings.pga_range = 4.096f; }
        volatile bool data_ready = false; // ISR устанавливает, task сбрасывает перед запуском.
        /** @brief Обслуживает очередное событие АЦП без ожидания.
         * @return true после завершения обхода, включая каналы с ошибкой. */
        bool task();
        /** @brief Задаёт параметры канала.
         * @param channel Индекс от нуля. @param value Настройки.
         * @return Статус проверки. */
        CsStatus set_settings(uint8_t channel, const CsChannelSettings& value);
        /** @brief Читает настройки.
         * @param channel Индекс от нуля. @param value Приёмник настроек.
         * @return Статус чтения. */
        CsStatus get_settings(uint8_t channel, CsChannelSettings& value) const;
        /** @brief Читает готовый результат.
         * @param channel Вход 1…3. @param amps Ток в А при успехе.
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
        CurrentMeasurement scan_{}; // Публикуем весь обход после AIN0.
        uint8_t channel_ = 3; // AIN3 → AIN2 → AIN1 → AIN0.
        static constexpr uint16_t sample_count_ = 128;
        int16_t samples_[sample_count_]{};
        int32_t sum_ = 0;
        uint16_t count_ = 0;
        uint32_t started_ms_ = 0;
        bool pending_ = false;
};
