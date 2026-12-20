/* ЛР3: super loop з вимірюванням часу задач, затримки реакції та джитеру. */
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "bus_i2c_hal.h"
#include "mpu6050.h"
#include "bmp180.h"
#include "perfstat.h"
#include "detect.h"

extern UART_HandleTypeDef huart1;
extern uint8_t SD_Xfer(uint8_t out);
extern uint8_t SD_Cmd(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t *r7);
extern int ADC_ReadLight(uint32_t *raw, uint32_t *mv);

#define IMU_PERIOD_US   25000U   /* 40 Гц: при 5 мс задача (≈16 мс) не вкладається, див. S1 у звіті */
#define LIGHT_PERIOD_US 100000U
#define BARO_PERIOD_US  1000000U
#ifndef FW_GIT
#define FW_GIT "unknown"
#endif
#define PROBE_EVT_ON()  (GPIOB->BSRR = GPIO_PIN_14)
#define PROBE_EVT_OFF() (GPIOB->BSRR = (uint32_t)GPIO_PIN_14 << 16)
#define PROBE_BUSY(x)   (GPIOB->BSRR = (x) ? GPIO_PIN_15 : ((uint32_t)GPIO_PIN_15 << 16))

/* ---- час: мікросекунди з SysTick (1 мкс; без DWT, див. звіт) ------------- */
static uint32_t perf_us(void)
{
  uint32_t ms, val;
  do { ms = HAL_GetTick(); val = SysTick->VAL; } while (ms != HAL_GetTick());
  return ms * 1000U + (SysTick->LOAD - val) / ((SysTick->LOAD + 1U) / 1000U);
}

/* ---- запас стека: фарбування області між купою і стеком ----------------- */
extern uint32_t _estack;
extern void *_sbrk(int incr);
static uint32_t *paint_lo;
static void stack_paint(void)
{
  uint32_t *p = (uint32_t *)(((uint32_t)_sbrk(0) + 64U) & ~3U);
  uint32_t *sp = (uint32_t *)__get_MSP() - 16;
  paint_lo = p;
  while (p < sp) { *p++ = 0xA5A5A5A5U; }
}
static void stack_report(void)
{
  uint32_t *p = paint_lo;
  while (*p == 0xA5A5A5A5U) { p++; }
  printf("STACK used_bytes=%lu free_bytes=%lu heap_end=0x%08lx stack_top=0x%08lx\r\n",
         (unsigned long)((uint32_t)&_estack - (uint32_t)p), (unsigned long)((uint32_t)p - (uint32_t)paint_lo),
         (unsigned long)(uint32_t)_sbrk(0), (unsigned long)(uint32_t)&_estack);
}

/* ---- стан ---------------------------------------------------------------- */
static i2c_bus_t bus;
static perf_stat_t st_imu, st_baro, st_light, st_cli, st_long, st_loop, st_late, st_evt;
static uint32_t busy_us, imu_missed, rx_overruns;
static volatile uint32_t evt_t;
static volatile uint8_t evt_pending;
static uint8_t armed;
static uint32_t last_mag = 1000;

/* bench: 0 — вимкнено, 1..3 — сценарій */
static uint8_t bench;
static uint32_t bench_end, bench_start, next_long, rnd = 12345U;
static uint32_t long_runs;
static uint8_t long_on;
static uint8_t auto_next = 1U;      /* після старту автоматично S1, S2, S3 по черзі */

/* ---- UART RX: переривання + кільцевий буфер ------------------------------ */
static uint8_t rx_ring[64], rx_b;
static volatile uint8_t rx_w, rx_r;
void USART1_IRQHandler(void) { HAL_UART_IRQHandler(&huart1); }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  if (h == &huart1) { rx_ring[rx_w++ & 63U] = rx_b; (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U); }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  if (h == &huart1) { rx_overruns++; (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U); }
}

/* ---- «подія»: генерується в переривання SysTick (1 мс) незалежно від головного циклу.
 * Моделює зовнішній сигнал у довільний момент: ISR фіксує час і піднімає проб PB14. */
static volatile uint32_t evt_due, evt_lost;
static volatile uint8_t evt_gen;               /* 1 — генерувати події (S2, S3) */
void superloop_tick_hook(void)
{
  if (evt_gen != 0U && (int32_t)(perf_us() - evt_due) >= 0)
  {
    rnd = rnd * 1103515245U + 12345U;
    evt_due = perf_us() + 100000U + ((rnd >> 16) % 300000U);     /* кожні 100…400 мс */
    if (evt_pending != 0U) { evt_lost++; return; }               /* попередня ще не оброблена */
    evt_t = perf_us();
    PROBE_EVT_ON();
    evt_pending = 1U;
  }
}

