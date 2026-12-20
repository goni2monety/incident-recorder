/* BSP: HAL, FreeRTOS і вимірювальний код. Єдине місце (разом з app_main.c), де видно ОС.
 * Тут же сценарії п. 9 методички: вони керують AO через події й налаштування AppCfg. */
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "semphr.h"
#include "perfstat.h"

extern UART_HandleTypeDef huart1;
extern uint8_t SD_Xfer(uint8_t out);
extern uint8_t SD_Cmd(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t *r7);
extern int ADC_ReadLight(uint32_t *raw, uint32_t *mv);

#ifndef FW_GIT
#define FW_GIT "unknown"
#endif
#ifndef SCN_FATAL
#define SCN_FATAL 0        /* 1 — переповнення стека, 2 — черга (POST без запасу), 3 — вичерпання пулу (Q_NEW) */
#endif

#define PROBE_EVT_ON()  (GPIOB->BSRR = GPIO_PIN_14)
#define PROBE_EVT_OFF() (GPIOB->BSRR = (uint32_t)GPIO_PIN_14 << 16)
#define PROBE_BUSY(x)   (GPIOB->BSRR = (x) ? GPIO_PIN_15 : ((uint32_t)GPIO_PIN_15 << 16))
#define MAXT            14U
#define STACK_TEST      0xFFFFFFFFU

AppCfg g_cfg = { 1000U, 30000U, 8U, 0U, 0U, 0U, 0U, 5000U, 0U, 0U };
AppCnt g_cnt;

static perf_stat_t st[ST_N];
static const char *const st_name[ST_N] = { "imu", "baro", "light", "cli", "sdwrite", "imu_late", "evt_latency",
                                           "alarm_react", "bus_wait", "abort_stop" };
static volatile uint8_t bench;
static volatile uint32_t evt_t, evt_due, rnd = 12345U;
static volatile uint8_t evt_pending, evt_gen, flood;
static volatile uint32_t flood_sent, flood_fail;
static uint32_t rx_overruns, tick_hook_max, tick_hook_n;
static volatile uint32_t tick_isr_max, tick_isr_sum, tick_isr_n;
static uint32_t snap[MAXT], snap_idle;
static TaskHandle_t snap_h[MAXT];
static UBaseType_t snap_k;
static uint8_t qmax[7];
static QActive * const *const ao_list[7] = { &AO_Logger, &AO_Console, &AO_Controller, &AO_Sensor, &AO_Bus, &AO_Capture, &AO_Hog };
static const char *const ao_name[7] = { "logger", "console", "control", "sensor", "bus", "capture", "hog" };
static volatile int l_dummy;
static volatile uint8_t qf_up;     /* QF запущено: до цього тік не чіпає AO */

/* ---------- час ---------- */
extern uint32_t ulPortTicksDeferred(void);
extern void vPortTickYieldRequest(void);
extern void vPortEnableTickDeferral(void);
static uint32_t perf_us(void)
{
  uint32_t ms, val;
  do { ms = HAL_GetTick() + ulPortTicksDeferred(); val = SysTick->VAL; } while (ms != HAL_GetTick() + ulPortTicksDeferred());
  return ms * 1000U + (SysTick->LOAD - val) / (SystemCoreClock / 1000000U);
}
uint32_t perf_us_rt(void) { return perf_us(); }
uint32_t BSP_us(void) { return perf_us(); }
/* сценарій «переповнення стека»: локальний масив більший за стек AO; окрема функція, щоб кадр у 1 КБ
 * не займав стек кожного виклику BSP_busy_us */
static __attribute__((noinline)) void stack_eater(void)
{
  volatile uint32_t buf[256]; uint32_t i;
  for (i = 0U; i < 256U; i++) { buf[i] = i; }
  l_dummy = (int)buf[255];
}
void BSP_busy_us(uint32_t us)
{
  if (us == STACK_TEST) { stack_eater(); return; }
  { uint32_t t0 = perf_us(); while ((perf_us() - t0) < us) { } }
}
void BSP_block_ms(uint32_t ms) { vTaskDelay(BSP_MS(ms)); }
void BSP_stat(unsigned id, uint32_t us) { if (bench != 0U) { perf_add(&st[id], us); } }
void BSP_evt_ack(uint32_t t_isr_us)
{
  PROBE_EVT_OFF();
  if (bench != 0U) { perf_add(&st[ST_EVT], perf_us() - t_isr_us); }
  evt_pending = 0U;
}

