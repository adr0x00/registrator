/**
 * @file        adc_port.h
 * @brief       Интерфейс драйвера АЦП
 *
 * @details     Предоставляет API для работы с различными АЦП.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */

/* INCLUDE ---------------------------------------------------------------------------*/
#include <stdbool.h>
/* DEFINE ----------------------------------------------------------------------------*/
/* MACRO -----------------------------------------------------------------------------*/
/* TYPEDEF ---------------------------------------------------------------------------*/
/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/
/* VARIABLE --------------------------------------------------------------------------*/
/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/

/** @brief Коды ошибок слоя */
enum class ADC_PORT_Status {
    ADC_PORT_ERROR,  /* Ошибка */ 
    ADC_PORT_OK,     /* Инструмент в рабочем режиме */ 
    ADC_PORT_BUSY    /* Преобразование занято */
};

/** @brief Коды ошибок слоя */
enum class ADC_PORT_Channel {
    ADC_PORT_CHANNEL_1,  
    ADC_PORT_CHANNEL_2,  
    ADC_PORT_CHANNEL_3,
    ADC_PORT_CHANNEL_4,
};

ADC_PORT_Status adc_port_init(void);
ADC_PORT_Status adc_port_configure(void);
ADC_PORT_Status adc_port_start_poll(ADC_PORT_Channel ch);
ADC_PORT_Status adc_port_get_busy(ADC_PORT_Channel ch);

/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/