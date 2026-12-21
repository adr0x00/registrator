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
#define N_CNT 17 
/* INCLUDE ---------------------------------------------------------------------------*/
/* DEFINE ----------------------------------------------------------------------------*/
/* MACRO -----------------------------------------------------------------------------*/
/* TYPEDEF ---------------------------------------------------------------------------*/
/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/
/* VARIABLE --------------------------------------------------------------------------*/
/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/
/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/

enum class cs_state_t : uint8_t { 
    SAMPLING,       /* */
    AVERAGING,      /* */
    SAVE_RESULT     /* */
};

/** @brief Значения настроек измерения */
struct cs_settings_t {

};

/**
 * @brief Последний полный снимок напряжений всех каналов АЦП.
 */
struct CurrentMeasurement {
    float channel_1_voltage = 0.0f;
    float channel_2_voltage = 0.0f;
    float channel_3_voltage = 0.0f;
    float channel_4_voltage = 0.0f;
    bool valid = false;
};

class CurrentSensor {
    
    public:
        int64_t s_sqr = 0;              /* Сумма квадратов */
        uint32_t period_timer = 0;      
        volatile bool data_ready = false;
        bool start_conv = false;
        bool end_meas_prd = false;
        uint8_t n_cnt = 0;              /* Число отсчетов */
        float sum = 0;                  /* Сумма всех отсчетов */

        /** @brief Выполняет один шаг последовательного опроса ADC. */
        void task();

        /** @brief Возвращает последний полный снимок напряжений ADC. */
        const CurrentMeasurement& measurement() const { return measurement_; }

    private: 
        cs_state_t state = cs_state_t::SAMPLING;
        ADC_PORT_Channel scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_1;
        CurrentMeasurement measurement_{};
        
};