/* ---------- периферія ---------- */
int BSP_adc_light(void) { uint32_t raw, mv; return ADC_ReadLight(&raw, &mv); }
void BSP_sd_begin(void)
{
  uint8_t r7[4];
  PROBE_BUSY(1);
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET);
  (void)SD_Cmd(24U, 0U, 0xFFU, r7);
  (void)SD_Xfer(0xFEU);
}
void BSP_sd_data(uint16_t pos, uint16_t n) { uint16_t i; for (i = 0U; i < n; i++) { (void)SD_Xfer((uint8_t)(pos + i)); } }
void BSP_sd_end(void)
{
  (void)SD_Xfer(0xFFU); (void)SD_Xfer(0xFFU); (void)SD_Xfer(0xFFU);
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
  (void)SD_Xfer(0xFFU);
  PROBE_BUSY(0);
}
void BSP_uart_puts(const char *s) { (void)HAL_UART_Transmit(&huart1, (uint8_t *)s, (uint16_t)strlen(s), 50U); }
static void raw_putc(char c) { while ((USART1->SR & USART_SR_TXE) == 0U) { } USART1->DR = (uint8_t)c; }
static void raw_puts(const char *m) { while (*m != 0) { raw_putc(*m++); } }

/* ---------- UART RX: ISR лише створює подію й кладе її в чергу Console ---------- */
static uint8_t rx_b;
void USART1_IRQHandler(void) { HAL_UART_IRQHandler(&huart1); }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  BaseType_t w = pdFALSE;
  if (h == &huart1)
  {
    CharEvt *ev;
    Q_NEW_X_FROM_ISR(ev, CharEvt, 2U, CHAR_SIG);
    if (ev != (CharEvt *)0)
    {
      ev->ch = (char)rx_b;
      if (QACTIVE_POST_X_FROM_ISR(AO_Console, &ev->super, 2U, &w, (void *)0)) { g_cnt.rx_posted++; } else { g_cnt.rx_dropped++; }
    }
    else { g_cnt.rx_dropped++; }
    (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U);
    portYIELD_FROM_ISR(w);
  }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  if (h == &huart1) { rx_overruns++; (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U); }
}

/* ---------- тік ОС: HAL-час, тік QP, генератори подій ---------- */
void vApplicationTickHook(void)
{
  uint32_t t0;
  BaseType_t w = pdFALSE;
  unsigned i;
  HAL_IncTick();
  if (qf_up == 0U) { return; }
  t0 = perf_us();
  QTIMEEVT_TICK_FROM_ISR(0U, &w, (void *)0);
  if (evt_gen != 0U && (int32_t)(t0 - evt_due) >= 0)
  {
    rnd = rnd * 1103515245U + 12345U;
    evt_due = t0 + 100000U + ((rnd >> 16) % 300000U);
    if (evt_pending != 0U) { g_cnt.evt_lost++; }
    else
    {
      StampEvt *ev = Q_NEW_FROM_ISR(StampEvt, EVT_B_SIG);
      ev->t = t0; evt_t = t0; PROBE_EVT_ON(); evt_pending = 1U;
      QACTIVE_POST_FROM_ISR(AO_Capture, &ev->super, &w, (void *)0);   /* без запасу: переповнення черги = помилка проєкту */
    }
  }
  if (flood != 0U && (tick_hook_n & 1U) == 0U)
  {
    CharEvt *ev;
    if (flood == 1U)    /* з запасом: події можна втратити, втрати рахуються */
    {
      Q_NEW_X_FROM_ISR(ev, CharEvt, 0U, CHAR_SIG);
      if (ev != (CharEvt *)0) { ev->ch = 'x'; if (QACTIVE_POST_X_FROM_ISR(AO_Console, &ev->super, 2U, &w, (void *)0)) { flood_sent++; } else { flood_fail++; } }
      else { flood_fail++; }
    }
    else                /* flood == 2: без запасу — очікуємо Q_onError у qf_port */
    {
      ev = Q_NEW_FROM_ISR(CharEvt, CHAR_SIG); ev->ch = 'x';
      QACTIVE_POST_FROM_ISR(AO_Console, &ev->super, &w, (void *)0); flood_sent++;
    }
  }
  for (i = 0U; i < 7U; i++)   /* заповненість черг (вибірково, на кожному тіку) */
  {
    UBaseType_t n = uxQueueMessagesWaitingFromISR((*ao_list[i])->eQueue);
    if (n > qmax[i]) { qmax[i] = (uint8_t)n; }
  }
  t0 = perf_us() - t0; tick_hook_n++;
  if (t0 > tick_hook_max && t0 < 1000U) { tick_hook_max = t0; }
  if (w != pdFALSE) { vPortTickYieldRequest(); }
}