/* ---- довга операція: запис блоку 512 байт на microSD (програмний SPI) ---- */
static void sd_write_block(void)
{
  uint8_t r7[4];
  uint16_t i;
  PROBE_BUSY(1);
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET);
  (void)SD_Cmd(24U, 0U, 0xFFU, r7);            /* CMD24: WRITE_BLOCK */
  (void)SD_Xfer(0xFEU);                        /* маркер початку даних */
  for (i = 0U; i < 512U; i++) { (void)SD_Xfer((uint8_t)i); }
  (void)SD_Xfer(0xFFU); (void)SD_Xfer(0xFFU);  /* CRC */
  (void)SD_Xfer(0xFFU);                        /* відповідь картки */
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
  (void)SD_Xfer(0xFFU);
  PROBE_BUSY(0);
}

/* ---- задачі -------------------------------------------------------------- */
static void imu_task(void)
{
  static uint8_t first = 1U;
  mpu6050_raw_t a, g;
  if (first != 0U) { first = 0U; printf("BOOT first_imu_ms=%lu\r\n", (unsigned long)HAL_GetTick()); }
  if (mpu6050_read_accel(&bus, MPU6050_ADDR, &a) == BUS_OK) { last_mag = mpu6050_magnitude_mg(&a); }
  (void)mpu6050_read_gyro(&bus, MPU6050_ADDR, &g);
  if (armed && (det_impact(last_mag, 3000U) || det_rotation(g.x, g.y, g.z, 300U)))
  {
    next_long = perf_us();                    /* подія -> запис у журнал */
  }
}

static void baro_task(void)
{
  int32_t ut;
  if (bmp180_read_ut(&bus, BMP180_ADDR, &ut) == BUS_OK) { (void)ut; }
}

static void light_task(void)
{
  uint32_t raw, mv;
  (void)ADC_ReadLight(&raw, &mv);
}

static void print_stat(const perf_stat_t *s)
{
  printf("STAT name=%s n=%lu min_us=%lu avg_us=%lu max_us=%lu\r\n", s->name,
         (unsigned long)s->count, (unsigned long)s->min, (unsigned long)perf_avg(s),
         (unsigned long)s->max);
}

/* відмова пристрою: звернення до адреси, на якій нікого немає (NACK) */
static void fault_test(void)
{
  uint8_t reg = 0x75U, v = 0U; uint32_t i, t0, d, mx = 0U, mn = 0xFFFFFFFFU; int rc = 0;
  for (i = 0U; i < 10U; i++)
  {
    t0 = perf_us(); rc = bus.xfer(bus.ctx, 0x50U, &reg, 1U, &v, 1U); d = perf_us() - t0;
    if (d > mx) { mx = d; }
    if (d < mn) { mn = d; }
  }
  printf("FAULT i2c addr=0x50 n=10 rc=%d min_us=%lu max_us=%lu\r\n", rc, (unsigned long)mn, (unsigned long)mx);
  t0 = perf_us(); rc = bus.xfer(bus.ctx, MPU6050_ADDR, &reg, 1U, &v, 1U); d = perf_us() - t0;
  printf("FAULT recovery mpu6050 rc=%d who_am_i=0x%02x t_us=%lu\r\n", rc, v, (unsigned long)d);
}

static void bench_start_run(uint8_t n, uint32_t sec);
static void bench_report(uint32_t total_us)
{
  uint32_t i;
  printf("BENCH S%u done: window_us=%lu load_pct=%lu imu_missed=%lu long_runs=%lu rx_overruns=%lu evt_lost=%lu\r\n",
         bench, (unsigned long)total_us, (unsigned long)((uint64_t)busy_us * 100U / total_us),
         (unsigned long)imu_missed, (unsigned long)long_runs, (unsigned long)rx_overruns, (unsigned long)evt_lost);
  print_stat(&st_imu); print_stat(&st_baro); print_stat(&st_light); print_stat(&st_cli);
  print_stat(&st_long); print_stat(&st_loop); print_stat(&st_late); print_stat(&st_evt);
  printf("HIST imu_lateness_us:");
  for (i = 0U; i < PERF_BINS; i++) { printf(" %lu", (unsigned long)st_late.hist[i]); }
  printf("\r\n");
  stack_report();
  bench = 0U; long_on = 0U; evt_gen = 0U;
  if (auto_next != 0U && auto_next < 3U) { auto_next++; bench_start_run(auto_next, 12U); }
  else if (auto_next == 3U) { auto_next = 0U; fault_test(); }
  else { auto_next = 0U; }
}

