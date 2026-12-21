/**
 * @file        i_sens.h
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
#define CS_DEBUG 0
extern ADCPort adc;

/* DEFINE ----------------------------------------------------------------------------*/
/* MACRO -----------------------------------------------------------------------------*/
/* TYPEDEF ---------------------------------------------------------------------------*/
/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/
/* VARIABLE --------------------------------------------------------------------------*/
/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/
/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/

void CurrentSensor::task() 
{
    switch (CurrentSensor::state) { 
        
        case cs_state_t::SAMPLING: {
                if (!start_conv) {
                    start_conv = true;
                    ADC_PORT_Status status = adc.port_start(scan_channel_);

                    #if CS_DEBUG
                        if (status == ADC_PORT_Status::ADC_PORT_OK) {
                            Serial.printf("[CS] ADC conversion started on channel %u.\n",
                                          static_cast<unsigned int>(scan_channel_) + 1U);
                        } else if (status == ADC_PORT_Status::ADC_PORT_BUSY) {
                            Serial.println("[CS] ADC is busy; waiting for conversion result.");
                        } else {
                            Serial.printf("[CS] Failed to start ADC conversion, status: %u\n",
                                        static_cast<unsigned int>(status));
                        }
                    #endif

                } else { 
                    
                    if (data_ready) {
                        data_ready = false;
                        start_conv = false;

                        const float voltage = adc.port_read_voltage(scan_channel_);

                        switch (scan_channel_) {
                            case ADC_PORT_Channel::ADC_PORT_CHANNEL_1:
                                measurement_.channel_1_voltage = voltage;
                                scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_2;
                                break;
                            case ADC_PORT_Channel::ADC_PORT_CHANNEL_2:
                                measurement_.channel_2_voltage = voltage;
                                scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_3;
                                break;
                            case ADC_PORT_Channel::ADC_PORT_CHANNEL_3:
                                measurement_.channel_3_voltage = voltage;
                                scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_4;
                                break;
                            case ADC_PORT_Channel::ADC_PORT_CHANNEL_4:
                                measurement_.channel_4_voltage = voltage;
                                scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_1;
                                measurement_.valid = true;
                                sum += voltage;
                                n_cnt++;
                                break;
                            default:
                                scan_channel_ = ADC_PORT_Channel::ADC_PORT_CHANNEL_1;
                                break;
                        }

                        #if CS_DEBUG
                            Serial.println("[CS] ADC conversion result is ready.");
                        #endif
                    }
                }

                if (n_cnt >= N_CNT) {
                    const double average = static_cast<double>(sum) / n_cnt;

                    #if CS_DEBUG
                    Serial.printf("[CS] Average ADC value over %u samples: %.2f counts\n",
                                  static_cast<unsigned int>(n_cnt),
                                  average);
                    #endif

                    sum = 0;
                    n_cnt = 0;

                    float i = (((float)average / 100.0f) * 1000);

                    #if CS_DEBUG
                        Serial.printf("[CS] Current: %.2f A\n", static_cast<double>(i));
                    #endif
                }   

            break;
        }

        case cs_state_t::AVERAGING: {
            /* Расчет RMS тока */
            break;
        }

        case cs_state_t::SAVE_RESULT: {
            /* Сохранение результата */
            break;
        }
    }
}
