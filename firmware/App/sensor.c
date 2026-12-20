/* Sensor: періодичний опит IMU (25 мс), барометра (окремий таймер, 1 с) і освітленості (100 мс).
 * Шина I2C — лише через Bus; АЦП належить цьому AO. */
#include "app.h"

Q_DEFINE_THIS_MODULE("sensor")

#define IMU_PERIOD_MS   25U
#define BARO_MS         1000U     /* окрема часова подія, не залежить від циклу IMU */
#define LIGHT_EVERY     4U        /* 4 * 25 мс = 100 мс */
#define FAULT_AFTER     3U        /* підряд невдалих опитів до переходу в fault */
#define RECOVER_MS      50U       /* період спроб відновлення (до 100 мс за вимогою) */

typedef struct {
  QActive super;
  QTimeEvt tick, baro, recover;
  uint8_t pending;            /* який запит до Bus очікує відповіді */
  uint8_t errs;
  uint32_t n;
  uint32_t due_us;            /* розклад для виміру запізнення (як у ЛР3/ЛР4) */
  uint32_t t_start, t_req, t_req_baro;
} Sensor;

static Sensor Sensor_inst;
QActive * const AO_Sensor = &Sensor_inst.super;

static QState Sensor_initial(Sensor * const me, void const * const par);
static QState Sensor_active(Sensor * const me, QEvt const * const e);
static QState Sensor_idle(Sensor * const me, QEvt const * const e);
static QState Sensor_wait(Sensor * const me, QEvt const * const e);
static QState Sensor_fault(Sensor * const me, QEvt const * const e);

void Sensor_ctor(void)
{
  Sensor * const me = &Sensor_inst;
  QActive_ctor(&me->super, Q_STATE_CAST(&Sensor_initial));
  QTimeEvt_ctorX(&me->tick, &me->super, SENSOR_TICK_SIG, 0U);
  QTimeEvt_ctorX(&me->baro, &me->super, SENSOR_BARO_SIG, 0U);
  QTimeEvt_ctorX(&me->recover, &me->super, SENSOR_RECOVER_SIG, 0U);
}

static void request(Sensor * const me, uint8_t kind)
{
  BusReqEvt * const r = Q_NEW(BusReqEvt, BUS_REQ_SIG);
  r->client = &me->super; r->kind = kind;
  if (kind == BUSK_BARO) { me->t_req_baro = BSP_us(); }
  else { me->pending = kind; me->t_req = BSP_us(); }
  g_cnt.bus_reqs++;
  QACTIVE_POST(AO_Bus, &r->super, &me->super);
}

static QState Sensor_initial(Sensor * const me, void const * const par)
{
  Q_UNUSED_PAR(par);
  me->errs = 0U; me->n = 0U;
  return Q_TRAN(&Sensor_active);
}

/* спільний суперстан: власник часової події опитування */
static QState Sensor_active(Sensor * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      me->due_us = BSP_us() + IMU_PERIOD_MS * 1000U;
      QTimeEvt_armX(&me->tick, BSP_MS(IMU_PERIOD_MS), BSP_MS(IMU_PERIOD_MS));
      QTimeEvt_armX(&me->baro, BSP_MS(BARO_MS), BSP_MS(BARO_MS));
      status = Q_HANDLED(); break;
    case Q_EXIT_SIG:
      (void)QTimeEvt_disarm(&me->tick);
      (void)QTimeEvt_disarm(&me->baro);
      status = Q_HANDLED(); break;
    case SENSOR_BARO_SIG:      /* барометр опитується незалежно від IMU */
      request(me, BUSK_BARO);
      status = Q_HANDLED(); break;
    case BUS_DONE_SIG:         /* відповідь на запит барометра (помилки не рахуються до fault) */
      BSP_stat(ST_BARO, BSP_us() - me->t_req_baro);
      status = Q_HANDLED(); break;
    case Q_INIT_SIG: status = Q_TRAN(&Sensor_idle); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Sensor_idle(Sensor * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case SENSOR_TICK_SIG:
    {
      uint32_t now = BSP_us(), late;
      int32_t d = (int32_t)(now - me->due_us);
      late = (d > 0) ? (uint32_t)d : 0U;      /* тік може прийти на кілька мкс раніше за розрахунковий момент */
      me->due_us += IMU_PERIOD_MS * 1000U;
      BSP_stat(ST_LATE, late);
      if (late > IMU_PERIOD_MS * 1000U) { g_cnt.imu_missed += late / (IMU_PERIOD_MS * 1000U); me->due_us = now + IMU_PERIOD_MS * 1000U; }
      me->n++; me->t_start = now;
      request(me, BUSK_IMU);
      status = Q_TRAN(&Sensor_wait); break;
    }
    default: status = Q_SUPER(&Sensor_active); break;
  }
  return status;
}

