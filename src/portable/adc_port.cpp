/**
 * @file        adc_port.cpp
 * @brief       Интерфейс драйвера АЦП
 *
 * @details     Реализует API для работы с различными АЦП.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */
 
/* План разработки ПО по модулю портирвоания различных АЦП.
 *  
 * [] Реализовать функцию инициализации I2C и аппаратной части АЦП.
 * [] Реализвоать функцию конфигурации
 * [] Реализовать функцию запуска работы ацп
 * [] Реализовать функцию чтения статуса занятн канала или нет.
 */ 

/* INCLUDE ---------------------------------------------------------------------------*/
#include "adc_port.h"
#include "ADS1115.h"    /* <- Портируемый АЦП */
#include <Arduino.h>
/* DEFINE ----------------------------------------------------------------------------*/
#define  ADC_PORT_DEBUB 1  /* Включает отладку слоя в последовательный порт */
/* MACRO -----------------------------------------------------------------------------*/
/* TYPEDEF ---------------------------------------------------------------------------*/
/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/
/* VARIABLE --------------------------------------------------------------------------*/
namespace {
    ADS1115::ADS1115_ADC adc(ADS1115::I2CAddress::Gnd);
}

/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/
/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/
ADC_PORT_Status ADCPort::port_init()
{ 
    /** @brief Инициализирует I2C и выбранный пользователем АЦП без задания параметров измерения. */
    status = ADC_PORT_Status::ADC_PORT_ERROR;

#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] Initializing I2C...");
#endif
    if (!Wire.begin()) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] I2C initialization failed.");
#endif
        return status;
    }

#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] I2C initialized.");
    Serial.println("[ADC Port] Checking ADS1115 connection...");
#endif
    if (!adc.isConnected()) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] ADS1115 was not found on I2C.");
#endif
        return status;
    }

#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] Initializing ADS1115...");
#endif
    const ADS1115::Status adc_status = adc.init();
    if (adc_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] ADS1115 initialization failed, status: %u\n",
                      static_cast<unsigned int>(adc_status));
#endif
        return status;
    }

    status = ADC_PORT_Status::ADC_PORT_OK;
#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] ADS1115 initialized successfully.");
#endif
    return status;
}


ADC_PORT_Status ADCPort::port_configure() 
{
    /** @brief Применяет выбранные пользователем параметры АЦП и проверяет результат записи. */
    status = ADC_PORT_Status::ADC_PORT_ERROR;

#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] Configuring ADS1115...");
#endif
    if (!adc.isConnected()) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Configuration failed: ADS1115 is not connected.");
#endif
        return status;
    }

    constexpr ADS1115::Mux adc_mux = ADS1115::Mux::P0_GND;
    constexpr ADS1115::Pga adc_pga = ADS1115::Pga::FSR_4_096V;
    constexpr ADS1115::AdcMode adc_mode = ADS1115::AdcMode::SingleShot;
    constexpr ADS1115::DataRate adc_data_rate = ADS1115::DataRate::SPS_860;
    constexpr ADS1115::CompMode comparator_mode = ADS1115::CompMode::Traditional;
    constexpr ADS1115::CompPolarity comparator_polarity = ADS1115::CompPolarity::ActiveLow;
    constexpr ADS1115::CompLatching comparator_latching = ADS1115::CompLatching::NonLatching;
    constexpr ADS1115::CompQueue comparator_queue = ADS1115::CompQueue::AssertAfter1;

    adc.setMux(adc_mux);
    adc.setPga(adc_pga);
    adc.setAdcMode(adc_mode);
    adc.setDataRate(adc_data_rate);
    adc.setComparatorMode(comparator_mode);
    adc.setComparatorPolarity(comparator_polarity);
    adc.setComparatorLatching(comparator_latching);
    adc.setComparatorQueue(comparator_queue);
    adc.enableConversionReadyPin();

    const ADS1115::Status config_status = adc.uploadConfig();
    if (config_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Configuration failed, status: %u\n",
                      static_cast<unsigned int>(config_status));
#endif
        return status;
    }

    status = ADC_PORT_Status::ADC_PORT_OK;
#if ADC_PORT_DEBUB
    Serial.println("[ADC Port] ADS1115 configuration applied:");
    Serial.println("[ADC Port] MUX=P0_GND, PGA=FSR_4_096V");
    Serial.println("[ADC Port] Mode=SingleShot, data rate=SPS_860");
    Serial.println("[ADC Port] Comparator=Traditional, ActiveLow, NonLatching, disabled");
#endif
    return status;
}

/** @brief Запускает одиночное преобразование на выбранном канале АЦП. */
ADC_PORT_Status ADCPort::port_start(ADC_PORT_Channel channel)
{
    status = ADC_PORT_Status::ADC_PORT_ERROR;

    const uint8_t channel_index = static_cast<uint8_t>(channel);
    if (channel_index >= ADC_PORT_CHANNEL_COUNT) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Conversion start failed: invalid channel.");
#endif
        return status;
    }

    if (!adc.isConnected()) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Conversion start failed: ADS1115 is not connected.");