static void raw_hex(uint32_t v) { int i; for (i = 28; i >= 0; i -= 4) { raw_putc("0123456789abcdef"[(v >> i) & 0xFU]); } }
void hardfault_report(uint32_t sp_main, uint32_t sp_proc)
{
  uint32_t *f = (uint32_t *)sp_proc; unsigned i;
  raw_puts("\r\nHARDFAULT psp="); raw_hex(sp_proc); raw_puts(" msp="); raw_hex(sp_main);
  raw_puts(" cfsr="); raw_hex(*(volatile uint32_t *)0xE000ED28U);
  raw_puts(" cur="); raw_puts(pcTaskGetName(xTaskGetCurrentTaskHandle()));
  for (i = 0U; i < 8U; i++) { raw_puts(" f"); raw_putc((char)('0' + i)); raw_putc('='); raw_hex(f[i]); }
  raw_puts("\r\n");
  for (;;) { }
}

/* ---------- хуки ---------- */
void rtos_assert(const char *f, int l) { __asm volatile ("cpsid i"); printf("ASSERT %s:%d task=%s\r\n", f, l, pcTaskGetName(xTaskGetCurrentTaskHandle())); for (;;) { } }
void vApplicationStackOverflowHook(TaskHandle_t t, char *name)
{
  (void)t; raw_puts("\r\nSTACK OVERFLOW "); raw_puts(name); raw_puts("\r\n");
  for (;;) { }
}
void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stk, uint32_t *sz)
{
  static StaticTask_t idle_tcb; static StackType_t idle_stk[configMINIMAL_STACK_SIZE];
  *tcb = &idle_tcb; *stk = idle_stk; *sz = configMINIMAL_STACK_SIZE;
}
static void raw_hex(uint32_t v);
Q_NORETURN Q_onError(char const * const module, int_t const id)
{
  char b[12]; int n = 0; unsigned v = (unsigned)id;
  __asm volatile ("cpsid i");
  raw_puts("\r\nQ_onError module="); raw_puts(module); raw_puts(" id=");
  do { b[n++] = (char)('0' + v % 10U); v /= 10U; } while (v != 0U);
  while (n > 0) { raw_putc(b[--n]); }
  raw_puts(" task="); raw_puts(pcTaskGetName(xTaskGetCurrentTaskHandle())); raw_puts(" ra="); raw_hex((uint32_t)__builtin_return_address(0));
  raw_puts("\r\n");
  for (;;) { }
}
void QF_onCleanup(void) { }
extern void port_systick(void);
extern uint32_t ulPortCriticalNesting(void);
static volatile uint32_t isr_in_crit, isr_primask;
void SysTick_Handler(void)
{
  uint32_t t0 = SysTick->VAL, d, def = 0U;
  if (ulPortCriticalNesting() != 0U) { isr_in_crit++; def = 1U; }   /* Wokwi не маскує SysTick при PRIMASK = 1: порт відкладає такий тік */
  if (__get_PRIMASK() != 0U) { isr_primask++; def = 1U; }
  port_systick();
  if (def != 0U) { return; }
  d = (t0 - SysTick->VAL) / (SystemCoreClock / 1000000U);
  if (d < 1000U) { tick_isr_sum += d; tick_isr_n++; if (d > tick_isr_max) { tick_isr_max = d; } }
}

void QF_onStartup(void)
{
  uwTickFreq = (HAL_TickFreqTypeDef)(1000U / configTICK_RATE_HZ);
  qf_up = 1U;
  vPortEnableTickDeferral();
  SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;     /* до старту ядра SysTick_Handler = порт ОС */
}

