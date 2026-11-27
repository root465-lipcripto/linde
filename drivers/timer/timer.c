#include "linde_timer.h"
static int valid_bus(const struct linde_bus *bus) {
    return bus != 0 && bus->context != 0 && bus->read32 != 0 && bus->write32 != 0;
}
int linde_timer_start(const struct linde_bus *bus) {
    if (!valid_bus(bus)) return LINDE_EINVAL;
    return bus->write32(bus->context, LINDE_TIMER_CONTROL, LINDE_TIMER_ENABLE);
}
int linde_timer_stop(const struct linde_bus *bus) {
    if (!valid_bus(bus)) return LINDE_EINVAL;
    return bus->write32(bus->context, LINDE_TIMER_CONTROL, 0);
}
int linde_timer_set_compare(const struct linde_bus *bus, uint32_t value) {
    if (!valid_bus(bus)) return LINDE_EINVAL;
    return bus->write32(bus->context, LINDE_TIMER_COMPARE, value);
}
int linde_timer_read_counter(const struct linde_bus *bus, uint32_t *value) {
    if (!valid_bus(bus) || value == 0) return LINDE_EINVAL;
    return bus->read32(bus->context, LINDE_TIMER_COUNTER, value);
}
int linde_timer_irq_pending(const struct linde_bus *bus, int *pending) {
    uint32_t value;
    int status;
    if (!valid_bus(bus) || pending == 0) return LINDE_EINVAL;
    status = bus->read32(bus->context, LINDE_TIMER_IRQ, &value);
    if (status == LINDE_OK) *pending = (value & 1U) != 0U;
    return status;
}
int linde_timer_ack_irq(const struct linde_bus *bus) {
    if (!valid_bus(bus)) return LINDE_EINVAL;
    return bus->write32(bus->context, LINDE_TIMER_IRQ, 1U);
}
