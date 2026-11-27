#pragma once
#include "linde/fifo_model.hpp"
#include <cstdint>
#include <filesystem>
#include <memory>
class Vfifo_peripheral;
namespace linde {
class FifoSimulation {
public:
    FifoSimulation();
    ~FifoSimulation();
    void enable_trace(const std::filesystem::path &path);
    FifoSimulation(const FifoSimulation &) = delete;
    FifoSimulation &operator=(const FifoSimulation &) = delete;
    int read(std::uint32_t address, std::uint32_t &value);
    int write(std::uint32_t address, std::uint32_t value);
private:
    std::unique_ptr<Vfifo_peripheral> rtl_;
    struct TraceState;
    std::unique_ptr<TraceState> trace_;
    std::uint64_t time_{};
};
struct FifoPair { FifoModel model; FifoSimulation rtl; FifoPair(); };
int fifo_model_read(void *context, std::uint32_t address, std::uint32_t *value);
int fifo_model_write(void *context, std::uint32_t address, std::uint32_t value);
int fifo_rtl_read(void *context, std::uint32_t address, std::uint32_t *value);
int fifo_rtl_write(void *context, std::uint32_t address, std::uint32_t value);
}
