#pragma once
#include <array>
#include <cstdint>
namespace linde {
class FifoModel {
public:
    static constexpr std::uint32_t depth = 4;
    void reset();
    int read(std::uint32_t address, std::uint32_t &value);
    int write(std::uint32_t address, std::uint32_t value);
private:
    std::array<std::uint32_t, depth> storage_{};
    std::uint32_t read_pointer_{};
    std::uint32_t write_pointer_{};
    std::uint32_t count_{};
};
}
