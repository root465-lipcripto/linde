#pragma once
#include <cstdint>

namespace linde {
class TimerModel {
public:
    TimerModel();
    void reset();
    int read(std::uint32_t address, std::uint32_t &value);
    int write(std::uint32_t address, std::uint32_t value);
    void tick();
    bool irq() const;
private:
    std::uint32_t counter_{};
    std::uint32_t compare_{};
    bool enabled_{};
    bool irq_status_{};
};
}
