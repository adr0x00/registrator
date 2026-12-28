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
#include <Arduino.h>

#ifndef APP_SERIAL
    #define APP_SERIAL 1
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

/** @brief Переводит амперы в сотые доли без переполнения поля журнала.
 * @param amps Измеренный ток. @return Ток в сотых долях ампера. */
static uint16_t centiamps(float amps)
{
    if (!std::isfinite(amps) || amps <= 0) return 0;
    return static_cast<uint16_t>(std::lround(std::min(amps, 655.35f) * 100.0f));
}

/** @brief Запускает восстановление. При занятости памяти повторит попытку в loop. */
void Registrator::init()
{
    const auto status = journal.init();
    journal_started_ = status == JournalStatus::Started;
    journal_failed_ = !journal_started_ && status != JournalStatus::Busy;
    #if APP_SERIAL
        if (journal_failed_) Serial.printf("[APP] Journal init failed (%u)\n", unsigned(status));
        if (journal_started_) Serial.println("[APP] Journal scanning");
    #endif
}

/** @brief Копирует номера из настроек в момент формирования события.
 * @param event Событие. @return Ничего. */
void Registrator::stamp_event(JournalEvent& event) const
{
    event.object_id = settings.object_id;
    event.tool_id = settings.tool_id;
}

/** @brief Передаёт событие напрямую в очередь, включая период сканирования Flash.
 * @param event Событие с уже рассчитанными физическими величинами. */
void Registrator::record(const JournalEvent& event)
{
    JournalEvent snapshot = event;
    stamp_event(snapshot);
    const auto status = journal.write(snapshot, true);
    if (status == JournalStatus::Started) journal_pending_ = true;
    #if APP_SERIAL
        Serial.printf("[APP] event=0x%02X object=%u tool=%u RMS=%.2f A peak=%.2f A duration=%lu s %s (%u)\n",
                      unsigned(event.code), unsigned(snapshot.object_id), unsigned(snapshot.tool_id),
                      event.rms_ca / 100.0, event.peak_ca / 100.0,
                      static_cast<unsigned long>(event.duration_s),
                      status == JournalStatus::Started ? "queued" : "NOT SAVED", unsigned(status));
    #else
        (void)status;
    #endif
}

/** @brief Завершает рабочий цикл без включения технологической паузы.
 * Среднее по времени вычисляется по квадратам действующих значений тока. */
void Registrator::finish_cycle()
{
    JournalEvent event;
    event.code = EventCode::WorkEnd;
    event.duration_s = active_ms_ / 1000U;
    event.rms_ca = centiamps(active_ms_ ? std::sqrt(square_ms_ / active_ms_) : peak_a_);
    event.peak_ca = centiamps(peak_a_);
    event.energy_wh = static_cast<uint32_t>(std::min(energy_wh_, double(UINT32_MAX)));
    record(event);
    tech_pause_timer_.reset();
    overload_timer_.reset();
    overload_peak_a_ = 0;
}

/** @brief Записывает последний RMS по расписанию с накоплением дробной части периода.
 * Границы рабочего сеанса по-прежнему фиксируются событиями WORK_START и WORK_END.
 * @param now_ms Текущее время в миллисекундах. @param current Текущий RMS-ток. */
void Registrator::record_microcycle(uint32_t now_ms, float current)
{
    const uint32_t elapsed = now_ms - microcycle_tick_ms_;
    if (!elapsed) return;
    microcycle_tick_ms_ = now_ms;
    microcycle_phase_ += elapsed * settings.save_sample_per_sec;
    #if APP_SERIAL
        // Считаем подтверждения Flash за фактическое время между отчётами.
        const uint32_t report_ms = now_ms - report_start_ms_;
        if (report_ms >= 1000U) {
            const uint32_t saved = journal.saved_microcycles();
            Serial.printf("[APP] Microcycles target=%u/s saved=%.1f/s missed=%u\n",
                          unsigned(settings.save_sample_per_sec),
                          (saved - report_saved_base_) * 1000.0 / report_ms,
                          unsigned(report_missed_));
            report_start_ms_ = now_ms;
            report_saved_base_ = saved;
            report_missed_ = 0;
        }
    #endif
    if (microcycle_phase_ < 1000U) return;
    #if APP_SERIAL
        // За один проход отправляется максимум один из наступивших микроциклов.
        report_missed_ += microcycle_phase_ / 1000U - 1U;
    #endif
    microcycle_phase_ %= 1000U;

    JournalEvent event;
    event.code = EventCode::Microcycles;
    event.duration_s = (now_ms - microcycle_last_ms_) / 1000U;
    event.rms_ca = centiamps(current);
    event.peak_ca = centiamps(current);
    event.extra[0] = microcycle_fresh_ ? 1 : 0;
    stamp_event(event);
    // Печать каждого микроцикла при 9600 бод блокирует измерения и запись.
    if (journal.write(event, true) != JournalStatus::Started) {
        #if APP_SERIAL
            ++report_missed_;
        #endif
        return;
    }
    microcycle_fresh_ = false;
    microcycle_last_ms_ = now_ms;
}

