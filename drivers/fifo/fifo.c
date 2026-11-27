#include "linde_fifo.h"
static int valid_bus(const struct linde_bus *bus) {
    return bus != 0 && bus->context != 0 && bus->read32 != 0 && bus->write32 != 0;
}
int linde_fifo_write(const struct linde_bus *bus, uint32_t value) {
    if (!valid_bus(bus)) return LINDE_EINVAL;
    return bus->write32(bus->context, LINDE_FIFO_DATA, value);
}
int linde_fifo_read(const struct linde_bus *bus, uint32_t *value) {
    if (!valid_bus(bus) || value == 0) return LINDE_EINVAL;
    return bus->read32(bus->context, LINDE_FIFO_DATA, value);
}
static int status(const struct linde_bus *bus, uint32_t *value) {
    if (!valid_bus(bus) || value == 0) return LINDE_EINVAL;
    return bus->read32(bus->context, LINDE_FIFO_STATUS, value);
}
int linde_fifo_is_empty(const struct linde_bus *bus, int *empty) {
    uint32_t value;
    int result;
    if (empty == 0) return LINDE_EINVAL;
    result = status(bus, &value);
    if (result == LINDE_OK) *empty = (value & LINDE_FIFO_EMPTY) != 0U;
    return result;
}
int linde_fifo_is_full(const struct linde_bus *bus, int *full) {
    uint32_t value;
    int result;
    if (full == 0) return LINDE_EINVAL;
    result = status(bus, &value);
    if (result == LINDE_OK) *full = (value & LINDE_FIFO_FULL) != 0U;
    return result;
}
int linde_fifo_occupancy(const struct linde_bus *bus, uint32_t *count) {
    uint32_t value;
    int result;
    if (count == 0) return LINDE_EINVAL;
    result = status(bus, &value);
    if (result == LINDE_OK) *count = value >> 16U;
    return result;
}
