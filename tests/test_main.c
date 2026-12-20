/* Хостові тести драйверів і прикладної логіки (збираються звичайним gcc, без плати).
 * Мінімальний підхід на assert-подібних макросах; fake-шина записує транзакції. */
#include <stdio.h>
#include <string.h>
#include "bus.h"
#include "mpu6050.h"
#include "bmp180.h"
#include "incident.h"

static int g_run, g_fail;
#define CHECK(c) do { g_run++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- fake I2C-шина: сценарій відповідей + журнал транзакцій ------------- */
typedef struct { uint8_t addr; uint8_t tx[8]; uint16_t ntx; uint16_t nrx; } rec_t;
typedef struct
{
  rec_t log[16];
  int n;
  uint8_t reply[32];     /* що віддати при читанні */
  int rc;                /* що повернути (BUS_OK або помилка) */
  uint32_t delays[8];
  int ndelays;
} fake_t;

static int fake_xfer(void *ctx, uint8_t addr7, const uint8_t *tx, uint16_t ntx, uint8_t *rx, uint16_t nrx)
{
  fake_t *f = (fake_t *)ctx;
  rec_t *r = &f->log[f->n++];
  r->addr = addr7; r->ntx = ntx; r->nrx = nrx;
  if (ntx > 0) memcpy(r->tx, tx, ntx > 8 ? 8 : ntx);
  if (f->rc != BUS_OK) return f->rc;
  if (nrx > 0) memcpy(rx, f->reply, nrx);
  return BUS_OK;
}
static void fake_delay(uint32_t ms) { /* контекст у delay відсутній — журнал глобальний */ (void)ms; }
static fake_t F;
static i2c_bus_t mkbus(void) { i2c_bus_t b = { fake_xfer, fake_delay, &F }; memset(&F, 0, sizeof F); return b; }

/* ---- MPU6050 ---------------------------------------------------------- */
static void test_mpu_probe(void)
{
  i2c_bus_t b = mkbus();
  F.reply[0] = 0x68;
  CHECK(mpu6050_probe(&b, MPU6050_ADDR) == BUS_OK);
  CHECK(F.n == 1 && F.log[0].addr == 0x68 && F.log[0].tx[0] == 0x75 && F.log[0].ntx == 1 && F.log[0].nrx == 1);
  F.reply[0] = 0x70;
  CHECK(mpu6050_probe(&b, MPU6050_ADDR) == DEV_ERR_ID);
  F.rc = BUS_ERR_NACK;
  CHECK(mpu6050_probe(&b, MPU6050_ADDR) == BUS_ERR_NACK);
  F.rc = BUS_ERR_TIMEOUT;
  CHECK(mpu6050_probe(&b, MPU6050_ADDR) == BUS_ERR_TIMEOUT);
}

static void test_mpu_wake_sequence(void)
{
  i2c_bus_t b = mkbus();
  CHECK(mpu6050_wake(&b, MPU6050_ADDR) == BUS_OK);
  CHECK(F.n == 1 && F.log[0].ntx == 2 && F.log[0].tx[0] == 0x6B && F.log[0].tx[1] == 0x00 && F.log[0].nrx == 0);
}

static void test_mpu_accel_vector_from_uart_log(void)
{
  /* тестовий вектор із UART-логу Wokwi: "accel raw: x=0 y=0 z=16384 (~1000 mg on Z)" */
  i2c_bus_t b = mkbus();
  mpu6050_raw_t r;
  const uint8_t v[6] = { 0x00, 0x00, 0x00, 0x00, 0x40, 0x00 };
  memcpy(F.reply, v, 6);
  CHECK(mpu6050_read_accel(&b, MPU6050_ADDR, &r) == BUS_OK);
  CHECK(F.log[0].tx[0] == 0x3B && F.log[0].nrx == 6);
  CHECK(r.x == 0 && r.y == 0 && r.z == 16384);
  CHECK(mpu6050_raw_to_mg(r.z) == 1000);
  CHECK(mpu6050_magnitude_mg(&r) == 1000);          /* у спокої |a| = 1 g */
}

static void test_mpu_units_and_sign(void)
{
  mpu6050_raw_t r = { -16384, 0, 0 };
  mpu6050_raw_t d = { 8192, 8192, 8192 };
  CHECK(mpu6050_raw_to_mg(-16384) == -1000);
  CHECK(mpu6050_raw_to_mg(8192) == 500);
  CHECK(mpu6050_magnitude_mg(&r) == 1000);
  CHECK(mpu6050_magnitude_mg(&d) == 866);           /* sqrt(3)*500 = 866 */
}

static void test_mpu_read_error(void)
{
  i2c_bus_t b = mkbus();
  mpu6050_raw_t r = { 1, 2, 3 };
  F.rc = BUS_ERR_NACK;
  CHECK(mpu6050_read_accel(&b, MPU6050_ADDR, &r) == BUS_ERR_NACK);
  CHECK(r.x == 1 && r.y == 2 && r.z == 3);          /* вихід не змінюється при помилці */
}

/* ---- BMP180 ----------------------------------------------------------- */
static const bmp180_calib_t DS = { 408, -72, -14383, 32741, 32757, 23153, 6190, 4, -32768, -8711, 2868 };

static void test_bmp_datasheet_example(void)
{
  int32_t b5, t, p;
  t = bmp180_temperature_x10(&DS, 27898, &b5);
  CHECK(t == 150);                                   /* 15,0 °C — приклад datasheet */
  p = bmp180_pressure_pa(&DS, 23843, 0, b5);
  CHECK(p == 69964);                                 /* 69964 Па — приклад datasheet */
}

