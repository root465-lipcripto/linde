#include "linde/fifo_model.hpp"
#include "linde/timer_model.hpp"
#include "linde_fifo.h"
#include "linde_timer.h"
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
int timer_read(void *context, std::uint32_t address, std::uint32_t *value) {
    return value == nullptr ? LINDE_EINVAL : static_cast<linde::TimerModel *>(context)->read(address, *value);
}
int timer_write(void *context, std::uint32_t address, std::uint32_t value) {
    return static_cast<linde::TimerModel *>(context)->write(address, value);
}
int fifo_read(void *context, std::uint32_t address, std::uint32_t *value) {
    return value == nullptr ? LINDE_EINVAL : static_cast<linde::FifoModel *>(context)->read(address, *value);
}
int fifo_write(void *context, std::uint32_t address, std::uint32_t value) {
    return static_cast<linde::FifoModel *>(context)->write(address, value);
}
}

int main() {
    try {
        linde::TimerModel timer;
        const struct linde_bus timer_bus{&timer, timer_read, timer_write};
        std::uint32_t value = 0;
        require(linde_timer_set_compare(&timer_bus, 1U) == LINDE_OK, "timer compare write");
        require(linde_timer_start(&timer_bus) == LINDE_OK, "timer start");
        require(linde_timer_read_counter(&timer_bus, &value) == LINDE_OK && value == 0U, "timer first cycle");
        require(!timer.irq(), "timer interrupt must not assert one cycle early");
        require(linde_timer_read_counter(&timer_bus, &value) == LINDE_OK && value == 1U, "timer second cycle");
        require(timer.irq(), "timer compare interrupt");
        require(linde_timer_ack_irq(&timer_bus) == LINDE_OK && !timer.irq(), "timer W1C acknowledge");
        require(timer_write(&timer, LINDE_TIMER_COUNTER, 0U) == LINDE_EBUS, "timer read-only write error");
        require(linde_timer_read_counter(nullptr, &value) == LINDE_EINVAL, "timer null bus");

        linde::FifoModel fifo;
        fifo.reset();
        const struct linde_bus fifo_bus{&fifo, fifo_read, fifo_write};
        const std::array<std::uint32_t, 4> values{0x11U, 0x22U, 0x33U, 0x44U};
        for (const auto item : values) require(linde_fifo_write(&fifo_bus, item) == LINDE_OK, "FIFO enqueue");
        int full = 0;
        std::uint32_t occupancy = 0;
        require(linde_fifo_is_full(&fifo_bus, &full) == LINDE_OK && full == 1, "FIFO full status");
        require(linde_fifo_occupancy(&fifo_bus, &occupancy) == LINDE_OK && occupancy == 4U, "FIFO occupancy");
        require(linde_fifo_write(&fifo_bus, 0x55U) == LINDE_EBUS, "FIFO overflow error");
        for (const auto item : values) {
            value = 0;
            require(linde_fifo_read(&fifo_bus, &value) == LINDE_OK && value == item, "FIFO ordering");
        }
        require(linde_fifo_read(&fifo_bus, &value) == LINDE_EBUS, "FIFO underflow error");
        std::cout << "timer and FIFO model/driver unit checks passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "unit test: " << error.what() << '\n';
        return 1;
    }
}
