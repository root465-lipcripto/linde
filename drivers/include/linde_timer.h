#ifndef LINDE_TIMER_H
#define LINDE_TIMER_H
#include "linde_bus.h"
#include "linde/timer_regs.h"
#define LINDE_TIMER_CONTROL LINDE_TIMER_CONTROL_OFFSET
#define LINDE_TIMER_COUNTER LINDE_TIMER_COUNTER_OFFSET
#define LINDE_TIMER_COMPARE LINDE_TIMER_COMPARE_OFFSET
#define LINDE_TIMER_IRQ LINDE_TIMER_IRQ_STATUS_OFFSET
#define LINDE_TIMER_ENABLE LINDE_TIMER_CONTROL_ENABLE_MASK
#ifdef __cplusplus
extern "C" {
#endif
int linde_timer_start(const struct linde_bus *bus);
int linde_timer_stop(const struct linde_bus *bus);
int linde_timer_set_compare(const struct linde_bus *bus, uint32_t value);
int linde_timer_read_counter(const struct linde_bus *bus, uint32_t *value);
int linde_timer_irq_pending(const struct linde_bus *bus, int *pending);
int linde_timer_ack_irq(const struct linde_bus *bus);
#ifdef __cplusplus
}
#endif
#endif
