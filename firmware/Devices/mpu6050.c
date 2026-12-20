#include "mpu6050.h"

#define REG_ACCEL_XOUT_H 0x3BU
#define REG_PWR_MGMT_1   0x6BU
#define REG_WHO_AM_I     0x75U

static uint32_t isqrt_u64(uint64_t v)
{
  uint64_t r = 0U;
  uint64_t bit = (uint64_t)1U << 62;

  while (bit > v)
  {
    bit >>= 2;
  }
  while (bit != 0U)
  {
    if (v >= r + bit)
    {
      v -= r + bit;
      r = (r >> 1) + bit;
    }
    else
    {
      r >>= 1;
    }
    bit >>= 2;
  }
  return (uint32_t)r;
}

int mpu6050_probe(const i2c_bus_t *bus, uint8_t addr7)
{
  uint8_t reg = REG_WHO_AM_I;
  uint8_t id = 0U;
  int rc = bus->xfer(bus->ctx, addr7, &reg, 1U, &id, 1U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  return (id == MPU6050_WHO_AM_I_VAL) ? BUS_OK : DEV_ERR_ID;
}

int mpu6050_wake(const i2c_bus_t *bus, uint8_t addr7)
{
  const uint8_t cmd[2] = { REG_PWR_MGMT_1, 0x00U };

  return bus->xfer(bus->ctx, addr7, cmd, 2U, 0, 0U);
}

int mpu6050_read_accel(const i2c_bus_t *bus, uint8_t addr7, mpu6050_raw_t *out)
{
  uint8_t reg = REG_ACCEL_XOUT_H;
  uint8_t b[6];
  int rc = bus->xfer(bus->ctx, addr7, &reg, 1U, b, 6U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  out->x = (int16_t)(((uint16_t)b[0] << 8) | b[1]);
  out->y = (int16_t)(((uint16_t)b[2] << 8) | b[3]);
  out->z = (int16_t)(((uint16_t)b[4] << 8) | b[5]);
  return BUS_OK;
}

int32_t mpu6050_raw_to_mg(int16_t raw)
{
  return ((int32_t)raw * 1000L) / MPU6050_LSB_PER_G;
}

uint32_t mpu6050_magnitude_mg(const mpu6050_raw_t *raw)
{
  int64_t x = mpu6050_raw_to_mg(raw->x);
  int64_t y = mpu6050_raw_to_mg(raw->y);
  int64_t z = mpu6050_raw_to_mg(raw->z);

  return isqrt_u64((uint64_t)(x * x + y * y + z * z));
}

int mpu6050_read_gyro(const i2c_bus_t *bus, uint8_t addr7, mpu6050_raw_t *out)
{
  uint8_t reg = 0x43U;                       /* GYRO_XOUT_H */
  uint8_t b[6];
  int rc = bus->xfer(bus->ctx, addr7, &reg, 1U, b, 6U);

  if (rc != BUS_OK)
  {
    return rc;
  }
  out->x = (int16_t)(((uint16_t)b[0] << 8) | b[1]);
  out->y = (int16_t)(((uint16_t)b[2] << 8) | b[3]);
  out->z = (int16_t)(((uint16_t)b[4] << 8) | b[5]);
  return BUS_OK;
}
