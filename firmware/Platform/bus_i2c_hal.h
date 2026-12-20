/* Адаптер: i2c_bus_t поверх HAL I2C1. Єдине місце, де драйвери торкаються HAL. */
#ifndef PLATFORM_BUS_I2C_HAL_H
#define PLATFORM_BUS_I2C_HAL_H

#include "bus.h"

i2c_bus_t platform_i2c1_bus(void);

#endif
