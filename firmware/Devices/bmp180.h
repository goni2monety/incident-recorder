#ifndef DEVICES_BMP180_H
#define DEVICES_BMP180_H

#include <stdint.h>
#include "bus.h"

#define BMP180_ADDR        0x77U
#define BMP180_CHIP_ID_VAL 0x55U

typedef struct
{
  int16_t ac1, ac2, ac3;
  uint16_t ac4, ac5, ac6;
  int16_t b1, b2, mb, mc, md;
} bmp180_calib_t;

int bmp180_probe(const i2c_bus_t *bus, uint8_t addr7);
int bmp180_read_calib(const i2c_bus_t *bus, uint8_t addr7, bmp180_calib_t *c);
int bmp180_read_ut(const i2c_bus_t *bus, uint8_t addr7, int32_t *ut);
int bmp180_read_up(const i2c_bus_t *bus, uint8_t addr7, uint8_t oss, int32_t *up);
/* Алгоритм компенсації з datasheet Bosch BMP180, §3.5. Температура в 0,1 °C, тиск у Па. */
int32_t bmp180_temperature_x10(const bmp180_calib_t *c, int32_t ut, int32_t *b5_out);
int32_t bmp180_pressure_pa(const bmp180_calib_t *c, int32_t up, uint8_t oss, int32_t b5);

#endif
