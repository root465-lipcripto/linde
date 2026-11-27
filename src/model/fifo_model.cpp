#include "linde/fifo_model.hpp"
#include "linde_fifo.h"
#include "linde_bus.h"

namespace linde {
void FifoModel::reset() { storage_.fill(0); read_pointer_ = 0; write_pointer_ = 0; count_ = 0; }
int FifoModel::read(std::uint32_t address, std::uint32_t &value) {
    if ((address & 3U) != 0U) return LINDE_EBUS;
    if (address == LINDE_FIFO_STATUS) {
        value = (count_ == 0U ? LINDE_FIFO_EMPTY : 0U) |
                (count_ == depth ? LINDE_FIFO_FULL : 0U) | (count_ << 16U);
        return LINDE_OK;
    }
    if (address != LINDE_FIFO_DATA || count_ == 0U) return LINDE_EBUS;
    value = storage_[read_pointer_];
    read_pointer_ = (read_pointer_ + 1U) % depth;
    --count_;
    return LINDE_OK;
}
int FifoModel::write(std::uint32_t address, std::uint32_t value) {
    if ((address & 3U) != 0U || address != LINDE_FIFO_DATA || count_ == depth) return LINDE_EBUS;
    storage_[write_pointer_] = value;
    write_pointer_ = (write_pointer_ + 1U) % depth;
    ++count_;
    return LINDE_OK;
}
}
