#pragma once
#include "linde/timer_model.hpp"
#include <cstdint>
#include <filesystem>
#include <memory>

class Vtimer_peripheral;
namespace linde {
class TimerSimulation {
public:
    TimerSimulation();
    ~TimerSimulation();
    TimerSimulation(const TimerSimulation &) = delete;
    TimerSimulation &operator=(const TimerSimulation &) = delete;
    void reset();
    void tick(std::uint32_t cycles);
    void enable_trace(const std::filesystem::path &path);
    int read(std::uint32_t address, std::uint32_t &value);
    int write(std::uint32_t address, std::uint32_t value);
    bool irq() const;
private:
    std::unique_ptr<Vtimer_peripheral> rtl_;
    struct TraceState;
    std::unique_ptr<TraceState> trace_;
    std::uint64_t time_{};
};
struct TimerPair { TimerModel model; TimerSimulation rtl; };
int model_read(void *context, std::uint32_t address, std::uint32_t *value);
int model_write(void *context, std::uint32_t address, std::uint32_t value);
int rtl_read(void *context, std::uint32_t address, std::uint32_t *value);
int rtl_write(void *context, std::uint32_t address, std::uint32_t value);
}
