#include <stdio.h>
#include "bus_i2c_hal.h"
#include "main.h"

extern I2C_HandleTypeDef hi2c1;

/* Wokwi не підтримує repeated START для STM32F1 (HAL_I2C_Mem_Read -> error 0x200).
 * Після першого такого збою адаптер переходить на «запис регістра + окреме читання»
 * назавжди, щоб не втрачати ~100 мс таймауту на кожне читання (див. проблему №6). */
static uint8_t split_mode;

static int map_status(HAL_StatusTypeDef st)
{
  if (st == HAL_OK)
  {
    return BUS_OK;
  }
  if (st == HAL_TIMEOUT)
  {
    return BUS_ERR_TIMEOUT;
  }
  return (HAL_I2C_GetError(&hi2c1) & HAL_I2C_ERROR_AF) ? BUS_ERR_NACK : BUS_ERR_OTHER;
}

static void recover(void)
{
  (void)HAL_I2C_DeInit(&hi2c1);
  (void)HAL_I2C_Init(&hi2c1);
}

static int hal_xfer(void *ctx, uint8_t addr7, const uint8_t *tx, uint16_t ntx,
                    uint8_t *rx, uint16_t nrx)
{
  uint16_t a = (uint16_t)(addr7 << 1);
  HAL_StatusTypeDef st;
  (void)ctx;

  if (nrx == 0U)
  {
    st = HAL_I2C_Master_Transmit(&hi2c1, a, (uint8_t *)tx, ntx, 100U);
  }
  else
  {
    st = HAL_ERROR;
    if (ntx == 1U && split_mode == 0U)
    {
      st = HAL_I2C_Mem_Read(&hi2c1, a, tx[0], I2C_MEMADD_SIZE_8BIT, rx, nrx, 100U);
      if (st != HAL_OK)
      {
        printf("[I2C1] 0x%02X reg 0x%02X: Mem_Read failed (error=0x%lX) -> split mode\r\n",
               addr7, tx[0], (unsigned long)HAL_I2C_GetError(&hi2c1));
        recover();
        split_mode = 1U;
      }
    }
    if (st != HAL_OK)
    {
      st = (ntx > 0U) ? HAL_I2C_Master_Transmit(&hi2c1, a, (uint8_t *)tx, ntx, 100U) : HAL_OK;
      if (st == HAL_OK)
      {
        st = HAL_I2C_Master_Receive(&hi2c1, a, rx, nrx, 100U);
      }
    }
  }
  if (st != HAL_OK)
  {
    int rc = map_status(st);
    recover();
    return rc;
  }
  return BUS_OK;
}

static void hal_delay(uint32_t ms)
{
  HAL_Delay(ms);
}

i2c_bus_t platform_i2c1_bus(void)
{
  i2c_bus_t b = { hal_xfer, hal_delay, 0 };
  return b;
}