/** @brief Обслуживает Flash на каждом проходе, а пороги проверяет на новых измерениях.
 * Потерю питания обрабатывает независимо от наличия достоверных токов. */
void Registrator::loop()
{
    if (!journal_started_ && !journal_failed_) init();
    if (journal_started_ && !journal_failed_) {
        const auto status = journal.task();
        if (status == JournalStatus::Ok && journal_pending_) {
            journal_pending_ = false;
            #if APP_SERIAL
                const auto stats = journal.get_stats();
                Serial.printf("[APP] Journal saved, newest=%lu count=%lu\n",
                              static_cast<unsigned long>(stats.newest_id),
                              static_cast<unsigned long>(stats.count));
            #endif
        } else if (status != JournalStatus::Ok && status != JournalStatus::Busy) {
            journal_failed_ = true;
            #if APP_SERIAL
                Serial.printf("[APP] Journal stopped (%u)\n", unsigned(status));
            #endif
        }
    }

    const uint32_t now = time.now();
    const bool fresh = analog.new_currents_;
    analog.new_currents_ = false;
    if (analog.new_voltage_) {
        analog.new_voltage_ = false;
        const bool lost = analog.mains_status() == MainsStatus::MAINS_MISS;
        const bool confirmed = power_loss_timer_.check(lost, now, settings.power_loss_confirm_time_ms);
        if (confirmed && !is_power_lost_) {
            if (fsm.get_state() == RegFSM::State::WORK) finish_cycle();
            is_power_lost_ = true;
            disconnected_ms_ = now;
            idle_timer_.reset();
            fsm.set_state(RegFSM::State::DATASAVE);
            JournalEvent event;
            event.code = EventCode::PowerOff;
            record(event);
        } else if (!lost && (!have_voltage_ || is_power_lost_)) {
            JournalEvent event;
            event.code = EventCode::PowerOn;
            if (is_power_lost_) event.duration_s = (now - disconnected_ms_) / 1000U;
            record(event);
            is_power_lost_ = false;
            fsm.set_state(RegFSM::State::IDLE);
        }
        if (!lost || confirmed) have_voltage_ = true;
    }
    if (!have_voltage_ || is_power_lost_) return;
    if (!fresh) {
        if (fsm.get_state() == RegFSM::State::WORK) record_microcycle(now, previous_a_);
        return;
    }

    const float current = analog.currents().max();
    const bool active = current > settings.idle_threshold_a();
    if (fsm.get_state() == RegFSM::State::IDLE) {
        if (!idle_timer_.check(active, now, settings.idle_hold_time_ms)) return;
        idle_timer_.reset();
        fsm.set_state(RegFSM::State::WORK);
        previous_ms_ = now;
        microcycle_last_ms_ = now;
        microcycle_tick_ms_ = now;
        microcycle_phase_ = 0;
        #if APP_SERIAL
            report_start_ms_ = now;
            report_saved_base_ = journal.saved_microcycles();
            report_missed_ = 0;
        #endif
        previous_a_ = peak_a_ = current;
        active_ms_ = 0;
        square_ms_ = 0;
        JournalEvent event;
        event.code = EventCode::WorkStart;
        event.rms_ca = centiamps(current);
        record(event);
    }

    // До новой выборки используем предыдущее измерение. Номинальное напряжение 230 В.
    const uint32_t elapsed = now - previous_ms_;
    if (previous_a_ > settings.idle_threshold_a()) {
        active_ms_ += elapsed;
        square_ms_ += double(previous_a_) * previous_a_ * elapsed;
        energy_wh_ += 230.0 * previous_a_ * elapsed / 3600000.0;
    }
    previous_ms_ = now;
    previous_a_ = current;
    peak_a_ = std::max(peak_a_, current);
    microcycle_fresh_ = true;
    record_microcycle(now, current);

    const bool overloaded = current >= settings.overload_current_a;
    overload_peak_a_ = overloaded ? std::max(overload_peak_a_, current) : 0;
    if (overload_timer_.check(overloaded, now, settings.overload_duration_sec * 1000U)) {
        JournalEvent event;
        event.code = EventCode::Overload;
        event.duration_s = settings.overload_duration_sec;
        event.peak_ca = centiamps(overload_peak_a_);
        record(event);
        overload_timer_.reset();
        overload_peak_a_ = 0;
    }
    if (tech_pause_timer_.check(!active, now, settings.tech_pause_seconds() * 1000U)) {
        finish_cycle();
        fsm.set_state(RegFSM::State::IDLE);
    }
}
