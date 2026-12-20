/* ЛР4: ті самі задачі, що й у ЛР3, але на FreeRTOS (пріоритети, витіснення). */
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"
#include "bus_i2c_hal.h"
#include "mpu6050.h"
#include "bmp180.h"
#include "perfstat.h"
#include "detect.h"

extern UART_HandleTypeDef huart1;
extern uint8_t SD_Xfer(uint8_t out);
extern uint8_t SD_Cmd(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t *r7);
extern int ADC_ReadLight(uint32_t *raw, uint32_t *mv);

#define IMU_PERIOD_US   25000U      /* як у ЛР3 (для порівняння); див. звіт про 5 мс */
#define PROBE_EVT_ON()  (GPIOB->BSRR = GPIO_PIN_14)
#define PROBE_EVT_OFF() (GPIOB->BSRR = (uint32_t)GPIO_PIN_14 << 16)
#define PROBE_BUSY(x)   (GPIOB->BSRR = (x) ? GPIO_PIN_15 : ((uint32_t)GPIO_PIN_15 << 16))
#define MAXT            12U
#ifndef FW_GIT
#define FW_GIT "unknown"
#endif

/* мкс із SysTick (як у ЛР3) */
static uint32_t perf_us(void)
{
  uint32_t ms, val;
  do { ms = HAL_GetTick(); val = SysTick->VAL; } while (ms != HAL_GetTick());
  return ms * 1000U + (SysTick->LOAD - val) / (SystemCoreClock / 1000000U);
}
uint32_t perf_us_rt(void) { return perf_us(); }

static i2c_bus_t bus, real_bus;
static SemaphoreHandle_t bus_mutex;
static perf_stat_t st_imu, st_baro, st_light, st_cli, st_long, st_late, st_evt;
static uint32_t imu_missed, rx_overruns, long_runs;
static volatile uint32_t evt_t, evt_due, evt_lost, rnd = 12345U;
static volatile uint8_t evt_pending, evt_gen, armed, long_on, bench;
static volatile uint32_t next_long, bench_end, bench_start;
static uint32_t last_mag = 1000U;
static uint8_t auto_next = 1U;
static TaskHandle_t h_event, h_cli;
static uint32_t snap[MAXT], snap_idle;
static TaskHandle_t snap_h[MAXT];
static UBaseType_t snap_k;
static uint32_t tick_hook_max, tick_hook_n;
static volatile uint32_t imu_runs, light_runs;
/* сценарії ОС (п. 7.2) */
static volatile uint8_t q_gen, heap_test;
static volatile uint32_t q_sent, q_fail, q_used, malloc_hook_n;
static QueueHandle_t os_q;
static SemaphoreHandle_t os_lock;
static volatile uint32_t h_wait_us, l_done, h_done, m_done;
static volatile uint32_t tick_isr_max, tick_isr_sum, tick_isr_n;


static void raw_putc(char c) { while ((USART1->SR & USART_SR_TXE) == 0U) { } USART1->DR = (uint8_t)c; }

/* мʼютекс на транзакцію I²C: драйвери з ЛР2 не змінювались */
static int locked_xfer(void *ctx, uint8_t a, const uint8_t *tx, uint16_t ntx, uint8_t *rx, uint16_t nrx)
{
  int rc;
  (void)ctx;
  if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(100)) != pdTRUE) { return BUS_ERR_TIMEOUT; }
  rc = real_bus.xfer(real_bus.ctx, a, tx, ntx, rx, nrx);
  xSemaphoreGive(bus_mutex);
  return rc;
}

/* UART RX: ISR будить задачу cli */
static uint8_t rx_ring[64], rx_b;
static volatile uint8_t rx_w, rx_r;
void USART1_IRQHandler(void) { HAL_UART_IRQHandler(&huart1); }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  BaseType_t w = pdFALSE;
  if (h == &huart1)
  {
    rx_ring[rx_w++ & 63U] = rx_b; (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U);
    if (h_cli != NULL) { vTaskNotifyGiveFromISR(h_cli, &w); portYIELD_FROM_ISR(w); }
  }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  if (h == &huart1) { rx_overruns++; (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U); }
}

