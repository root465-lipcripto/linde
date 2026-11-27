#include "linde/timer_mutant_sim.hpp"
#include "linde_bus.h"
#include "Vtimer_compare_early.h"
#include "verilated.h"
#include "verilated_vcd_c.h"
#include <stdexcept>

namespace linde {
struct TimerMutantSimulation::TraceState { VerilatedVcdC writer; };
static void evaluate(Vtimer_compare_early &rtl, VerilatedVcdC *trace, std::uint64_t &time) {
    rtl.eval();
    if (trace != nullptr) trace->dump(time++);
}
TimerMutantSimulation::TimerMutantSimulation() : rtl_(std::make_unique<Vtimer_compare_early>()) { reset(); }
TimerMutantSimulation::~TimerMutantSimulation() { if (trace_ && trace_->writer.isOpen()) trace_->writer.close(); }
void TimerMutantSimulation::enable_trace(const std::filesystem::path &path) {
    if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite trace: " + path.string());
    Verilated::traceEverOn(true);
    trace_ = std::make_unique<TraceState>();
    rtl_->trace(&trace_->writer, 1);
    trace_->writer.open(path.string().c_str());
    if (!trace_->writer.isOpen()) throw std::runtime_error("cannot open mutation VCD");
    reset();
}
void TimerMutantSimulation::reset() {
    rtl_->clk = 0; rtl_->reset = 1; rtl_->req = 0; rtl_->write_enable = 0; rtl_->address = 0; rtl_->write_data = 0;
    evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->reset = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
}
void TimerMutantSimulation::tick(std::uint32_t cycles) {
    rtl_->req = 0; rtl_->write_enable = 0; rtl_->reset = 0;
    for (std::uint32_t i = 0; i < cycles; ++i) {
        rtl_->clk = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
        rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
        rtl_->clk = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    }
}
int TimerMutantSimulation::read(std::uint32_t address, std::uint32_t &value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 0; rtl_->address = address; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    if (rtl_->ready && !rtl_->error) value = rtl_->read_data;
    const int result = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return result;
}
int TimerMutantSimulation::write(std::uint32_t address, std::uint32_t value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 1; rtl_->address = address; rtl_->write_data = value; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    const int result = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; rtl_->write_enable = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return result;
}
bool TimerMutantSimulation::irq() const { return rtl_->irq; }
int mutant_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<TimerMutantSimulation *>(context)->read(address, *value);
}
int mutant_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<TimerMutantSimulation *>(context)->write(address, value);
}
}
