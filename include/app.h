/**
 * @file        app.h
 * @brief       Бизнес логика приложения
 *
 * @details     Предоставляет API для работы с бизнес логикой приложения.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */

 #pragma once

/* INCLUDE ---------------------------------------------------------------------------*/
#include <cstdint>
#include <algorithm>

/* DEFINE ----------------------------------------------------------------------------*/
#define DEFAULT_SETTINGS_IDLE_CURRENT               1.0f    /* Ток холостого хода, А */
#define DEFAULT_SETTINGS_IDLE_HOLD_TIME_MS          1000u   /* Время удержания > холостого хода, мс */
#define DEFAULT_SETTINGS_TECH_PAUSE_TIME_SEC        5u      /* Время технологической паузы, сек */
#define DEFAULT_SETTINGS_OVERLOAD_CURRENT_A         20.0f   /* Ток перегрузки инструмента, А */
#define DEFAULT_SETTINGS_OVERLOAD_DURATION_SEC      5u      /* Длительность перегрузки для фиксации, сек */
#define DEFAULT_SETTINGS_POWER_LOSS_CONFIRM_TIME_MS 5000u   /* Задержка подтверждения потери сети, мс */
#define DEFAULT_SETTINGS_SAVE_SAMPLE_PER_SEC        10u     /* Частота сохранения в журнал, раз/сек */

/* MACRO -----------------------------------------------------------------------------*/

/* TYPEDEF ---------------------------------------------------------------------------*/
 /** @brief Токи по трём фазам (RMS) */

struct PhaseCurrents {
    float a = 0, b = 0, c = 0;
    float max() const { return std::max({a, b, c}); }
};

/** @brief Состояние питания */
enum class MainsStatus {
    MAINS_OK,    // Сеть присутствует
    MAINS_MISS,  // Сеть отсутствует
};

/** @brief Значения настроек регистратора */
struct RegSettings {
    float    idle_current               = DEFAULT_SETTINGS_IDLE_CURRENT;
    uint32_t idle_hold_time_ms          = DEFAULT_SETTINGS_IDLE_HOLD_TIME_MS;
    uint32_t tech_pause_time_sec        = DEFAULT_SETTINGS_TECH_PAUSE_TIME_SEC;
    float    overload_current_a         = DEFAULT_SETTINGS_OVERLOAD_CURRENT_A;
    uint32_t overload_duration_sec      = DEFAULT_SETTINGS_OVERLOAD_DURATION_SEC;
    uint32_t power_loss_confirm_time_ms = DEFAULT_SETTINGS_POWER_LOSS_CONFIRM_TIME_MS;
    uint32_t save_sample_per_sec        = DEFAULT_SETTINGS_SAVE_SAMPLE_PER_SEC;

    /** @brief Сброс настроек к заводским значениям */
    void set_defaults() {
        *this = RegSettings{};
    }
};

/** @brief Конечный автомат регистратора */

class RegFSM { 

    public:
        /** @brief Состояния регистратора */
        enum class State {
            IDLE,       // Ожидание, холостой ход инструмента.
            WORK,       // Инструмент в рабочем режиме
            DATASAVE,   // Сети нет, на паузе. или выключено
            STATE_COUNT
        };

        State get_state() const { return state_; }
        
        void set_state(State new_state) { 
            state_ = (state_ >= RegFSM::State::STATE_COUNT) 
                      ? RegFSM::State::IDLE : new_state;
        }
            
        const char* get_state_str() const {
            switch (state_) {
                case State::IDLE:     return "IDLE";
                case State::WORK:     return "WORK";
                case State::DATASAVE: return "DATASAVE";
                default:              return "UNKNOWN";
            }
        }

    private:
        State state_ = RegFSM::State::IDLE;
};



/** @brief Аналоговые входы: измерения и последние значения 
 * интерфейс позвоялет обновлять данные от симулятора, и найтоящего ацп
*/
class AnalogInput {

    public:
        PhaseCurrents currents()   { return currents_; }
        float power_voltage()      { return power_voltage_; }

