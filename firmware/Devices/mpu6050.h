#ifndef DEVICES_MPU6050_H
#define DEVICES_MPU6050_H

#include <stdint.h>
#include "bus.h"

#define MPU6050_ADDR          0x68U
#define MPU6050_WHO_AM_I_VAL  0x68U
#define MPU6050_LSB_PER_G     16384L   /* діапазон +-2 g */

typedef struct { int16_t x, y, z; } mpu6050_raw_t;

int mpu6050_probe(const i2c_bus_t *bus, uint8_t addr7);       /* 0 або код помилки */
int mpu6050_wake(const i2c_bus_t *bus, uint8_t addr7);
int mpu6050_read_accel(const i2c_bus_t *bus, uint8_t addr7, mpu6050_raw_t *out);
int mpu6050_read_gyro(const i2c_bus_t *bus, uint8_t addr7, mpu6050_raw_t *out);  /* 32,8 LSB/(°/с) після mpu6050_set_gyro_1000 */
int32_t mpu6050_raw_to_mg(int16_t raw);
uint32_t mpu6050_magnitude_mg(const mpu6050_raw_t *raw);      /* |a| у мілі-g */

#endif
