#include "bmp180.h"

#define REG_CALIB    0xAAU
#define REG_CHIP_ID  0xD0U
#define REG_CTRL     0xF4U
#define REG_OUT_MSB  0xF6U

int bmp180_probe(const i2c_bus_t *bus, uint8_t addr7)
{
  uint8_t reg = REG_CHIP_ID;
  uint8_t id = 0U;
  int rc = bus->xfer(bus->ctx, addr7, &reg, 1U, &id, 1U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  return (id == BMP180_CHIP_ID_VAL) ? BUS_OK : DEV_ERR_ID;
}

int bmp180_read_calib(const i2c_bus_t *bus, uint8_t addr7, bmp180_calib_t *c)
{
  uint8_t reg = REG_CALIB;
  uint8_t b[22];
  uint16_t w[11];
  int rc = bus->xfer(bus->ctx, addr7, &reg, 1U, b, 22U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  for (unsigned i = 0U; i < 11U; i++)
  {
    w[i] = (uint16_t)(((uint16_t)b[2U * i] << 8) | b[2U * i + 1U]);
    if (w[i] == 0x0000U || w[i] == 0xFFFFU)   /* datasheet: 0 і 0xFFFF — недійсні */
    {
      return DEV_ERR_CALIB;
    }
  }
  c->ac1 = (int16_t)w[0]; c->ac2 = (int16_t)w[1]; c->ac3 = (int16_t)w[2];
  c->ac4 = w[3];          c->ac5 = w[4];          c->ac6 = w[5];
  c->b1 = (int16_t)w[6];  c->b2 = (int16_t)w[7];  c->mb = (int16_t)w[8];
  c->mc = (int16_t)w[9];  c->md = (int16_t)w[10];
  return BUS_OK;
}

int bmp180_read_ut(const i2c_bus_t *bus, uint8_t addr7, int32_t *ut)
{
  const uint8_t start[2] = { REG_CTRL, 0x2EU };
  uint8_t reg = REG_OUT_MSB;
  uint8_t b[2];
  int rc = bus->xfer(bus->ctx, addr7, start, 2U, 0, 0U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  bus->delay_ms(5U);
  rc = bus->xfer(bus->ctx, addr7, &reg, 1U, b, 2U);
  if (rc != BUS_OK)
  {
    return rc;
  }
  *ut = (int32_t)(((uint32_t)b[0] << 8) | b[1]);
  return BUS_OK;
}

int bmp180_read_up(const i2c_bus_t *bus, uint8_t addr7, uint8_t oss, int32_t *up)
{
  const uint8_t start[2] = { REG_CTRL, (uint8_t)(0x34U + (oss << 6)) };
  uint8_t reg = REG_OUT_MSB;
  uint8_t b[3];
  int rc = bus->xfer(bus->ctx, addr7, start, 2U, 0, 0U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  bus->delay_ms(26U);
  rc = bus->xfer(bus->ctx, addr7, &reg, 1U, b, 3U);
  if (rc != BUS_OK)
  {
    return rc;
  }
  *up = (int32_t)((((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2]) >> (8U - oss));
  return BUS_OK;
}

int32_t bmp180_temperature_x10(const bmp180_calib_t *c, int32_t ut, int32_t *b5_out)
{
  int32_t x1 = ((ut - (int32_t)c->ac6) * (int32_t)c->ac5) >> 15;
  int32_t x2 = ((int32_t)c->mc * 2048L) / (x1 + (int32_t)c->md);
  int32_t b5 = x1 + x2;

  if (b5_out != 0)
  {
    *b5_out = b5;
  }
  return (b5 + 8) >> 4;
}

int32_t bmp180_pressure_pa(const bmp180_calib_t *c, int32_t up, uint8_t oss, int32_t b5)
{
  int32_t b6 = b5 - 4000L;
  int32_t x1 = ((int32_t)c->b2 * ((b6 * b6) >> 12)) >> 11;
  int32_t x2 = ((int32_t)c->ac2 * b6) >> 11;
  int32_t x3 = x1 + x2;
  int32_t b3 = ((((int32_t)c->ac1 * 4L + x3) << oss) + 2L) >> 2;
  uint32_t b4, b7;
  int32_t p;

  x1 = ((int32_t)c->ac3 * b6) >> 13;
  x2 = ((int32_t)c->b1 * ((b6 * b6) >> 12)) >> 16;
  x3 = ((x1 + x2) + 2L) >> 2;
  b4 = ((uint32_t)c->ac4 * (uint32_t)(x3 + 32768L)) >> 15;
  b7 = ((uint32_t)up - (uint32_t)b3) * (uint32_t)(50000UL >> oss);
  p = (b7 < 0x80000000UL) ? (int32_t)((b7 * 2U) / b4) : (int32_t)((b7 / b4) * 2U);
  x1 = (p >> 8) * (p >> 8);
  x1 = (x1 * 3038L) >> 16;
  x2 = (-7357L * p) >> 16;
  return p + ((x1 + x2 + 3791L) >> 4);
}
