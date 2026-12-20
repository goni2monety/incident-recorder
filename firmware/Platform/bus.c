/* Bus: єдиний власник шини I2C. Клієнти шлють BUS_REQ, відповідь — BUS_DONE. */
#include "app.h"
#include "bus.h"
#include "bus_i2c_hal.h"
#include "mpu6050.h"
#include "bmp180.h"

Q_DEFINE_THIS_MODULE("bus")

#define BUS_ERR_LIMIT 3U           /* стільки збоїв шини підряд -> fault */
#define BUS_RECOVER_MS 100U

typedef struct {
  QActive super;
  QTimeEvt recover;
  i2c_bus_t i2c;
  uint8_t errs;
} Bus;

static Bus Bus_inst;
QActive * const AO_Bus = &Bus_inst.super;

static QState Bus_initial(Bus * const me, void const * const par);
static QState Bus_ready(Bus * const me, QEvt const * const e);
static QState Bus_fault(Bus * const me, QEvt const * const e);

void Bus_ctor(void)
{
  Bus * const me = &Bus_inst;
  QActive_ctor(&me->super, Q_STATE_CAST(&Bus_initial));
  QTimeEvt_ctorX(&me->recover, &me->super, BUS_RECOVER_SIG, 0U);
}

/* виконує одну транзакцію; повертає код драйвера (0 — успіх) */
static int bus_job(Bus * const me, uint8_t kind, BusDoneEvt * const d)
{
  mpu6050_raw_t ac, g;
  int rc;
  int32_t ut;
  if (g_cfg.bus_fail != 0U) { return BUS_ERR_TIMEOUT; }     /* імітація збою лінії */
  if (g_cfg.imu_fail != 0U && kind != BUSK_BARO) { return BUS_ERR_NACK; }   /* сенсор A відключено */
  switch (kind)
  {
    case BUSK_IMU:
      rc = mpu6050_read_accel(&me->i2c, MPU6050_ADDR, &ac);
      if (rc != BUS_OK) { return rc; }
      rc = mpu6050_read_gyro(&me->i2c, MPU6050_ADDR, &g);
      if (rc != BUS_OK) { return rc; }
      d->mag = mpu6050_magnitude_mg(&ac); d->gx = g.x; d->gy = g.y; d->gz = g.z;
      return BUS_OK;
    case BUSK_BARO:
      return bmp180_read_ut(&me->i2c, BMP180_ADDR, &ut);
    default:   /* BUSK_PROBE: перевірка присутності сенсора A */
      return mpu6050_read_accel(&me->i2c, MPU6050_ADDR, &ac);
  }
}

static QState Bus_initial(Bus * const me, void const * const par)
{
  uint8_t cfg[2] = {0x1BU, 0x10U};     /* діапазон гіроскопа ±1000 °/с, як у ЛР3/ЛР4 */
  Q_UNUSED_PAR(par);
  me->i2c = platform_i2c1_bus();
  (void)me->i2c.xfer(me->i2c.ctx, MPU6050_ADDR, cfg, 2U, NULL, 0U);
  return Q_TRAN(&Bus_ready);
}

static void bus_reply(Bus * const me, BusReqEvt const * const rq, BusDoneEvt * const d, int rc)
{
  Q_UNUSED_PAR(me);
  d->kind = rq->kind;
  d->status = (uint8_t)((rc == BUS_OK) ? 0U : ((rc == BUS_ERR_NACK) ? 1U : 2U));   /* 0 ok, 1 NACK, 2 шина */
  g_cnt.bus_dones++;
  QACTIVE_POST(rq->client, &d->super, &me->super);
}

static QState Bus_ready(Bus * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case BUS_REQ_SIG:
    {
      BusReqEvt const * const rq = Q_EVT_CAST(BusReqEvt);
      BusDoneEvt * const d = Q_NEW(BusDoneEvt, BUS_DONE_SIG);
      int rc;
      d->gx = d->gy = d->gz = 0; d->mag = 0U;
      if (g_cfg.bus_block_ms != 0U) { BSP_block_ms(g_cfg.bus_block_ms); }   /* сценарій 9.3.2 */
      rc = bus_job(me, rq->kind, d);
      bus_reply(me, rq, d, rc);
      if (rc == BUS_ERR_TIMEOUT || rc == BUS_ERR_OTHER) { me->errs++; } else { me->errs = 0U; }
      status = (me->errs >= BUS_ERR_LIMIT) ? Q_TRAN(&Bus_fault) : Q_HANDLED();
      break;
    }
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Bus_fault(Bus * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      g_cnt.bus_faults++; g_cnt.t_busfault_us = BSP_us();
      QTimeEvt_armX(&me->recover, BSP_MS(BUS_RECOVER_MS), 0U);
      status = Q_HANDLED(); break;
    case BUS_REQ_SIG:    /* клієнт не повинен зависати: одразу відповідь із помилкою */
    {
      BusReqEvt const * const rq = Q_EVT_CAST(BusReqEvt);
      BusDoneEvt * const d = Q_NEW(BusDoneEvt, BUS_DONE_SIG);
      d->gx = d->gy = d->gz = 0; d->mag = 0U;
      g_cnt.bus_err_replies++;
      bus_reply(me, rq, d, BUS_ERR_OTHER);
      status = Q_HANDLED(); break;
    }
    case BUS_RECOVER_SIG:
      me->errs = 0U;
      status = Q_TRAN(&Bus_ready); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
