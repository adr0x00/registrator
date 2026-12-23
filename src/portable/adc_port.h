/**
 * @file        adc_port.h
 * @brief       Универсальный интерфейс порта АЦП
 *
 * @details     Объявляет общий API для работы с четырьмя каналами АЦП.
 *              Настройка конкретного АЦП выполняется внутри реализации функций.
 *              особенность в том что функции не имеет реализации, это определяет пользователей и его используемые АЦП.
 *              
 *              TODO: Ввести аппаратное прерывание и функцию callback для обработки события.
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

struct adc_group_t {
    ADC_PORT_Status status;
    float ch[ADC_PORT_CHANNEL_COUNT];
};

/** @brief Абстрактный класс АЦП */
class ADCPort {
    public:
        /** @brief Запускает одно преобразование.
         * @param channel Номер входа от нуля. @param range Диапазон в В.
         * @return Статус запуска. */
        ADC_PORT_Status start_sample(uint8_t channel, float range);
        /** @brief Проверяет готовность без ожидания.
         * @param sample Отсчёт при успехе.
         * @return Готовность, занятость или ошибка шины. */
        ADC_PORT_Status poll_sample(int16_t& sample);
        /** @brief Инициализирует i2c / spi / и конкретный АЦП. */
        ADC_PORT_Status port_init();
        
        /** @brief Настраивает конкретный АЦП */
        ADC_PORT_Status port_configure();
        
        /** @brief Запускает опрос всех каналов АЦП */
        ADC_PORT_Status port_start(ADC_PORT_Channel channel);

        /** @brief Возвращает данные всех каналов и статус чтения. */
        ADC_PORT_Value port_read_values(ADC_PORT_Channel channel);
        
        /** @brief Возвращает напряжение считанное с канала */
        float port_read_voltage(ADC_PORT_Channel channel);

        /** @brief Чтение сразу всех каналов */
        adc_group_t port_read_all_voltage(void);
        
        /** @brief Запускает опрос всех каналов АЦП */
        ADC_PORT_Status port_all_start(void);
        
    private: 
        ADC_PORT_Status status;
};
