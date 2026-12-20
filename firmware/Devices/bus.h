/* Абстракція шини I2C для драйверів пристроїв. Драйвер не знає про HAL:
 * доступ до заліза — через вказівники на функції, які надає шар Platform
 * (на платі) або fake-шина (у хостових тестах). */
#ifndef DEVICES_BUS_H
#define DEVICES_BUS_H

#include <stdint.h>

enum
{
  BUS_OK = 0,
  BUS_ERR_NACK = -1,
  BUS_ERR_TIMEOUT = -2,
  BUS_ERR_OTHER = -3,
  DEV_ERR_ID = -10,     /* регістр ідентифікації має неочікуване значення */
  DEV_ERR_CALIB = -11   /* калібрувальні коефіцієнти недійсні */
};

/* Транзакція: спочатку записати ntx байт (якщо ntx > 0), потім прочитати nrx байт
 * (якщо nrx > 0). Між записом і читанням допускається repeated START або STOP+START. */
typedef int (*bus_xfer_fn)(void *ctx, uint8_t addr7, const uint8_t *tx, uint16_t ntx,
                           uint8_t *rx, uint16_t nrx);

typedef struct
{
  bus_xfer_fn xfer;
  void (*delay_ms)(uint32_t ms);
  void *ctx;
} i2c_bus_t;

#endif
