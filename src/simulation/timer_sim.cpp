#include "linde/timer_sim.hpp"
#include "linde_bus.h"
#include "Vtimer_peripheral.h"
#include "verilated.h"
#include "verilated_vcd_c.h"
#include <filesystem>
#include <stdexcept>

namespace linde {
struct TimerSimulation::TraceState { VerilatedVcdC writer; };
TimerSimulation::TimerSimulation() : rtl_(std::make_unique<Vtimer_peripheral>()) { reset(); }
TimerSimulation::~TimerSimulation() { if (trace_ && trace_->writer.isOpen()) trace_->writer.close(); }
void TimerSimulation::enable_trace(const std::filesystem::path &path) {
    if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite trace: " + path.string());
    Verilated::traceEverOn(true);
    trace_ = std::make_unique<TraceState>();
    rtl_->trace(&trace_->writer, 1);
    trace_->writer.open(path.string().c_str());
    if (!trace_->writer.isOpen()) throw std::runtime_error("cannot open VCD trace: " + path.string());
    reset();
}
static void eval(Vtimer_peripheral &rtl, VerilatedVcdC *trace, std::uint64_t &time) {
    rtl.eval();
    if (trace != nullptr) trace->dump(time++);
}
void TimerSimulation::reset() {
    rtl_->clk = 0; rtl_->reset = 1; rtl_->req = 0; rtl_->write_enable = 0;
    rtl_->address = 0; rtl_->write_data = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 1; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->reset = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
}
void TimerSimulation::tick(std::uint32_t cycles) {
    rtl_->req = 0; rtl_->write_enable = 0; rtl_->reset = 0;
    for (std::uint32_t i = 0; i < cycles; ++i) {
        rtl_->clk = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
        rtl_->clk = 1; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
        rtl_->clk = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    }
}
int TimerSimulation::read(std::uint32_t address, std::uint32_t &value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 0; rtl_->address = address; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    if (rtl_->ready && !rtl_->error) value = rtl_->read_data;
    const int status = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return status;
}
int TimerSimulation::write(std::uint32_t address, std::uint32_t value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 1; rtl_->address = address; rtl_->write_data = value; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    const int status = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; rtl_->write_enable = 0; eval(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return status;
}
bool TimerSimulation::irq() const { return rtl_->irq; }
int model_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<TimerModel *>(context)->read(address, *value);
}
int model_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<TimerModel *>(context)->write(address, value);
}
int rtl_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<TimerSimulation *>(context)->read(address, *value);
}
int rtl_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<TimerSimulation *>(context)->write(address, value);
}
}