static QState Sensor_wait(Sensor * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case SENSOR_TICK_SIG:      /* попередній обмін ще не завершено: відлік пропущено */
      g_cnt.imu_missed++; me->due_us += IMU_PERIOD_MS * 1000U;
      status = Q_HANDLED(); break;
    case BUS_DONE_SIG:
    {
      BusDoneEvt const * const d = Q_EVT_CAST(BusDoneEvt);
      uint32_t now = BSP_us();
      if (d->kind == BUSK_BARO) { status = Q_SUPER(&Sensor_active); break; }
      BSP_stat(ST_BUSWAIT, now - me->t_req);
      if (d->status != 0U)
      {
        me->errs++;
        if (me->errs >= FAULT_AFTER) { status = Q_TRAN(&Sensor_fault); }
        else { status = Q_TRAN(&Sensor_idle); }
        break;
      }
      me->errs = 0U;
      if (d->kind == BUSK_IMU)
      {
        SampleEvt * const s = Q_NEW(SampleEvt, SAMPLE_READY_SIG);
        s->mag = d->mag; s->gx = d->gx; s->gy = d->gy; s->gz = d->gz;
        QACTIVE_POST(AO_Controller, &s->super, &me->super);
        g_cnt.imu_runs++;
        BSP_stat(ST_IMU, now - me->t_start);
        if ((me->n % LIGHT_EVERY) == 0U)
        {
          uint32_t t0 = BSP_us();
          (void)BSP_adc_light();
          BSP_stat(ST_LIGHT, BSP_us() - t0); g_cnt.light_runs++;
        }
        status = Q_TRAN(&Sensor_idle);
      }
      else { status = Q_TRAN(&Sensor_idle); }
      break;
    }
    default: status = Q_SUPER(&Sensor_active); break;
  }
  return status;
}

static QState Sensor_fault(Sensor * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      g_cnt.sensor_faults++; g_cnt.t_fault_us = BSP_us();
      QTimeEvt_armX(&me->recover, BSP_MS(RECOVER_MS), BSP_MS(RECOVER_MS));
      status = Q_HANDLED(); break;
    case Q_EXIT_SIG:
      (void)QTimeEvt_disarm(&me->recover);
      status = Q_HANDLED(); break;
    case SENSOR_RECOVER_SIG:
      if (me->pending != BUSK_PROBE) { request(me, BUSK_PROBE); }
      status = Q_HANDLED(); break;
    case BUS_DONE_SIG:
      if (Q_EVT_CAST(BusDoneEvt)->kind != BUSK_PROBE) { status = Q_HANDLED(); break; }
      me->pending = 0U;
      if (Q_EVT_CAST(BusDoneEvt)->status == 0U)
      {
        me->errs = 0U; g_cnt.sensor_recovered++; g_cnt.t_recover_us = BSP_us();
        status = Q_TRAN(&Sensor_active);
      }
      else { status = Q_HANDLED(); }
      break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