        MainsStatus mains_status() const {
            return (power_voltage_ >= 4.5f) 
                    ? MainsStatus::MAINS_OK : 
                      MainsStatus::MAINS_MISS;
        }

    
        void inface_update_currents(const PhaseCurrents& c) { currents_ = c; }
        void inface_update_power_voltage(float v)           { power_voltage_ = v; }

    private:
        PhaseCurrents currents_{};       /**< ток по 3 фазам */
        float power_voltage_ = 0.0f;     /**< напряжение питания, В */
};

/** @brief Класс событий, фиксация, логика обнаружения */

class Events { 
    
    public: 
        /** @brief Список фиксируемых события */
        enum class List {
            UNKNOWN = 0,               // Неизвестное событие / значение по умолчанию

            // Рабочий цикл
            WORK_CYCLE_START,          // Фиксация начала рабочего цикла
            WORK_CYCLE_CURRENT_SAMPLE, // Фиксация колебаний тока внутри рабочего цикла
            WORK_CYCLE_END,            // Фиксация конца рабочего цикла

            // Питание и батарея
            MAINS_CONNECTED,           // Подключение к внешней сети 400V / 220V
            MAINS_DISCONNECTED,        // Отключение от внешней сети 400V / 220V
            LOW_BACKUP_BATTERY,        // Низкий заряд резервного источника (батареи)

            // Связь и безопасность
            BLE_SESSION_START,         // Начало сеанса связи (подключение смартфона)
            BLE_SESSION_END,           // Окончание сеанса связи (отключение смартфона)
            SETTINGS_CHANGED,          // Изменение настроек прибора
            LOG_ERASE_ATTEMPT,         // Попытка стирания журнала
            OVERLOAD,                  // Перегрузка по току/мощности (> 20А)
            DEVICE_LEFT_NETWORK,       // Устройство покинуло сеть (пропало с объекта)
            TAMPER_DETECTED,           // Вскрытие корпуса

            COUNT                      // Служебное поле: общее количество событий
        };
        
        /** @brief Интерфейс журанала  */
        void log(List event, const PhaseCurrents* currents = nullptr);

}; 

/** @brief Источник времени и отсчёт интервалов (в миллисекундах) */

class Timebase {

    public:
        
        using TimeFn = uint32_t (*)(); 

        /** @brief Задать источник времени (HAL_GetTick на МК) */
        void set_provider(TimeFn fn) { fn_ = fn; }

        /** @brief Текущее время, мс. Без источника возвращает 0 */
        uint32_t now() const { return fn_ ? fn_() : 0; }

    private:

        TimeFn fn_ = nullptr;
};


/** @brief Управление BLE: реклама, состояние соединения, передача данных / прием данных */
class Ble {

    public:

    private:
};

/** @brief Программный таймер  */
class TonTimer {
    public:
        bool check(bool condition, uint32_t now_ms, uint32_t delay_ms) {
            if (!condition) {
                reset();
                return false;
            }
            if (!is_running_) {
                start_time_ms_ = now_ms;
                is_running_ = true;
            }
            return static_cast<uint32_t>(now_ms - start_time_ms_) >= delay_ms;
        }

        void reset() {
            is_running_ = false;
            start_time_ms_ = 0;
        }

    private:
        uint32_t start_time_ms_ = 0;
        bool is_running_ = false;
};

/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/

/* VARIABLE --------------------------------------------------------------------------*/

/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/

/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/

class Registrator {
    public:

        RegFSM fsm;
        Timebase time;
        AnalogInput analog;
        RegSettings settings;
        Events events;
        Ble ble;
        
        void init();    /** @brief Инициализация приложения */
        void loop();    /** @brief Основной цикл приложения */

    private:
        TonTimer idle_timer_;
        TonTimer tech_pause_timer_;
        TonTimer overload_timer_;
        TonTimer power_loss_timer_;
        TonTimer measure_timer_;
        bool is_power_lost_ = false;
};