static QEvt const e_arm = QEVT_INITIALIZER(CMD_ARM_SIG);
static QEvt const e_disarm = QEVT_INITIALIZER(CMD_DISARM_SIG);
static QEvt const e_log_req = QEVT_INITIALIZER(LOG_REQ_SIG);
static QEvt const e_hog_start = QEVT_INITIALIZER(HOG_START_SIG);
static QEvt const e_hog_stop = QEVT_INITIALIZER(HOG_STOP_SIG);
void BSP_post_cmd(unsigned sig)
{
  QEvt const *e = (sig == CMD_ARM_SIG) ? &e_arm : &e_disarm;
  QACTIVE_POST(AO_Controller, e, (void *)0);
}
void BSP_hog_prio(unsigned p) { vTaskPrioritySet(AO_Hog->thread, (UBaseType_t)p); }

/* ======================= вимірювання (як у ЛР4) ======================= */
static void stats_reset(void)
{
  unsigned i;
  for (i = 0U; i < ST_N; i++) { perf_stat_init(&st[i], st_name[i]); }
  memset((void *)&g_cnt, 0, sizeof(g_cnt));
  memset(qmax, 0, sizeof(qmax));
  tick_hook_max = 0U; tick_hook_n = 0U; evt_pending = 0U;
}

static void print_stat(const perf_stat_t *s)
{
  printf("STAT name=%s n=%lu min_us=%lu avg_us=%lu max_us=%lu\r\n", s->name,
         (unsigned long)s->count, (unsigned long)s->min, (unsigned long)perf_avg(s), (unsigned long)s->max);
}

static void snap_start(void)
{
  TaskStatus_t ts[MAXT]; UBaseType_t k, i;
  k = uxTaskGetSystemState(ts, MAXT, NULL);
  for (i = 0U; i < k && i < MAXT; i++) { snap[i] = ts[i].ulRunTimeCounter; snap_h[i] = ts[i].xHandle; }
  snap_k = k; snap_idle = ulTaskGetIdleRunTimeCounter();
}

static void report(const char *tag, uint32_t total, int tasks)
{
  TaskStatus_t ts[MAXT]; UBaseType_t k, i; uint32_t idle = ulTaskGetIdleRunTimeCounter() - snap_idle;
  unsigned s;
  printf("%s done: window_us=%lu load_pct=%lu imu_missed=%lu long_runs=%lu rx_overruns=%lu evt_lost=%lu evt_ignored=%lu\r\n",
         tag, (unsigned long)total, (unsigned long)(100U - (uint32_t)((uint64_t)idle * 100U / total)),
         (unsigned long)g_cnt.imu_missed, (unsigned long)g_cnt.long_runs, (unsigned long)rx_overruns,
         (unsigned long)g_cnt.evt_lost, (unsigned long)g_cnt.evt_ignored);
  for (s = 0U; s < ST_N; s++) { if (st[s].count != 0U || s < ST_ALARM) { print_stat(&st[s]); } }
  if (!tasks) { return; }
  printf("HIST imu_lateness_us:");
  for (s = 0U; s < PERF_BINS; s++) { printf(" %lu", (unsigned long)st[ST_LATE].hist[s]); }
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
  printf("QUEUE max_sampled:");
  for (s = 0U; s < 7U; s++) { printf(" %s=%u", ao_name[s], (unsigned)qmax[s]); }
  printf("\r\n");
  printf("POOL blocks=%u free=%u min_free=%u evt_size=%u\r\n", (unsigned)APP_POOL_BLOCKS, (unsigned)QF_getPoolFree(1U),
         (unsigned)QF_getPoolMin(1U), (unsigned)APP_EVT_MAX_SIZE);
  printf("TICKHOOK n=%lu max_us=%lu\r\n", (unsigned long)tick_hook_n, (unsigned long)tick_hook_max);
  printf("TICKISR n=%lu avg_us=%lu max_us=%lu tick_hz=%u\r\n", (unsigned long)tick_isr_n,
         (unsigned long)(tick_isr_n ? tick_isr_sum / tick_isr_n : 0U), (unsigned long)tick_isr_max, (unsigned)configTICK_RATE_HZ);
  printf("TICKISR deferred_in_crit=%lu deferred_primask=%lu\r\n", (unsigned long)isr_in_crit, (unsigned long)isr_primask);
}

static void stop_logger(void)       /* обірвати можливий запис, щоб він не перейшов у наступний прогін */
{
  StampEvt *a = Q_NEW(StampEvt, LOG_ABORT_SIG);
  a->t = perf_us();
  QACTIVE_POST(AO_Logger, &a->super, (void *)0);
  vTaskDelay(pdMS_TO_TICKS(400));
}