/* тік ОС: HAL-час + генератор «подій» (як у ЛР3), ISR лише будить задачу event */
void vApplicationTickHook(void)
{
  uint32_t t0;
  BaseType_t w = pdFALSE;
  HAL_IncTick();          /* спочатку мс-лічильник, інакше perf_us() відстає на 1 мс */
  t0 = perf_us();
  if (evt_gen != 0U && (int32_t)(t0 - evt_due) >= 0)
  {
    rnd = rnd * 1103515245U + 12345U;
    evt_due = t0 + 100000U + ((rnd >> 16) % 300000U);
    if (evt_pending != 0U) { evt_lost++; }
    else
    {
      evt_t = t0; PROBE_EVT_ON(); evt_pending = 1U;
      vTaskNotifyGiveFromISR(h_event, &w);
      portYIELD_FROM_ISR(w);
    }
  }
  if (q_gen != 0U && os_q != NULL && (tick_hook_n & 1U) == 0U)
  {
    uint32_t v = t0;
    if (xQueueSendFromISR(os_q, &v, &w) == pdTRUE) { q_sent++; } else { q_fail++; }
    portYIELD_FROM_ISR(w);
  }
  t0 = perf_us() - t0; tick_hook_n++;
  if (t0 > tick_hook_max && t0 < 1000U) { tick_hook_max = t0; }
}
void rtos_assert(const char *f, int l) { __asm volatile ("cpsid i"); printf("ASSERT %s:%d\r\n", f, l); for (;;) { } }
void vApplicationStackOverflowHook(TaskHandle_t t, char *name) { (void)t; const char *m = "\r\nSTACK OVERFLOW "; while (*m != 0) { raw_putc(*m++); } while (*name != 0) { raw_putc(*name++); } for (;;) { } }
/* обгортка обробника SysTick: вартість тіку ядра цілком */
extern void port_systick(void);
void SysTick_Handler(void)
{
  uint32_t t0 = SysTick->VAL, d;
  port_systick();
  d = (t0 - SysTick->VAL) / (SystemCoreClock / 1000000U);   /* лічильник рахує вниз, тік ще не минув */
  if (d < 1000U) { tick_isr_sum += d; tick_isr_n++; if (d > tick_isr_max) { tick_isr_max = d; } }
}
void vApplicationMallocFailedHook(void) { if (heap_test != 0U) { malloc_hook_n++; return; } const char *m = "\r\nMALLOC FAILED\r\n"; while (*m != 0) { raw_putc(*m++); } for (;;) { } }

static void sd_write_block(void)
{
  uint8_t r7[4]; uint16_t i;
  PROBE_BUSY(1);
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET);
  (void)SD_Cmd(24U, 0U, 0xFFU, r7);
  (void)SD_Xfer(0xFEU);
  for (i = 0U; i < 512U; i++) { (void)SD_Xfer((uint8_t)i); }
  (void)SD_Xfer(0xFFU); (void)SD_Xfer(0xFFU); (void)SD_Xfer(0xFFU);
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
  (void)SD_Xfer(0xFFU);
  PROBE_BUSY(0);
}

