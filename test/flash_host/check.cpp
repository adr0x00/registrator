#include "flash_port.h"
#include "SPI.h"
#include <cstdio>

FakeSpi SPI;
uint32_t clock_ms = 0;
using S = FlashStatus;

/** @brief Завершает команды модели по одной с ограничением числа шагов.
 * @param port Тестируемый порт. @return Последний статус. */
S finish(FlashPort& port)
{
    for (unsigned step = 0; step < 1024; ++step) {
        SPI.busy = false;
        const S status = port.poll();
        if (status != S::Busy) return status;
    }
    return S::Timeout;
}

/** @brief Проверяет распознавание, обмен между страницами и восстановление после ошибок.
 * @return Ноль после всех проверок. */
int main()
{
    auto& port = flash_port();
    FlashInfo info{};
    uint8_t input[128], output[128];
    for (unsigned i = 0; i < sizeof(input); ++i) input[i] = i;
    assert(port.get_info(info) == S::NotReady);
    SPI.id = 0x123456;
    assert(port.init() == S::Unsupported);
    assert(port.erase(0, 4096) == S::NotReady);
    SPI.id = 0;
    assert(port.init() == S::Hardware);
    const unsigned ids[] = {0xEF4016, 0xEF7016, 0xEF4018, 0xEF7018, 0xEF7017, 0xEF4017};
    for (unsigned id : ids) {
        SPI.id = id;
        assert(port.init() == S::Ok && port.get_info(info) == S::Ok);
        assert(info.total_size == (1U << (id & 255)));
        assert(info.page_size == 256 && info.erase_size == 4096 && info.erased_value == 255);
    }
    assert(SPI.writes == 0 && SPI.erases == 0);
    assert(port.read(info.total_size - 1, output, 1) == S::Ok);
    assert(port.read(info.total_size, output, 1) == S::Bounds);
    assert(port.write(info.total_size - 1, input, 2) == S::Bounds);
    assert(port.erase(UINT32_MAX, 4096) == S::Bounds);
    // Эти значения после прежнего сужения давали допустимые смещения или длины.
    constexpr uint64_t wrap = 1ULL << 32;
    assert(port.read(12512512512ULL, output, sizeof(output)) == S::Bounds);
    assert(port.read(wrap, output, 1) == S::Bounds);
    assert(port.write(wrap + 32, input, 1) == S::Bounds);
    assert(port.erase(wrap, 4096) == S::Bounds);
    assert(port.read(0, output, wrap + 1) == S::Bounds);
    assert(port.write(0, input, wrap + 1) == S::Bounds);
    assert(port.erase(0, wrap + 4096) == S::Bounds);
    assert(port.read(1, output, UINT64_MAX) == S::Bounds);
    assert(SPI.writes == 0 && SPI.erases == 0);
    assert(!std::strcmp(flash_status_name(S::Busy), "BUSY"));
    assert(!std::strcmp(flash_status_name(S::Bounds), "BOUNDS"));
    assert(!std::strcmp(flash_status_name(static_cast<S>(255)), "UNKNOWN"));
    assert(port.erase(1, 4096) == S::Align && port.erase(0, 1) == S::Align);
    assert(port.write(0, nullptr, 1) == S::InvalidArgument);
    assert(port.read(0, nullptr, 1) == S::InvalidArgument);
    assert(port.read(0, output, 0) == S::InvalidArgument);
    assert(port.erase(0, 65536 + 32768 + 4096) == S::Started);
    assert(port.poll() == S::Busy && port.init() == S::Busy);
    assert(port.get_info(info) == S::Ok);
    assert(port.read(0, output, 1) == S::Busy && port.write(0, input, 1) == S::Busy);
    assert(finish(port) == S::Ok && SPI.erases == 3 && SPI.bytes[102400] == 0);

    assert(port.write(250, input, 128) == S::Started);
    assert(port.erase(0, 4096) == S::Busy && port.poll() == S::Busy);
    assert(finish(port) == S::Ok && SPI.writes == 2);
    assert(port.read(250, output, 128) == S::Ok && !std::memcmp(input, output, 128));
    assert(SPI.bytes[249] == 255 && SPI.bytes[378] == 255);
    assert(port.write(250, input + 1, 1) == S::NeedsErase);
    assert(port.write(251, input, 1) == S::Started && finish(port) == S::Ok);
    SPI.writable = false;
    assert(port.erase(0, 4096) == S::Protected);
    SPI.writable = true;
    assert(port.write(500, input, 1) == S::Started);
    SPI.bytes[500] = 1;
    assert(finish(port) == S::VerifyError);
    assert(port.init() == S::Ok);
    clock_ms = UINT32_MAX - 2;
    assert(port.erase(0, 4096) == S::Started);
    clock_ms += 5000;
    assert(port.poll() == S::Timeout && port.init() == S::Busy);
    SPI.busy = false;
    assert(port.init() == S::Ok);
    std::puts("FlashPort OK");
}
