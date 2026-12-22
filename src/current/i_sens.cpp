/**
 * @file        i_sens.cpp
 * @brief       Драйвер датчика тока
 *
 * @details     Предоставляет API для работы с датчиком тока.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */

 /* Проблема 1, синхронизация с сетью. 
    чтобы измерение было от 0.  
    Добавить защиту по таймауту ы
*/

/* INCLUDE ---------------------------------------------------------------------------*/
#include "i_sens.h"
#include "portable/adc_port.h"
#include <cmath>
#define CS_DEBUG 1

extern ADCPort adc;

/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/

/** @brief Проверяет масштаб и сбрасывает незавершённую серию при смене настроек.
 * @param channel Индекс канала от нуля.
 * @param value Параметры измерения.
 * @return Статус применения. */
CsStatus CurrentSensor::set_settings(uint8_t channel, const CsChannelSettings& value)
{
    if (channel >= ADC_PORT_CHANNEL_COUNT ||
        (value.pga_range != 4.096f && value.pga_range != 2.048f && value.pga_range != 1.024f) ||
        !std::isfinite(value.g_amp) || value.g_amp <= 0 ||
        !std::isfinite(value.k_calib) || value.k_calib <= 0 ||
        !std::isfinite(value.k_sens) || value.k_sens <= 0) {
        #if CS_DEBUG
            Serial.println("[CS] Invalid channel settings");
        #endif
        return CsStatus::InvalidArgument;
    }
    channels_[channel] = Channel{};
    channels_[channel].settings = value;
    if (channel == channel_) {
        measurement_.valid = false;
        count_ = 0;
        sum_ = 0;
        pending_ = false;
    }
    return CsStatus::Ok;
}

/** @brief Читает параметры канала.
 * @param channel Индекс от нуля.
 * @param value Приёмник настроек.
 * @return Статус чтения. */
CsStatus CurrentSensor::get_settings(uint8_t channel, CsChannelSettings& value) const
{
    if (channel >= ADC_PORT_CHANNEL_COUNT) {
        #if CS_DEBUG
            Serial.println("[CS] Invalid settings channel");
        #endif
        return CsStatus::InvalidArgument;
    }
    value = channels_[channel].settings;
    return CsStatus::Ok;
}

/** @brief Копирует только достоверное измерение без доступа к АЦП.
 * @param channel Индекс от нуля.
 * @param amps Средний модуль тока в амперах.
 * @return Статус последней серии. */
CsStatus CurrentSensor::cs_get_mean_abs(uint8_t channel, float& amps) const
{
    if (channel >= ADC_PORT_CHANNEL_COUNT) {
        #if CS_DEBUG
            Serial.println("[CS] Invalid mean current channel");
        #endif
        return CsStatus::InvalidArgument;
    }
    const Channel& input = channels_[channel];
    if (input.status == CsStatus::Ok) {
        amps = input.amps;
    }
    return input.status;
}

/** @brief Запускает одиночное измерение выбранного входа или проверяет его готовность.
 * После 128 отсчётов вычисляет среднее, затем среднее абсолютное отклонение.
 * @return Нет возвращаемого значения. */
void CurrentSensor::task()
{
    Channel& input = channels_[channel_];
    const auto& cfg = input.settings;
    const uint32_t now = millis();
    constexpr auto ok = ADC_PORT_Status::ADC_PORT_OK;
    int16_t sample = 0;

    // Время используется только для защиты от зависания АЦП и частых повторов.
    if (!pending_) {
        if ((input.status == CsStatus::AdcError || input.status == CsStatus::Clipped) &&
            now - started_ms_ < 100U) {
            return;
        }
        // В SingleShot следующий результат появится только после нового запуска.
        data_ready = false;
        started_ms_ = now;
        if (adc.start_sample(channel_, cfg.pga_range) == ok) {
            pending_ = true;
            return;
        }
    }

    const bool ready = pending_ && data_ready;
    const bool timeout = now - started_ms_ >= 20U;
    if (pending_ && !ready && !timeout) {
        return;
    }
    // Проверяем бит OS после спада RDY, чтобы не принять старый код при помехе.
    const auto status = ready ? adc.poll_sample(sample) : ADC_PORT_Status::ADC_PORT_ERROR;
    if (status == ADC_PORT_Status::ADC_PORT_BUSY && !timeout) {
        return;
    }
    pending_ = false;
    if (status != ok || sample == INT16_MAX || sample == INT16_MIN) {
        count_ = 0;
        sum_ = 0;
        measurement_.valid = false;
        input.status = status == ok ? CsStatus::Clipped : CsStatus::AdcError;
        #if CS_DEBUG
            Serial.printf("[CS] AIN%u %s\n", channel_, status == ok ? "clipped" :
                          (!ready && timeout ? "RDY timeout" : "ADC error or timeout"));
        #endif
        return;
    }

    samples_[count_++] = sample;
    sum_ += sample;
    if (count_ < sample_count_) {
        return;
    }

    // Смещение оцениваем по той же серии, сохраняя дробную часть среднего.
    const float zero = static_cast<float>(sum_) / sample_count_;
    float deviation = 0;
    for (const int16_t code : samples_) {
        deviation += std::fabs(code - zero);
    }
    const float mean_abs = deviation / sample_count_;
    const float lsb = cfg.pga_range / 32768.0f;
    const float amps_per_volt = cfg.k_sens * cfg.k_calib / cfg.g_amp;
    input.amps = mean_abs * lsb * amps_per_volt;
    input.status = std::isfinite(input.amps) ? CsStatus::Ok : CsStatus::InvalidArgument;
    measurement_.voltage[channel_] = sample * lsb;
    measurement_.valid = input.status == CsStatus::Ok;
    #if CS_DEBUG
        // Размах сравниваем с осциллографом. RMS считаем по отсчётам без смещения.
        int16_t low = samples_[0];
        int16_t high = samples_[0];
        double squares = 0;
        for (const int16_t code : samples_) {
            if (code < low) low = code;
            if (code > high) high = code;
            const double ac = code - zero;
            squares += ac * ac;
        }
        const double mv = lsb * 1000.0;
        const double rms_mv = std::sqrt(squares / sample_count_) * mv;
        Serial.printf("[CS] AIN%u G=%.1f K=%.4f A/V DC=%.0f mV Vpp=%.1f mV "
                      "Vrms=%.1f mV Irms=%.2f mA mean_abs=%.2f mA\n",
                      channel_, cfg.g_amp, amps_per_volt, zero * mv, (high - low) * mv,
                      rms_mv, rms_mv * amps_per_volt, input.amps * 1000.0);
    #endif
    sum_ = 0;
    count_ = 0;
}
