/**
 * @file        app.cpp
 * @brief       Бизнес логика приложения
 *
 * @details     Реализует логику работы приложения.
 *              
 * @author      Benca Roman
 * @date        22 нояб. 2026 г.
 */

/* INCLUDE ---------------------------------------------------------------------------*/
#include "app.h"
#include <cmath>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>
#define SIM  0
#if !SIM 
    #include <Arduino.h>
#endif
/* TODO: Добавить if чтобы можно было конфигурировать функционал программы
 * что фиксировать а что нет. */

/* DEFINE ----------------------------------------------------------------------------*/
/* MACRO -----------------------------------------------------------------------------*/
/* TYPEDEF ---------------------------------------------------------------------------*/
/* PROTOTYPE FUNCTIONS ---------------------------------------------------------------*/
/* VARIABLE --------------------------------------------------------------------------*/
/* PRIVATE FUNCTIONS -----------------------------------------------------------------*/
/* PUBLIC FUNCTIONS ------------------------------------------------------------------*/

void Registrator::init() {

    // fsm.set_state(RegFSM::State::IDLE);
    // power_status_ = PowerStatus::MAINS_OK;
    // last_poll_time = get_time_ms();
    // current_condition_since_ = 0;
    // current_condition_latched_ = false;
    // power_loss_since_ = 0;
    // power_loss_pending_ = false;
    // power_status_initialized_ = false;
    // mains_connected_ = false;
    // battery_low_logged_ = false;
    // ble_advertising_ = false;
    // ble_connected_ = false;
}

void Events::log(List event, const PhaseCurrents* currents)
{
    static constexpr const char* event_names[] = {
        "UNKNOWN",
        "WORK_CYCLE_START",
        "WORK_CYCLE_CURRENT_SAMPLE",
        "WORK_CYCLE_END",
        "MAINS_CONNECTED",
        "MAINS_DISCONNECTED",
        "LOW_BACKUP_BATTERY",
        "BLE_SESSION_START",
        "BLE_SESSION_END",
        "SETTINGS_CHANGED",
        "LOG_ERASE_ATTEMPT",
        "OVERLOAD",
        "DEVICE_LEFT_NETWORK",
        "TAMPER_DETECTED"
    };

    const uint8_t event_index = static_cast<uint8_t>(event);
    const uint8_t event_count = static_cast<uint8_t>(List::COUNT);
    const char* name = event_names[event_index < event_count ? event_index : 0];

#if SIM
    std::cout << name;

    if (currents != nullptr) {
        std::cout << " | I_A=" << currents->a
                  << " A, I_B=" << currents->b
                  << " A, I_C=" << currents->c << " A";
    }

    std::cout << '\n';
#else
    if (currents != nullptr) {
        Serial.printf("%s | I_A=%.2f A, I_B=%.2f A, I_C=%.2f A\n",
                      name, currents->a, currents->b, currents->c);
    } else {
        Serial.println(name);
    }
#endif
}



/* 
 TODO: Возможно измерение тока это таск с своимими состояниями, 
       и BLE с сетью тоже. надо обдумать этот момент.
*/
void Registrator::loop() {

    /** @brief Проверка сети */
    const bool raw_power_lost = analog.mains_status() == MainsStatus::MAINS_MISS;
    
    if (power_loss_timer_.check(raw_power_lost, 
                                time.now(), 
                                settings.power_loss_confirm_time_ms) && !is_power_lost_) 
    {   
        is_power_lost_ = true;
        events.log(Events::List::MAINS_DISCONNECTED, nullptr);
        fsm.set_state(RegFSM::State::DATASAVE);
    } 
    else if (!raw_power_lost && is_power_lost_) 
    {
        is_power_lost_ = false;
        events.log(Events::List::MAINS_CONNECTED, nullptr);
        fsm.set_state(RegFSM::State::IDLE);
    }

    /** @brief Измерение тока */
    const PhaseCurrents currents = analog.currents();

    /** @brief Обработка FSM */
    switch (fsm.get_state()) {
       
        case RegFSM::State::IDLE: {

            bool cond = analog.currents().max() > settings.idle_current;
            bool is_start_cycle = idle_timer_.check(cond, time.now(), settings.idle_hold_time_ms);
        
            if ( is_start_cycle ) 
            {
                idle_timer_.reset();
                fsm.set_state(RegFSM::State::WORK);
                events.log(Events::List::WORK_CYCLE_START, &currents);
            }
            break;
        }

        case RegFSM::State::WORK: {

            const float current = currents.max();

            if (overload_timer_.check( current >= settings.overload_current_a,
                                       time.now(),
                                       settings.overload_duration_sec * 1000U)) 
            {
                events.log(Events::List::OVERLOAD, &currents);
                overload_timer_.reset();
            }

            if (tech_pause_timer_.check( current <= settings.idle_current,
                                         time.now(),
                                         settings.tech_pause_time_sec * 1000U)) 
            {
                events.log(Events::List::WORK_CYCLE_END, &currents);
                tech_pause_timer_.reset();
                fsm.set_state(RegFSM::State::IDLE);
                break;
            }

            const uint32_t sample_period_ms = settings.save_sample_per_sec > 0
                ? std::max<uint32_t>(1U, 1000U / settings.save_sample_per_sec)
                : 1000U;

            if (measure_timer_.check(true, time.now(), sample_period_ms)) 
            {
                measure_timer_.reset();
                events.log(Events::List::WORK_CYCLE_CURRENT_SAMPLE, &currents);
            }

            break;
        }

        case RegFSM::State::DATASAVE: {
            /* Реклама, ожидаем соединения, передача данных */
            /* Хорошо подумать над BLE интрейесом, как данные и какие структуры будут использоваться для передачи?*/
            break;
        }

        default:
            break;
    }
}