#endif
        return status;
    }

    ADS1115::AdcMode adc_mode;
    const ADS1115::Status mode_status = adc.getAdcMode(adc_mode);
    if (mode_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Failed to read ADC mode, status: %u\n",
                      static_cast<unsigned int>(mode_status));
#endif
        return status;
    }

    if (adc_mode != ADS1115::AdcMode::SingleShot) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Conversion start failed: ADC is not in single-shot mode.");
#endif
        return status;
    }

    bool conversion_in_progress;
    const ADS1115::Status ready_status = adc.isConversionReady(conversion_in_progress);
    if (ready_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Failed to check conversion status, status: %u\n",
                      static_cast<unsigned int>(ready_status));
#endif
        return status;
    }

    // In this library version, true means the ADS1115 OS bit is 0: a conversion is in progress.
    if (conversion_in_progress) {
        status = ADC_PORT_Status::ADC_PORT_BUSY;
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Conversion start rejected: ADC is busy.");
#endif
        return status;
    }

    const ADS1115::Status start_status = adc.startSingleShotConversion(channel_index);
    if (start_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Conversion start failed, status: %u\n",
                      static_cast<unsigned int>(start_status));
#endif
        return status;
    }

    status = ADC_PORT_Status::ADC_PORT_BUSY;
#if ADC_PORT_DEBUB
    Serial.printf("[ADC Port] Single-shot conversion started on AIN%u.\n",
                  static_cast<unsigned int>(channel_index));
#endif
    return ADC_PORT_Status::ADC_PORT_OK;
}

ADC_PORT_Value ADCPort::port_read_values(ADC_PORT_Channel channel)
{ 
    /** @brief Читает результат готового преобразования указанного канала. */
    // Для однополярного входа ADS1115 отрицательное значение недопустимо; UINT16_MAX — маркер ошибки.
    constexpr ADC_PORT_Value invalid_value = UINT16_MAX;
    static_assert(sizeof(ADC_PORT_Value) == sizeof(int16_t),
                  "ADC_PORT_Value must match ADS1115 conversion width");

    if (status != ADC_PORT_Status::ADC_PORT_BUSY) {
        status = ADC_PORT_Status::ADC_PORT_ERROR;
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read failed: no conversion is awaiting a result.");
#endif
        return invalid_value;
    }

    const uint8_t channel_index = static_cast<uint8_t>(channel);
    if (channel_index >= ADC_PORT_CHANNEL_COUNT) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read failed: invalid channel.");
#endif
        return invalid_value;
    }

    if (!adc.isConnected()) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read failed: ADS1115 is not connected.");
#endif
        return invalid_value;
    }

    ADS1115::Mux expected_mux;
    switch (channel) {
    case ADC_PORT_Channel::ADC_PORT_CHANNEL_1:
        expected_mux = ADS1115::Mux::P0_GND;
        break;
    case ADC_PORT_Channel::ADC_PORT_CHANNEL_2:
        expected_mux = ADS1115::Mux::P1_GND;
        break;
    case ADC_PORT_Channel::ADC_PORT_CHANNEL_3:
        expected_mux = ADS1115::Mux::P2_GND;
        break;
    case ADC_PORT_Channel::ADC_PORT_CHANNEL_4:
        expected_mux = ADS1115::Mux::P3_GND;
        break;
    default:
        return invalid_value;
    }

    ADS1115::Mux active_mux;
    const ADS1115::Status mux_status = adc.getMux(active_mux);
    if (mux_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Failed to read active channel, status: %u\n",
                      static_cast<unsigned int>(mux_status));
#endif
        return invalid_value;
    }

    if (active_mux != expected_mux) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read failed: requested channel is not selected.");
#endif
        return invalid_value;
    }

    bool conversion_in_progress;
    const ADS1115::Status ready_status = adc.isConversionReady(conversion_in_progress);
    if (ready_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Failed to check conversion status, status: %u\n",
                      static_cast<unsigned int>(ready_status));
#endif
        return invalid_value;
    }

    // В текущей версии библиотеки true означает OS=0, то есть преобразование ещё выполняется.
    if (conversion_in_progress) {
        status = ADC_PORT_Status::ADC_PORT_BUSY;
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read deferred: conversion is still in progress.");
#endif
        return invalid_value;
    }

    int16_t raw_value;
    const ADS1115::Status read_status = adc.readConversion(raw_value);
    if (read_status != ADS1115::Status::Ok) {
#if ADC_PORT_DEBUB
        Serial.printf("[ADC Port] Conversion read failed, status: %u\n",
                      static_cast<unsigned int>(read_status));
#endif
        return invalid_value;
    }

    if (raw_value < 0) {
#if ADC_PORT_DEBUB
        Serial.println("[ADC Port] Read failed: negative sample cannot fit ADC_PORT_Value.");
#endif
        return invalid_value;
    }

    status = ADC_PORT_Status::ADC_PORT_OK;
#if ADC_PORT_DEBUB
    Serial.printf("[ADC Port] AIN%u raw value: %d\n",
                  static_cast<unsigned int>(channel_index),
                  static_cast<int>(raw_value));
#endif
    return static_cast<ADC_PORT_Value>(raw_value);
}