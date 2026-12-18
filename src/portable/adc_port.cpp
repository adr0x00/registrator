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