static void test_bmp_temperature_rounding_and_monotonic(void)
{
  /* властивість із datasheet: T = (B5 + 8) / 2^4; і температура зростає разом із UT.
   * Додано після мутаційної перевірки: мутант «+7 замість +8» не ловився одним прикладом. */
  int32_t prev = -100000;
  for (int32_t ut = 25000; ut <= 40000; ut += 13)   /* поза полюсом формули: x1 + MD != 0 */
  {
    int32_t b5 = 0;
    int32_t t = bmp180_temperature_x10(&DS, ut, &b5);
    if (b5 >= 0) { CHECK(t == (b5 + 8) / 16); }   /* для b5 < 0 «/» в C округлює до нуля, а «>>» — вниз */
    CHECK(t >= prev);
    prev = t;
  }
}

static void test_bmp_probe_and_calib(void)
{
  i2c_bus_t b = mkbus();
  bmp180_calib_t c;
  uint8_t raw[22] = { 0x01,0x98, 0xFF,0xB8, 0xC7,0xD1, 0x7F,0xE5, 0x7F,0xF5, 0x5A,0x71,
                      0x18,0x2E, 0x00,0x04, 0x80,0x00, 0xDD,0xF9, 0x0B,0x34 };
  F.reply[0] = 0x55;
  CHECK(bmp180_probe(&b, BMP180_ADDR) == BUS_OK);
  CHECK(F.log[0].tx[0] == 0xD0);
  F.reply[0] = 0x00;
  CHECK(bmp180_probe(&b, BMP180_ADDR) == DEV_ERR_ID);

  memcpy(F.reply, raw, 22);
  CHECK(bmp180_read_calib(&b, BMP180_ADDR, &c) == BUS_OK);
  CHECK(c.ac1 == 408 && c.ac2 == -72 && c.ac4 == 32741 && c.md == 2868 && c.mc == -8711);

  raw[4] = 0xFF; raw[5] = 0xFF;                      /* AC3 = 0xFFFF — недійсний */
  memcpy(F.reply, raw, 22);
  CHECK(bmp180_read_calib(&b, BMP180_ADDR, &c) == DEV_ERR_CALIB);
}

static void test_bmp_command_sequence(void)
{
  /* перед читанням результату має піти команда запуску вимірювання 0x2E в регістр 0xF4 */
  i2c_bus_t b = mkbus();
  int32_t ut = 0;
  F.reply[0] = 0x6C; F.reply[1] = 0xFA;              /* 27898 */
  CHECK(bmp180_read_ut(&b, BMP180_ADDR, &ut) == BUS_OK);
  CHECK(ut == 27898);
  CHECK(F.n == 2);
  CHECK(F.log[0].ntx == 2 && F.log[0].tx[0] == 0xF4 && F.log[0].tx[1] == 0x2E && F.log[0].nrx == 0);
  CHECK(F.log[1].ntx == 1 && F.log[1].tx[0] == 0xF6 && F.log[1].nrx == 2);

  b = mkbus();
  F.reply[0] = 0x5D; F.reply[1] = 0x23; F.reply[2] = 0x00;   /* 0x5D2300 >> 8 = 23843 */
  int32_t up = 0;
  CHECK(bmp180_read_up(&b, BMP180_ADDR, 0, &up) == BUS_OK);
  CHECK(up == 23843);
  CHECK(F.log[0].tx[1] == 0x34);
}

static void test_bmp_bus_error(void)
{
  i2c_bus_t b = mkbus();
  int32_t ut = 7;
  F.rc = BUS_ERR_TIMEOUT;
  CHECK(bmp180_read_ut(&b, BMP180_ADDR, &ut) == BUS_ERR_TIMEOUT);
  CHECK(F.n == 1);                                   /* після помилки команди читання не надсилається */
  CHECK(ut == 7);
}

/* ---- прикладна логіка -------------------------------------------------- */
static void test_incident_logic(void)
{
  incident_t s;
  incident_init(&s, 500);
  CHECK(incident_update(&s, 3000) == INC_NONE);      /* не на охороні — ігнорується */
  CHECK(incident_toggle_arm(&s) == 1);
  CHECK(incident_update(&s, 1000) == INC_NONE);      /* спокій */
  CHECK(incident_update(&s, 1499) == INC_NONE);      /* тільки нижче порога */
  CHECK(incident_update(&s, 1500) == INC_IMPACT);    /* межа включно */
  CHECK(incident_update(&s, 400) == INC_IMPACT);     /* падіння (вільне падіння) теж подія */
  CHECK(s.events == 2);
  CHECK(incident_toggle_arm(&s) == 0);
  CHECK(incident_update(&s, 3000) == INC_NONE);
}

int main(void)
{
  test_mpu_probe();
  test_mpu_wake_sequence();
  test_mpu_accel_vector_from_uart_log();
  test_mpu_units_and_sign();
  test_mpu_read_error();
  test_bmp_datasheet_example();
  test_bmp_temperature_rounding_and_monotonic();
  test_bmp_probe_and_calib();
  test_bmp_command_sequence();
  test_bmp_bus_error();
  test_incident_logic();
  printf("tests: %d checks, %d failed\n", g_run, g_fail);
  return g_fail ? 1 : 0;
}
