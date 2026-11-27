#ifndef LINDE_BUS_H
#define LINDE_BUS_H
#include <stdint.h>
enum linde_status { LINDE_OK = 0, LINDE_EINVAL = -1, LINDE_EBUS = -2, LINDE_ETIMEOUT = -3 };
struct linde_bus {
    void *context;
    int (*read32)(void *context, uint32_t address, uint32_t *value);
    int (*write32)(void *context, uint32_t address, uint32_t value);
};
#endif
