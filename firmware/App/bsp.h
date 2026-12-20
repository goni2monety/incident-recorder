/* BSP: єдине місце, де застосунок стикається з HAL, FreeRTOS і вимірювальним кодом. */
#ifndef BSP_H
#define BSP_H

#include <stdint.h>

#ifndef RTOS_TICK_HZ
#define RTOS_TICK_HZ 1000
#endif
#define BSP_TICKS_PER_SEC ((uint32_t)RTOS_TICK_HZ)
/* мс -> тіки (вгору, щоб при 200 Гц 1 мс давало 1 тік = 5 мс) */
#define BSP_MS(ms) ((((uint32_t)(ms)) * BSP_TICKS_PER_SEC + 999U) / 1000U)

/* ідентифікатори вимірюваних величин (ті самі, що в ЛР3/ЛР4, плюс нові для QP) */
enum { ST_IMU, ST_BARO, ST_LIGHT, ST_CLI, ST_LONG, ST_LATE, ST_EVT, ST_ALARM, ST_BUSWAIT, ST_ABORT, ST_N };

/* налаштування, які змінюють лише BSP/сценарії; AO їх тільки читають */
typedef struct {
  volatile uint32_t log_period_ms;     /* період запису в журнал */
  volatile uint32_t op_timeout_ms;     /* таймаут довгої операції */
  volatile uint16_t log_chunk;         /* байтів SD-блоку за один RTC-крок Logger */
  volatile uint32_t ctrl_work_us;      /* додаткова робота в SAMPLE_READY (сценарій 3) */
  volatile uint32_t bus_block_ms;      /* блокувальне очікування в Bus (сценарій 2) */
  volatile uint32_t logger_block_ms;   /* блокувальне очікування в Logger (сценарій 2) */
  volatile uint32_t console_work_us;   /* повільний споживач у Console (сценарій 4) */
  volatile uint32_t hog_step_us;
  volatile uint8_t  imu_fail, bus_fail;
} AppCfg;

typedef struct {
  volatile uint32_t imu_runs, light_runs, imu_missed, aborts, long_runs, late_done, evt_lost, evt_ignored;
  volatile uint32_t sensor_faults, sensor_recovered, bus_faults, bus_err_replies, bus_reqs, bus_dones;
  volatile uint32_t rx_dropped, rx_posted, rx_consumed, ctrl_incidents;
  volatile uint32_t t_inject_us, t_fault_us, t_recover_us, t_busfault_us;
  volatile uint32_t hog_steps;
} AppCnt;

extern AppCfg g_cfg;
extern AppCnt g_cnt;

uint32_t BSP_us(void);
void BSP_busy_us(uint32_t us);
void BSP_block_ms(uint32_t ms);              /* ЛИШЕ для сценарію 9.3.2: показує порушення моделі AO */
void BSP_stat(unsigned id, uint32_t us);     /* додає відлік, якщо йде вимірювання */
void BSP_evt_ack(uint32_t t_isr_us);         /* подію B прийнято: знімає проб, рахує затримку */
int  BSP_adc_light(void);
void BSP_sd_begin(void);
void BSP_sd_data(uint16_t pos, uint16_t n);
void BSP_sd_end(void);
void BSP_uart_puts(const char *s);
void BSP_init(void);                         /* викликається до QF_init */
void BSP_post_cmd(unsigned sig);             /* BSP шле команду Controller (для bench) */
void BSP_hog_prio(unsigned fr_prio);

#endif /* BSP_H */
