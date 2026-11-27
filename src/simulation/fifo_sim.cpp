#include "linde/fifo_sim.hpp"
#include "linde/fifo_model.hpp"
#include "linde_bus.h"
#include "Vfifo_peripheral.h"
#include "verilated.h"
#include "verilated_vcd_c.h"
#include <stdexcept>

namespace linde {
struct FifoSimulation::TraceState { VerilatedVcdC writer; };
static void evaluate(Vfifo_peripheral &rtl, VerilatedVcdC *trace, std::uint64_t &time) {
    rtl.eval();
    if (trace != nullptr) trace->dump(time++);
}
FifoSimulation::FifoSimulation() : rtl_(std::make_unique<Vfifo_peripheral>()) {
    rtl_->clk = 0; rtl_->reset = 1; rtl_->req = 0; rtl_->write_enable = 0;
    rtl_->address = 0; rtl_->write_data = 0; evaluate(*rtl_, nullptr, time_);
    rtl_->clk = 1; evaluate(*rtl_, nullptr, time_); rtl_->clk = 0; rtl_->reset = 0; evaluate(*rtl_, nullptr, time_);
}
FifoSimulation::~FifoSimulation() { if (trace_ && trace_->writer.isOpen()) trace_->writer.close(); }
void FifoSimulation::enable_trace(const std::filesystem::path &path) {
    if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite trace: " + path.string());
    Verilated::traceEverOn(true);
    trace_ = std::make_unique<TraceState>();
    rtl_->trace(&trace_->writer, 1);
    trace_->writer.open(path.string().c_str());
    if (!trace_->writer.isOpen()) throw std::runtime_error("cannot open FIFO VCD trace: " + path.string());
    rtl_->reset = 1; rtl_->req = 0; rtl_->clk = 0; evaluate(*rtl_, &trace_->writer, time_);
    rtl_->clk = 1; evaluate(*rtl_, &trace_->writer, time_);
    rtl_->clk = 0; rtl_->reset = 0; evaluate(*rtl_, &trace_->writer, time_);
}
int FifoSimulation::read(std::uint32_t address, std::uint32_t &value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 0; rtl_->address = address; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    if (rtl_->ready && !rtl_->error) value = rtl_->read_data;
    const int result = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return result;
}
int FifoSimulation::write(std::uint32_t address, std::uint32_t value) {
    rtl_->clk = 0; rtl_->req = 1; rtl_->write_enable = 1; rtl_->address = address; rtl_->write_data = value; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    const int result = rtl_->error ? LINDE_EBUS : LINDE_OK;
    rtl_->clk = 1; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    rtl_->clk = 0; rtl_->req = 0; rtl_->write_enable = 0; evaluate(*rtl_, trace_ ? &trace_->writer : nullptr, time_);
    return result;
}
FifoPair::FifoPair() { model.reset(); }
int fifo_model_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<FifoModel *>(context)->read(address, *value);
}
int fifo_model_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<FifoModel *>(context)->write(address, value);
}
int fifo_rtl_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<FifoSimulation *>(context)->read(address, *value);
}
int fifo_rtl_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<FifoSimulation *>(context)->write(address, value);
}
}
