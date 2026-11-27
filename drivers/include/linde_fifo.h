#ifndef LINDE_FIFO_H
#define LINDE_FIFO_H
#include "linde_bus.h"
#include "linde/fifo_regs.h"
#define LINDE_FIFO_STATUS LINDE_FIFO_STATUS_OFFSET
#define LINDE_FIFO_DATA LINDE_FIFO_DATA_OFFSET
#define LINDE_FIFO_EMPTY LINDE_FIFO_STATUS_EMPTY_MASK
#define LINDE_FIFO_FULL LINDE_FIFO_STATUS_FULL_MASK
#ifdef __cplusplus
extern "C" {
#endif
int linde_fifo_write(const struct linde_bus *bus, uint32_t value);
int linde_fifo_read(const struct linde_bus *bus, uint32_t *value);
int linde_fifo_is_empty(const struct linde_bus *bus, int *empty);
int linde_fifo_is_full(const struct linde_bus *bus, int *full);
int linde_fifo_occupancy(const struct linde_bus *bus, uint32_t *count);
#ifdef __cplusplus
}
#endif
#endif