static void bench_start_run(uint8_t n, uint32_t sec)
{
  perf_stat_init(&st_imu, "imu"); perf_stat_init(&st_baro, "baro"); perf_stat_init(&st_light, "light");
  perf_stat_init(&st_cli, "cli"); perf_stat_init(&st_long, "sdwrite"); perf_stat_init(&st_loop, "loop");
  perf_stat_init(&st_late, "imu_late"); perf_stat_init(&st_evt, "evt_latency");
  busy_us = 0U; imu_missed = 0U; long_runs = 0U; evt_pending = 0U;
  bench = n; armed = (n >= 2U);
  bench_start = perf_us(); bench_end = bench_start + sec * 1000000U;
  long_on = (n >= 2U);
  next_long = bench_start + 1000000U;
  evt_due = bench_start + 300000U; evt_lost = 0U; evt_gen = (n >= 2U);
  printf("BENCH S%u start: %lu s\r\n", n, (unsigned long)sec);
}

static void cli_task(void)
{
  static char line[32];
  static uint8_t n;
  while (rx_r != rx_w)
  {
    char c = (char)rx_ring[rx_r++ & 63U];
    if (c != '\n' && c != '\r') { if (n < sizeof(line) - 1U) { line[n++] = c; } continue; }
    line[n] = 0; n = 0U;
    if (strcmp(line, "arm") == 0)         { armed = 1U; printf("ARMED\r\n"); }
    else if (strcmp(line, "disarm") == 0) { armed = 0U; printf("DISARMED\r\n"); }
    else if (strncmp(line, "bench ", 6) == 0) { bench_start_run((uint8_t)(line[6] - '0'), 10U); }
    else if (line[0] != 0)                { printf("?\r\n"); }
  }
}

void superloop_init(void)
{
  GPIO_InitTypeDef g = {0};
  bus = platform_i2c1_bus();
  { uint8_t cfg[2] = {0x1BU, 0x10U}; (void)bus.xfer(bus.ctx, MPU6050_ADDR, cfg, 2U, NULL, 0U); }   /* GYRO_CONFIG: ±1000 °/с */
  g.Pin = GPIO_PIN_14 | GPIO_PIN_15; g.Mode = GPIO_MODE_OUTPUT_PP; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &g);
  HAL_NVIC_SetPriority(USART1_IRQn, 1, 0); HAL_NVIC_EnableIRQ(USART1_IRQn);
  (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U);
  perf_stat_init(&st_loop, "loop");
}

void superloop_run(void)
{
  uint32_t imu_next = perf_us() + IMU_PERIOD_US, light_next = perf_us() + LIGHT_PERIOD_US;
  uint32_t baro_next = perf_us() + BARO_PERIOD_US, t, t0, d, now;
  superloop_init();
  stack_paint();
  printf("FW %s\r\n", FW_GIT);
  printf("AUTO: S1 6 с, S2 і S3 по 12 с; далі CLI: bench 1|2|3, arm, disarm\r\n");
  bench_start_run(1U, 6U);
  for (;;)
  {
    uint32_t loop0 = perf_us();
    now = loop0;
    if ((int32_t)(now - imu_next) >= 0)
    {
      uint32_t late = now - imu_next;
      perf_add(&st_late, late);
      if (late > IMU_PERIOD_US) { imu_missed += late / IMU_PERIOD_US; imu_next = now; }
      imu_next += IMU_PERIOD_US;
      t0 = perf_us(); imu_task(); d = perf_us() - t0; perf_add(&st_imu, d); busy_us += d;
    }
    now = perf_us();
    if ((int32_t)(now - light_next) >= 0)
    {
      light_next += LIGHT_PERIOD_US;
      t0 = perf_us(); light_task(); d = perf_us() - t0; perf_add(&st_light, d); busy_us += d;
    }
    now = perf_us();
    if ((int32_t)(now - baro_next) >= 0)
    {
      baro_next += BARO_PERIOD_US;
      t0 = perf_us(); baro_task(); d = perf_us() - t0; perf_add(&st_baro, d); busy_us += d;
    }
    if (evt_pending)                             /* реакція на подію */
    {
      evt_pending = 0U;
      PROBE_EVT_OFF();
      perf_add(&st_evt, perf_us() - evt_t);
    }
    now = perf_us();
    if (long_on && (int32_t)(now - next_long) >= 0)   /* довга операція */
    {
      next_long = now + ((bench == 2U) ? 5000000U : 1000000U);   /* S3: після кожного запису одразу наступний через 1 с */
      t0 = perf_us(); sd_write_block(); d = perf_us() - t0; perf_add(&st_long, d); busy_us += d; long_runs++;
    }
    t0 = perf_us(); cli_task(); d = perf_us() - t0;
    if (d > 20U) { perf_add(&st_cli, d); busy_us += d; }
    t = perf_us();
    perf_add(&st_loop, t - loop0);
    if (bench != 0U && (int32_t)(t - bench_end) >= 0) { bench_report(t - bench_start); }
  }
}
