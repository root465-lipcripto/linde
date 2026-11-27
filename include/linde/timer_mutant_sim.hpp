#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
class Vtimer_compare_early;
namespace linde {
class TimerMutantSimulation {
public:
    TimerMutantSimulation();
    ~TimerMutantSimulation();
    TimerMutantSimulation(const TimerMutantSimulation &) = delete;
    TimerMutantSimulation &operator=(const TimerMutantSimulation &) = delete;
    void reset();
    void tick(std::uint32_t cycles);
    void enable_trace(const std::filesystem::path &path);
    int read(std::uint32_t address, std::uint32_t &value);
    int write(std::uint32_t address, std::uint32_t value);
    bool irq() const;
private:
    std::unique_ptr<Vtimer_compare_early> rtl_;
    struct TraceState;
    std::unique_ptr<TraceState> trace_;
    std::uint64_t time_{};
};
int mutant_read(void *context, std::uint32_t address, std::uint32_t *value);
int mutant_write(void *context, std::uint32_t address, std::uint32_t value);
}
