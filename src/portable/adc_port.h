/**
 * @file        adc_port.h
 * @brief       Универсальный интерфейс порта АЦП
 *
 * @details     Объявляет общий API для работы с четырьмя каналами АЦП.
 *              Настройка конкретного АЦП выполняется внутри реализации функций.
 *              особенность в том что функции не имеет реализации, это определяет пользователей и его используемые АЦП.
 */
#pragma  once
#include <stdint.h>

#define  ADC_PORT_CHANNEL_COUNT  4
using    ADC_PORT_Value          = uint16_t;

enum class ADC_PORT_Status : uint8_t {
    ADC_PORT_ERROR,
    ADC_PORT_OK,
    ADC_PORT_BUSY
};

enum class ADC_PORT_Channel : uint8_t {
    ADC_PORT_CHANNEL_1,
    ADC_PORT_CHANNEL_2,
    ADC_PORT_CHANNEL_3,
    ADC_PORT_CHANNEL_4,
    ADC_PORT_ALL_CHANNEL
};

/** @brief Абстрактный класс АЦП */
class ADCPort {
    public:
        /** @brief Инициализирует i2c / spi / и конкретный АЦП. */
        ADC_PORT_Status port_init();
        
        /** @brief Настраивает конкретный АЦП */
        ADC_PORT_Status port_configure();
        
        /** @brief Запускает опрос всех каналов АЦП */
        ADC_PORT_Status port_start(ADC_PORT_Channel channel);

        /** @brief Возвращает статус опроса. */
        ADC_PORT_Status adc_port_get_busy();

        /** @brief Возвращает данные всех каналов и статус чтения. */
        ADC_PORT_Value port_read_values(ADC_PORT_Channel channel);

    private: 
        ADC_PORT_Status status;
        ADC_PORT_Value channel[ADC_PORT_CHANNEL_COUNT];
};