static void bench_run(uint8_t n, uint32_t sec)
{
  uint32_t t0, tend;
  stats_reset();
  g_cfg.log_period_ms = (n == 2U) ? 5000U : 1000U; g_cfg.op_timeout_ms = 30000U; g_cfg.log_chunk = 8U;
  snap_start();
  printf("BENCH S%u start: %lu s\r\n", n, (unsigned long)sec);
  t0 = perf_us(); tend = t0 + sec * 1000000U; evt_due = t0 + 300000U;
  bench = n;
  if (n >= 2U) { evt_gen = 1U; BSP_post_cmd(CMD_ARM_SIG); }
  while ((int32_t)(perf_us() - tend) < 0) { vTaskDelay(pdMS_TO_TICKS(10)); }
  { uint32_t total = perf_us() - t0; char tag[16]; snprintf(tag, sizeof(tag), "BENCH S%u", n); report(tag, total, 1); }
  bench = 0U; evt_gen = 0U;
  BSP_post_cmd(CMD_DISARM_SIG);
  stop_logger();
}

/* ======================= сценарії п. 9 ======================= */
static void scn_begin(void) { stats_reset(); bench = 9U; }
static void scn_end(void)   { bench = 0U; }
static void wait_ms(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

/* 9.2 / 9.3.1: інверсія пріоритетів. Неправильний варіант — мʼютекс, як у ЛР4 (задачі FreeRTOS у BSP). */
static SemaphoreHandle_t os_lock;
static volatile uint32_t h_wait_us, l_done, h_done, m_done;
static void park(void) { for (;;) { vTaskDelay(portMAX_DELAY); } }
static void inv_low(void *a)  { (void)a; xSemaphoreTake(os_lock, portMAX_DELAY); BSP_busy_us(40000U); xSemaphoreGive(os_lock); l_done = 1U; park(); }
static void inv_high(void *a) { uint32_t t0 = perf_us(); (void)a; xSemaphoreTake(os_lock, portMAX_DELAY); h_wait_us = perf_us() - t0; xSemaphoreGive(os_lock); h_done = 1U; park(); }
static void inv_mid(void *a)  { (void)a; BSP_busy_us(150000U); m_done = 1U; park(); }
static StaticTask_t tcb_l, tcb_h, tcb_m; static StackType_t stk_l[96], stk_h[96], stk_m[96];
static StaticSemaphore_t sem_buf;
static void scn_inversion_mutex(void)
{
  uint8_t k;
  for (k = 0U; k < 1U; k++)   /* варіант з двійковим семафором залишено в ЛР4: у Wokwi він зависає з ПЗ-порту, див. журнал проблем */
  {
    TaskHandle_t hl, hh, hm;
    os_lock = (k == 0U) ? xSemaphoreCreateMutexStatic(&sem_buf) : xSemaphoreCreateBinaryStatic(&sem_buf);
    if (k == 1U) { (void)xSemaphoreGive(os_lock); }
    l_done = h_done = m_done = 0U; h_wait_us = 0U;
    hl = xTaskCreateStatic(inv_low, "L", 96, NULL, 1, stk_l, &tcb_l);
    wait_ms(5);
    hh = xTaskCreateStatic(inv_high, "H", 96, NULL, 5, stk_h, &tcb_h);
    hm = xTaskCreateStatic(inv_mid, "M", 96, NULL, 4, stk_m, &tcb_m);
    while (h_done == 0U || m_done == 0U || l_done == 0U) { wait_ms(10); }
    vTaskDelete(hl); vTaskDelete(hh); vTaskDelete(hm);
    vSemaphoreDelete(os_lock);
    wait_ms(50);
    printf("QP1a inversion lock=%s h_wait_us=%lu (L тримає 40 мс, M займає 150 мс)\r\n", (k == 0U) ? "mutex" : "binsem", (unsigned long)h_wait_us);
  }
}
/* варіант через Bus: Logger безперервно пише, Hog середнього пріоритету займає процесор, Sensor ходить до шини через Bus */
static void scn_inversion_bus(void)
{
  scn_begin();
  BSP_hog_prio(2U); g_cfg.hog_step_us = 5000U;
  QACTIVE_POST(AO_Hog, &e_hog_start, (void *)0);
  QACTIVE_POST(AO_Logger, &e_log_req, (void *)0);
  { uint32_t t0 = perf_us(); wait_ms(3000); scn_end();
    QACTIVE_POST(AO_Hog, &e_hog_stop, (void *)0);
    printf("QP1b inversion via Bus (Logger пише, Hog prio=2 безперервно): window_us=%lu imu_missed=%lu hog_steps=%lu\r\n",
           (unsigned long)(perf_us() - t0), (unsigned long)g_cnt.imu_missed, (unsigned long)g_cnt.hog_steps); }
  print_stat(&st[ST_BUSWAIT]); print_stat(&st[ST_IMU]); print_stat(&st[ST_LATE]);
  printf("QP1b queue_max sensor=%u bus=%u logger=%u\r\n", (unsigned)qmax[3], (unsigned)qmax[4], (unsigned)qmax[0]);
  stop_logger();
}
/* 9.2: голодування — високопріоритетний AO безперервно шле собі подію */
static void scn_starvation(void)
{
  uint32_t i0, l0, idle0, t0, ir, lr, hs;
  scn_begin();
  g_cnt.hog_steps = 0U;
  BSP_hog_prio(6U); g_cfg.hog_step_us = 5000U;
  vTaskPrioritySet(NULL, 7);     /* керуючий bench вище за Hog, інакше він сам не зможе його зупинити */
  i0 = g_cnt.imu_runs; l0 = g_cnt.light_runs; idle0 = ulTaskGetIdleRunTimeCounter(); t0 = perf_us();
  QACTIVE_POST(AO_Hog, &e_hog_start, (void *)0);
  wait_ms(20);
  while ((perf_us() - t0) < 55000U) { wait_ms(10); }   /* ≤ 2 тіки Sensor (+ барометр, відповідь Bus): довше — черга Sensor (8 подій) переповниться і спрацює Q_onError */
  ir = g_cnt.imu_runs - i0; lr = g_cnt.light_runs - l0; hs = g_cnt.hog_steps;
  { uint32_t w = perf_us() - t0, idle = ulTaskGetIdleRunTimeCounter() - idle0;
    QACTIVE_POST(AO_Hog, &e_hog_stop, (void *)0);
    wait_ms(100); scn_end(); BSP_hog_prio(3U); vTaskPrioritySet(NULL, 2);
    printf("QP2 starvation hog_prio=6 window_us=%lu imu_runs=%lu (без голодування було б 2) light_runs=%lu idle_us=%lu hog_steps=%lu\r\n",
           (unsigned long)w, (unsigned long)ir, (unsigned long)lr, (unsigned long)idle, (unsigned long)hs);
    printf("QP2 після зупинки Hog: imu_runs=%lu (прострочені тіки наздогнано), queue_max sensor=%u\r\n",
           (unsigned long)(g_cnt.imu_runs - i0), (unsigned)qmax[3]); }
}
/* 9.3.3: довгий RTC-крок у Controller; реакція на подію B */
static void scn_long_rtc(uint32_t work_us)
{
  scn_begin(); g_cfg.ctrl_work_us = work_us; g_cfg.log_period_ms = 60000U;
  evt_due = perf_us() + 100000U; evt_gen = 1U; BSP_post_cmd(CMD_ARM_SIG);
  wait_ms(3000);
  evt_gen = 0U; BSP_post_cmd(CMD_DISARM_SIG); wait_ms(200); scn_end(); g_cfg.ctrl_work_us = 0U;
  printf("QP3 controller_step_us=%lu\r\n", (unsigned long)work_us);
  print_stat(&st[ST_EVT]); print_stat(&st[ST_ALARM]);
  printf("QP3 evt_lost=%lu queue_max control=%u capture=%u\r\n", (unsigned long)g_cnt.evt_lost, (unsigned)qmax[2], (unsigned)qmax[5]);
}
/* 9.3.2 / 9.3.3 / 9.3.6: операція довша за таймаут -> LOG_ABORT; пізнє LOG_DONE відкидається */
static void scn_timeout(uint16_t chunk, uint32_t logger_block_ms, const char *name)
{
  uint32_t t0, waited = 0U;
  scn_begin();
  g_cfg.log_chunk = chunk; g_cfg.logger_block_ms = logger_block_ms; g_cfg.op_timeout_ms = 500U; g_cfg.log_period_ms = 60000U;
  BSP_post_cmd(CMD_ARM_SIG); t0 = perf_us();
  while (g_cnt.late_done == 0U && waited < 40000U) { wait_ms(50); waited += 50U; }
  wait_ms(200);
  BSP_post_cmd(CMD_DISARM_SIG); wait_ms(100); scn_end();
  g_cfg.log_chunk = 8U; g_cfg.logger_block_ms = 0U; g_cfg.op_timeout_ms = 30000U;
  printf("QP6 timeout_case=%s chunk=%u block_ms=%lu: incidents=%lu aborts=%lu late_done=%lu accepted_as_new=%lu wait_us=%lu\r\n", name,
         (unsigned)chunk, (unsigned long)logger_block_ms, (unsigned long)g_cnt.ctrl_incidents, (unsigned long)g_cnt.aborts,
         (unsigned long)g_cnt.late_done, (unsigned long)(g_cnt.ctrl_incidents > 1U ? g_cnt.ctrl_incidents - 1U : 0U), (unsigned long)(perf_us() - t0));
  print_stat(&st[ST_ABORT]);
}
/* 9.3.4: пачка подій швидша за споживача */
static void scn_queue(void)
{
  scn_begin(); g_cfg.console_work_us = 5000U; flood_sent = flood_fail = 0U;
  flood = 1U; wait_ms(500); flood = 0U; wait_ms(100); g_cfg.console_work_us = 0U; wait_ms(50); scn_end();
  printf("QP4 queue console len=8 margin=2 period_ms=2 work_ms=5 window_ms=500 sent=%lu dropped=%lu consumed=%lu queue_max=%u\r\n",
         (unsigned long)flood_sent, (unsigned long)flood_fail, (unsigned long)g_cnt.rx_consumed, (unsigned)qmax[1]);
}
/* 9.3.5: вичерпання пулу */
static void scn_pool(void)
{
  static StampEvt *held[APP_POOL_BLOCKS + 4U]; uint32_t n = 0U, k, fr, mn;
  scn_begin();
  /* утримання блоків — лише в короткій критичній секції: інші AO у цей час не отримують блок,
     інакше їхній Q_NEW (без запасу) завершився б Q_onError — це і є fail-fast поведінка QP */
  taskENTER_CRITICAL();
  while (n < APP_POOL_BLOCKS + 4U) { StampEvt *e = Q_NEW_X(StampEvt, 0U, ALARM_B_SIG); if (e == (StampEvt *)0) { break; } held[n++] = e; }
  fr = QF_getPoolFree(1U); mn = QF_getPoolMin(1U);
  for (k = 0U; k < n; k++) { QF_gc(&held[k]->super); }
  taskEXIT_CRITICAL();
  scn_end();
  printf("QP5 pool blocks=%u allocated_until_NULL=%lu free_now=%u min_free=%u\r\n", (unsigned)APP_POOL_BLOCKS, (unsigned long)n, (unsigned)fr, (unsigned)mn);
  printf("QP5 after_release free=%u\r\n", (unsigned)QF_getPoolFree(1U));
}
/* 9.3.7: відмова сенсора A */
static void scn_sensor_fail(void)
{
  scn_begin(); wait_ms(200);
  g_cnt.t_inject_us = perf_us(); g_cfg.imu_fail = 1U;
  wait_ms(500);
  { uint32_t tf = g_cnt.t_fault_us - g_cnt.t_inject_us; uint32_t tc = perf_us(); g_cfg.imu_fail = 0U; wait_ms(500);
    printf("QP7 sensor: faults=%lu time_to_fault_us=%lu recovered=%lu recover_us=%lu bus_faults=%lu bus_reqs=%lu bus_dones=%lu\r\n",
           (unsigned long)g_cnt.sensor_faults, (unsigned long)tf, (unsigned long)g_cnt.sensor_recovered,
           (unsigned long)(g_cnt.t_recover_us - tc), (unsigned long)g_cnt.bus_faults, (unsigned long)g_cnt.bus_reqs, (unsigned long)g_cnt.bus_dones); }
  scn_end();
}
/* 9.3.8: збій шини */
static void scn_bus_fail(void)
{
  scn_begin(); wait_ms(200);
  g_cnt.t_inject_us = perf_us(); g_cfg.bus_fail = 1U;
  wait_ms(600);
  { uint32_t tbf = g_cnt.t_busfault_us - g_cnt.t_inject_us; uint32_t tc = perf_us();
    printf("QP8 during: bus_faults=%lu time_to_bus_fault_us=%lu err_replies=%lu sensor_faults=%lu reqs=%lu dones=%lu\r\n",
           (unsigned long)g_cnt.bus_faults, (unsigned long)tbf, (unsigned long)g_cnt.bus_err_replies, (unsigned long)g_cnt.sensor_faults,
           (unsigned long)g_cnt.bus_reqs, (unsigned long)g_cnt.bus_dones);
    g_cfg.bus_fail = 0U; wait_ms(600);
    printf("QP8 after: sensor_recovered=%lu recover_us=%lu reqs=%lu dones=%lu imu_runs=%lu\r\n", (unsigned long)g_cnt.sensor_recovered,
           (unsigned long)(g_cnt.t_recover_us - tc), (unsigned long)g_cnt.bus_reqs, (unsigned long)g_cnt.bus_dones, (unsigned long)g_cnt.imu_runs); }
  scn_end();
}
/* 9.3.2: блокувальний виклик у Bus */
static void scn_block_bus(uint32_t ms)
{
  scn_begin(); g_cfg.bus_block_ms = ms; wait_ms(2000); g_cfg.bus_block_ms = 0U; scn_end();
  printf("QP9 bus_block_ms=%lu imu_missed=%lu\r\n", (unsigned long)ms, (unsigned long)g_cnt.imu_missed);
  print_stat(&st[ST_BUSWAIT]); print_stat(&st[ST_LATE]);
}

static void scn_fatal(void)
{
#if SCN_FATAL == 1
  printf("FATAL1 stack overflow: Hog зі стеком 192 слова, локальний масив 256 слів\r\n");
  g_cfg.hog_step_us = STACK_TEST; QACTIVE_POST(AO_Hog, &e_hog_start, (void *)0);
#elif SCN_FATAL == 2
  printf("FATAL2 queue: QACTIVE_POST_FROM_ISR без запасу, Console len=8, споживач 5 мс\r\n");
  g_cfg.console_work_us = 5000U; flood = 2U;
#elif SCN_FATAL == 4
  printf("FATAL4 довгий RTC-крок Controller 30 мс > період IMU 25 мс: черга Controller (8) переповниться\r\n");
  scn_long_rtc(30000U);
#elif SCN_FATAL == 3
  printf("FATAL3 pool: пул вичерпано, Sensor викликає Q_NEW\r\n");
  { StampEvt *e; for (;;) { e = Q_NEW_X(StampEvt, 0U, ALARM_B_SIG); if (e == (StampEvt *)0) { break; } } }
#endif
}

static void scenarios(void)
{
  printf("SCENARIOS start\r\n");
  scn_inversion_mutex();
  scn_inversion_bus();
  scn_starvation();
  scn_long_rtc(0U);
  scn_long_rtc(20000U);
  scn_timeout(8U, 0U, "chunked");
  scn_timeout(512U, 0U, "single_step");
  scn_timeout(8U, 20U, "blocking_poll");
  scn_block_bus(0U);
  scn_block_bus(5U);
  scn_queue();
  scn_pool();
  scn_sensor_fail();
  scn_bus_fail();
  printf("SCENARIOS done\r\n");
}

static StaticTask_t bench_tcb; static StackType_t bench_stk[512];
static void bench_task(void *a)
{
  (void)a;
  printf("FW %s tick_hz=%u qp=%s\r\n", FW_GIT, (unsigned)configTICK_RATE_HZ, QP_VERSION_STR);
  printf("AUTO: S1 6 c, S2 і S3 по 12 c; далі сценарії п. 9\r\n");
#if SCN_FATAL != 0
  /* аварійні варіанти: одразу відповідний збій (решта прогону вже показана у штатній збірці) */
  scn_fatal();
#else
  bench_run(1U, 6U);
  bench_run(2U, 12U);
  bench_run(3U, 12U);
#ifndef SKIP_SCENARIOS
  scenarios();
#endif
#endif
  printf("ALL DONE\r\n");
  for (;;) { wait_ms(1000); }
}

void BSP_init(void)
{
  GPIO_InitTypeDef g = {0};
  g.Pin = GPIO_PIN_14 | GPIO_PIN_15; g.Mode = GPIO_MODE_OUTPUT_PP; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &g);
  HAL_NVIC_SetPriority(USART1_IRQn, 6, 0); HAL_NVIC_EnableIRQ(USART1_IRQn);
  (void)HAL_UART_Receive_IT(&huart1, &rx_b, 1U);
  stats_reset();
  (void)xTaskCreateStatic(bench_task, "bench", 512, NULL, 2, bench_stk, &bench_tcb);
}