/* ---- задачі ---- */
static void imu_task(void *a)
{
  TickType_t last = xTaskGetTickCount();
  uint32_t due = perf_us() + IMU_PERIOD_US;
  (void)a;
  for (;;)
  {
    mpu6050_raw_t ac, g; uint32_t now, late, t0;
    vTaskDelayUntil(&last, pdMS_TO_TICKS(IMU_PERIOD_US / 1000U));
    now = perf_us(); late = now - due; due += IMU_PERIOD_US;
    if (bench != 0U)
    {
      perf_add(&st_late, late);
      if (late > IMU_PERIOD_US) { imu_missed += late / IMU_PERIOD_US; due = now + IMU_PERIOD_US; }
    }
    t0 = now;
    imu_runs++;
    if (mpu6050_read_accel(&bus, MPU6050_ADDR, &ac) == BUS_OK) { last_mag = mpu6050_magnitude_mg(&ac); }
    (void)mpu6050_read_gyro(&bus, MPU6050_ADDR, &g);
    if (armed && (det_impact(last_mag, 3000U) || det_rotation(g.x, g.y, g.z, 300U))) { next_long = perf_us(); }
    if (bench != 0U) { perf_add(&st_imu, perf_us() - t0); }
  }
}
static void baro_task(void *a)
{
  TickType_t last = xTaskGetTickCount(); (void)a;
  for (;;)
  {
    int32_t ut; uint32_t t0;
    vTaskDelayUntil(&last, pdMS_TO_TICKS(1000));
    t0 = perf_us(); (void)bmp180_read_ut(&bus, BMP180_ADDR, &ut);
    if (bench != 0U) { perf_add(&st_baro, perf_us() - t0); }
  }
}
static void light_task(void *a)
{
  TickType_t last = xTaskGetTickCount(); (void)a;
  for (;;)
  {
    uint32_t raw, mv, t0;
    vTaskDelayUntil(&last, pdMS_TO_TICKS(100));
    light_runs++;
    t0 = perf_us(); (void)ADC_ReadLight(&raw, &mv);
    if (bench != 0U) { perf_add(&st_light, perf_us() - t0); }
  }
}
static void event_task(void *a)
{
  (void)a;
  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    PROBE_EVT_OFF();
    if (bench != 0U) { perf_add(&st_evt, perf_us() - evt_t); }
    evt_pending = 0U;
  }
}
static void long_task(void *a)
{
  (void)a;
  for (;;)
  {
    uint32_t now = perf_us();
    if (long_on && (int32_t)(now - next_long) >= 0)
    {
      uint32_t t0 = now;
      next_long = now + ((bench == 2U) ? 5000000U : 1000000U);
      sd_write_block(); perf_add(&st_long, perf_us() - t0); long_runs++;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void bench_start_run(uint8_t n, uint32_t sec)
{
  TaskStatus_t ts[MAXT]; UBaseType_t k, i;
  perf_stat_init(&st_imu, "imu"); perf_stat_init(&st_baro, "baro"); perf_stat_init(&st_light, "light");
  perf_stat_init(&st_cli, "cli"); perf_stat_init(&st_long, "sdwrite"); perf_stat_init(&st_late, "imu_late");
  perf_stat_init(&st_evt, "evt_latency");
  imu_missed = 0U; long_runs = 0U; evt_pending = 0U; evt_lost = 0U; tick_hook_max = 0U; tick_hook_n = 0U;
  armed = (n >= 2U);
  bench_start = perf_us(); bench_end = bench_start + sec * 1000000U;
  next_long = bench_start + 1000000U; evt_due = bench_start + 300000U;
  k = uxTaskGetSystemState(ts, MAXT, NULL);
  for (i = 0U; i < k && i < MAXT; i++) { snap[i] = ts[i].ulRunTimeCounter; snap_h[i] = ts[i].xHandle; }
  snap_k = k;
  snap_idle = ulTaskGetIdleRunTimeCounter();
  long_on = (n >= 2U); evt_gen = (n >= 2U); bench = n;
  printf("BENCH S%u start: %lu s\r\n", n, (unsigned long)sec);
}

static void print_stat(const perf_stat_t *s)
{
  printf("STAT name=%s n=%lu min_us=%lu avg_us=%lu max_us=%lu\r\n", s->name,
         (unsigned long)s->count, (unsigned long)s->min, (unsigned long)perf_avg(s), (unsigned long)s->max);
}

static void bench_report(uint32_t total)
{
  TaskStatus_t ts[MAXT]; UBaseType_t k, i; uint32_t idle = ulTaskGetIdleRunTimeCounter() - snap_idle;
  uint8_t n = bench;
  bench = 0U; long_on = 0U; evt_gen = 0U;
  printf("BENCH S%u done: window_us=%lu load_pct=%lu imu_missed=%lu long_runs=%lu rx_overruns=%lu evt_lost=%lu\r\n",
         n, (unsigned long)total, (unsigned long)(100U - (uint32_t)((uint64_t)idle * 100U / total)),
         (unsigned long)imu_missed, (unsigned long)long_runs, (unsigned long)rx_overruns, (unsigned long)evt_lost);
  print_stat(&st_imu); print_stat(&st_baro); print_stat(&st_light); print_stat(&st_cli);
  print_stat(&st_long); print_stat(&st_late); print_stat(&st_evt);
  printf("HIST imu_lateness_us:");
  for (i = 0U; i < PERF_BINS; i++) { printf(" %lu", (unsigned long)st_late.hist[i]); }
  printf("\r\n");
  k = uxTaskGetSystemState(ts, MAXT, NULL);
  for (i = 0U; i < k && i < MAXT; i++)
  {
    uint32_t base = 0U; UBaseType_t j;
    for (j = 0U; j < snap_k; j++) { if (snap_h[j] == ts[i].xHandle) { base = snap[j]; } }
    printf("TASK name=%s runtime_us=%lu prio=%u stack_free_words=%u\r\n", ts[i].pcTaskName,
           (unsigned long)(ts[i].ulRunTimeCounter - base), (unsigned)ts[i].uxCurrentPriority,
           (unsigned)ts[i].usStackHighWaterMark);
  }
  printf("HEAP free=%u min_ever_free=%u total=%u\r\n", (unsigned)xPortGetFreeHeapSize(),
         (unsigned)xPortGetMinimumEverFreeHeapSize(), (unsigned)configTOTAL_HEAP_SIZE);
  printf("TICKHOOK n=%lu max_us=%lu\r\n", (unsigned long)tick_hook_n, (unsigned long)tick_hook_max);
  if (auto_next != 0U && auto_next < 3U) { auto_next++; bench_start_run(auto_next, 12U); }
  else if (auto_next == 3U) { auto_next = 4U; }
  else { auto_next = 0U; }
}

/* ---------- сценарії, специфічні для ОС ---------- */
static void busy_us(uint32_t us) { uint32_t t0 = perf_us(); while ((perf_us() - t0) < us) { } }
/* тимчасові задачі не видаляють себе самі: їх видаляє bench, і памʼять повертається одразу */
static void park(void)        { for (;;) { vTaskDelay(portMAX_DELAY); } }
static void inv_low(void *a)  { (void)a; xSemaphoreTake(os_lock, portMAX_DELAY); busy_us(40000U); xSemaphoreGive(os_lock); l_done = 1U; park(); }
static void inv_high(void *a) { uint32_t t0 = perf_us(); (void)a; xSemaphoreTake(os_lock, portMAX_DELAY); h_wait_us = perf_us() - t0; xSemaphoreGive(os_lock); h_done = 1U; park(); }
static void inv_mid(void *a)  { (void)a; busy_us(150000U); m_done = 1U; park(); }
static void hog(void *a)      { (void)a; busy_us(300000U); park(); }
static void q_consumer(void *a)
{
  uint32_t v; (void)a;
  for (;;) { if (xQueueReceive(os_q, &v, portMAX_DELAY) == pdTRUE) { q_used++; busy_us(5000U); } }
}
static TaskHandle_t h_ping, h_pong;
static volatile uint32_t cs_min = 0xFFFFFFFFU, cs_sum, cs_n;
static void pong(void *a) { (void)a; for (;;) { (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY); xTaskNotifyGive(h_ping); } }
static void ping(void *a)
{
  uint32_t i, t0, d; (void)a;
  for (i = 0U; i < 1000U; i++)
  {
    t0 = perf_us(); xTaskNotifyGive(h_pong); (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY); d = perf_us() - t0;
    if (d < cs_min) { cs_min = d; }
    if (d < 200U) { cs_sum += d; cs_n++; }       /* без витіснень задачею imu */
  }
  h_ping = NULL; park();
}
static void overflow_fn(void) { volatile uint32_t buf[96]; uint32_t i; for (i = 0U; i < 96U; i++) { buf[i] = i; } (void)buf[95]; }
static void ovf_task(void *a) { (void)a; for (;;) { overflow_fn(); vTaskDelay(1); } }

static void os_scenarios(void)
{
  uint8_t k; uint32_t i0, l0, idle0, t0; static void *blk[64]; uint32_t n, f0;
  /* 1. інверсія пріоритетів: мʼютекс і двійковий семафор */
  for (k = 0U; k < 2U; k++)
  {
    if (k == 0U) { os_lock = xSemaphoreCreateMutex(); }
    else { os_lock = xSemaphoreCreateBinary(); (void)xSemaphoreGive(os_lock); }
    TaskHandle_t hl, hh, hm;
    l_done = h_done = m_done = 0U; h_wait_us = 0U;
    xTaskCreate(inv_low, "L", 96, NULL, 1, &hl);
    vTaskDelay(pdMS_TO_TICKS(5));
    xTaskCreate(inv_high, "H", 96, NULL, 5, &hh);
    xTaskCreate(inv_mid, "M", 96, NULL, 4, &hm);
    while (h_done == 0U || m_done == 0U || l_done == 0U) { vTaskDelay(pdMS_TO_TICKS(10)); }
    vTaskDelete(hl); vTaskDelete(hh); vTaskDelete(hm);
    vSemaphoreDelete(os_lock);
    printf("OS1 inversion lock=%s h_wait_us=%lu (L тримає 40 мс, M займає 150 мс) heap_free=%u\r\n", (k == 0U) ? "mutex" : "binsem",
           (unsigned long)h_wait_us, (unsigned)xPortGetFreeHeapSize());
  }
  /* 3. голодування */
  i0 = imu_runs; l0 = light_runs; idle0 = ulTaskGetIdleRunTimeCounter(); t0 = perf_us();
  { TaskHandle_t hg;
  xTaskCreate(hog, "hog", 96, NULL, 5, &hg);
  vTaskDelay(pdMS_TO_TICKS(20));
  while ((perf_us() - t0) < 300000U) { vTaskDelay(pdMS_TO_TICKS(10)); }
  vTaskDelete(hg); }
  printf("OS3 starvation hog_prio=5 window_us=%lu imu_runs=%lu (очікувано 12) light_runs=%lu (очікувано 3) idle_us=%lu\r\n",
         (unsigned long)(perf_us() - t0), (unsigned long)(imu_runs - i0), (unsigned long)(light_runs - l0),
         (unsigned long)(ulTaskGetIdleRunTimeCounter() - idle0));
  vTaskDelay(pdMS_TO_TICKS(100));
  /* 4. вичерпання черги: ISR кладе подію кожні 2 мс, споживач обробляє 5 мс */
  {
    TaskHandle_t hc;
    os_q = xQueueCreate(4, sizeof(uint32_t)); q_sent = q_fail = q_used = 0U;
    xTaskCreate(q_consumer, "qcons", 96, NULL, 2, &hc);
    q_gen = 1U; vTaskDelay(pdMS_TO_TICKS(500)); q_gen = 0U;
    vTaskDelay(pdMS_TO_TICKS(50));
    vTaskDelete(hc);
    printf("OS4 queue len=4 period_ms=2 work_ms=5 window_ms=500 sent=%lu failed=%lu consumed=%lu heap_free=%u\r\n",
           (unsigned long)q_sent, (unsigned long)q_fail, (unsigned long)q_used, (unsigned)xPortGetFreeHeapSize());
    vQueueDelete(os_q); os_q = NULL;
  }
  vTaskDelay(pdMS_TO_TICKS(50));
  /* 5. вичерпання купи */
  f0 = xPortGetFreeHeapSize(); heap_test = 1U; malloc_hook_n = 0U;
  for (n = 0U; n < 64U; n++) { blk[n] = pvPortMalloc(256U); if (blk[n] == NULL) { break; } }
  printf("OS5 heap free_before=%lu blocks_256=%lu free_after=%lu malloc_failed_hook=%lu\r\n", (unsigned long)f0,
         (unsigned long)n, (unsigned long)xPortGetFreeHeapSize(), (unsigned long)malloc_hook_n);
  printf("OS5 xTaskCreate(stack 512 слів) при вичерпаній купі: %s\r\n",
         (xTaskCreate(hog, "big", 512, NULL, 1, NULL) == pdPASS) ? "створено" : "errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY");
  while (n > 0U) { vPortFree(blk[--n]); }
  heap_test = 0U;
  /* вартість перемикання контексту: обмін сповіщеннями двох задач */
  xTaskCreate(pong, "pong", 96, NULL, 3, &h_pong);
  xTaskCreate(ping, "ping", 96, NULL, 3, &h_ping);
  { TaskHandle_t hp = h_ping;
  while (h_ping != NULL) { vTaskDelay(pdMS_TO_TICKS(20)); }
  vTaskDelete(hp); vTaskDelete(h_pong); }
  printf("CTXSW roundtrips=%lu min_roundtrip_us=%lu avg_roundtrip_us=%lu (одне перемикання ≈ половина)\r\n",
         (unsigned long)cs_n, (unsigned long)cs_min, (unsigned long)(cs_n ? cs_sum / cs_n : 0U));
  printf("TICKISR n=%lu avg_us=%lu max_us=%lu tick_hz=%u\r\n", (unsigned long)tick_isr_n,
         (unsigned long)(tick_isr_n ? tick_isr_sum / tick_isr_n : 0U), (unsigned long)tick_isr_max, (unsigned)configTICK_RATE_HZ);
  printf("HEAP free=%u min_ever_free=%u total=%u\r\n", (unsigned)xPortGetFreeHeapSize(),
         (unsigned)xPortGetMinimumEverFreeHeapSize(), (unsigned)configTOTAL_HEAP_SIZE);
  /* 2. переповнення стека — останнім, бо хук зупиняє систему */
  printf("OS2 stack overflow: задача ovf зі стеком 64 слова, локальний масив 96 слів\r\n");
  vTaskDelay(pdMS_TO_TICKS(20));
  xTaskCreate(ovf_task, "ovf", 64, NULL, 3, NULL);
}

static void bench_task(void *a)
{
  (void)a;
  printf("FW %s tick_hz=%u\r\n", FW_GIT, (unsigned)configTICK_RATE_HZ);
  printf("AUTO: S1 6 c, S2 і S3 по 12 c; далі CLI: bench 1|2|3, arm, disarm\r\n");
  bench_start_run(1U, 6U);
  for (;;)
  {
    uint32_t t;
    vTaskDelay(pdMS_TO_TICKS(10));
    t = perf_us();
    if (bench != 0U && (int32_t)(t - bench_end) >= 0) { bench_report(t - bench_start); }
    if (auto_next == 4U) { auto_next = 0U; os_scenarios(); }
  }
}

static void cli_task(void *a)
{
  static char line[32]; static uint8_t n;
  (void)a;
  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    while (rx_r != rx_w)
    {
      uint32_t t0 = perf_us();
      char c = (char)rx_ring[rx_r++ & 63U];
      if (c != '\n' && c != '\r') { if (n < sizeof(line) - 1U) { line[n++] = c; } continue; }
      line[n] = 0; n = 0U;
      if (strcmp(line, "arm") == 0)         { armed = 1U; (void)HAL_UART_Transmit(&huart1, (uint8_t *)"ARMED\r\n", 7U, 50U); }
      else if (strcmp(line, "disarm") == 0) { armed = 0U; (void)HAL_UART_Transmit(&huart1, (uint8_t *)"DISARMED\r\n", 10U, 50U); }
      else if (strncmp(line, "bench ", 6) == 0) { auto_next = 0U; bench_start_run((uint8_t)(line[6] - '0'), 10U); }
      else if (line[0] != 0)                { (void)HAL_UART_Transmit(&huart1, (uint8_t *)"?\r\n", 3U, 50U); }
      if (bench != 0U) { perf_add(&st_cli, perf_us() - t0); }
    }
  }
}

void rtos_run(void)
{
  GPIO_InitTypeDef g = {0};
  real_bus = platform_i2c1_bus();
  { uint8_t cfg[2] = {0x1BU, 0x10U}; (void)real_bus.xfer(real_bus.ctx, MPU6050_ADDR, cfg, 2U, NULL, 0U); }
  bus = real_bus; bus.xfer = locked_xfer;
  bus_mutex = xSemaphoreCreateMutex();
  g.Pin = GPIO_PIN_14 | GPIO_PIN_15; g.Mode = GPIO_MODE_OUTPUT_PP; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &g);
  HAL_NVIC_SetPriority(USART1_IRQn, 6, 0); HAL_NVIC_EnableIRQ(USART1_IRQn);
  (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U);
  perf_stat_init(&st_imu, "imu"); perf_stat_init(&st_baro, "baro"); perf_stat_init(&st_light, "light");
  perf_stat_init(&st_cli, "cli"); perf_stat_init(&st_long, "sdwrite"); perf_stat_init(&st_late, "imu_late");
  perf_stat_init(&st_evt, "evt_latency");
  configASSERT(bus_mutex != NULL);
  xTaskCreate(event_task, "event", 128, NULL, 5, &h_event);
  xTaskCreate(imu_task,   "imu",   384, NULL, 4, NULL);
  xTaskCreate(baro_task,  "baro",  256, NULL, 3, NULL);
  xTaskCreate(light_task, "light", 192, NULL, 3, NULL);
  xTaskCreate(cli_task,   "cli",   192, NULL, 3, &h_cli);
  xTaskCreate(bench_task, "bench", 512, NULL, 2, NULL);
  xTaskCreate(long_task,  "longop", 256, NULL, 1, NULL);
  uwTickFreq = (HAL_TickFreqTypeDef)(1000U / configTICK_RATE_HZ);   /* HAL-мс при іншій частоті тіку */
  SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;     /* до старту ядра SysTick_Handler = порт ОС */
  vTaskStartScheduler();

  for (;;) { }
}
