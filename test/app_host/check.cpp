#include "app.h"
#include "Arduino.h"
#include "SPI.h"
#include <cassert>
#include <cstdio>

FakeSpi SPI;
uint32_t clock_ms = 0;

/** @brief Передаёт один обход АЦП и делает один проход приложения.
 * @param app Регистратор. @param ms Время. @param amps Ток фазы B.
 * @param volts Напряжение источника. */
void measure(Registrator& app, uint32_t ms, float amps, float volts = 5)
{
    clock_ms = ms;
    app.analog.inface_update_currents({0, amps, 0});
    app.analog.inface_update_power_voltage(volts);
    app.loop();
}

/** @brief Имитирует работу шины во время сканирования и записи.
 * @param app Регистратор. */
void service(Registrator& app)
{
    for (unsigned i = 0; i < 34000; ++i) {
        SPI.busy = false;
        app.loop();
    }
}

/** @brief Проверяет реальные кадры приложения и продолжение ID после перезапуска.
 * @return Ноль при успехе. */
int main()
{
    std::memset(SPI.bytes, 255, sizeof(SPI.bytes));
    Registrator app;
    app.time.set_provider(millis);
    app.init();
    clock_ms = 6000;
    app.loop();
    measure(app, 7000, 3);
    measure(app, 8000, 3);
    measure(app, 9000, 25);
    measure(app, 14000, 21);
    measure(app, 15000, 0);
    measure(app, 20000, 0);
    measure(app, 21000, 0, 0);
    measure(app, 26000, 0, 0);
    measure(app, 29000, 0);
    assert(!SPI.writes);
    service(app);
    assert(app.journal.get_stats().count == 6);
    JournalRecord frames[8];
    uint32_t n = 0;
    assert(app.journal.read_latest(frames, 8, n) == JournalStatus::Ok && n == 6);
    const unsigned codes[] = {4, 1, 6, 2, 3, 4};
    for (unsigned i = 0; i < n; ++i) {
        assert(frames[i].bytes[4] == codes[i] && frames[i].bytes[0] == i + 1);
    }
    assert(frames[0].bytes[7] == uint8_t(1798020000U + 7));
    assert(frames[1].bytes[15] == 44 && frames[1].bytes[16] == 1);
    assert(frames[2].bytes[17] == 196 && frames[2].bytes[18] == 9);
    assert(frames[3].bytes[11] == 7 && frames[3].bytes[17] == 196);
    assert(frames[5].bytes[11] == 3);

    Registrator reboot;
    reboot.time.set_provider(millis);
    reboot.init();
    measure(reboot, 30000, 0);
    service(reboot);
    assert(reboot.journal.get_stats().newest_id == 7);
    assert(reboot.journal.get_stats().count == 7 && SPI.erases == 0);
    std::puts("Application + Journal OK");
}
