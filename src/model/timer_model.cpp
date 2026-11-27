#include "linde/timer_model.hpp"
#include "linde_bus.h"

namespace linde {
TimerModel::TimerModel() { reset(); }
void TimerModel::reset() { counter_ = 0; compare_ = 0; enabled_ = false; irq_status_ = false; }
int TimerModel::read(std::uint32_t address, std::uint32_t &value) {
    switch (address) {
        case 0x00: value = enabled_ ? 1U : 0U; break;
        case 0x04: value = counter_; break;
        case 0x08: value = compare_; break;
        case 0x0c: value = irq_status_ ? 1U : 0U; break;
        default: tick(); return LINDE_EBUS;
    }
    if (address % 4U != 0U) { tick(); return LINDE_EBUS; }
    tick();
    return LINDE_OK;
}
int TimerModel::write(std::uint32_t address, std::uint32_t value) {
    if (address % 4U != 0U) { tick(); return LINDE_EBUS; }
    const bool was_enabled = enabled_;
    const std::uint32_t old_counter = counter_;
    const std::uint32_t old_compare = compare_;
    switch (address) {
        case 0x00: enabled_ = (value & 1U) != 0U; break;
        case 0x04: tick(); return LINDE_EBUS;
        case 0x08: compare_ = value; break;
        case 0x0c: if ((value & 1U) != 0U) irq_status_ = false; break;
        default: tick(); return LINDE_EBUS;
    }
    if (was_enabled) {
        counter_ = old_counter + 1U;
        if (old_counter == old_compare) irq_status_ = true;
    }
    return LINDE_OK;
}
void TimerModel::tick() {
    if (enabled_) {
        if (counter_ == compare_) irq_status_ = true;
        ++counter_;
    }
}
bool TimerModel::irq() const { return irq_status_; }
}
