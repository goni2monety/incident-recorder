/* Logger: єдиний власник SD-карти. Запис блоку 512 Б виконується кроками (RTC):
 * кожен крок — LOG_STEP, який Logger надсилає собі; між кроками обробляються інші події. */
#include "app.h"

Q_DEFINE_THIS_MODULE("logger")

typedef struct {
  QActive super;
  uint16_t pos;
  uint32_t t0;
} Logger;

static Logger Logger_inst;
QActive * const AO_Logger = &Logger_inst.super;

static QState Logger_initial(Logger * const me, void const * const par);
static QState Logger_idle(Logger * const me, QEvt const * const e);
static QState Logger_writing(Logger * const me, QEvt const * const e);

static QEvt const evt_step = QEVT_INITIALIZER(LOG_STEP_SIG);

void Logger_ctor(void) { QActive_ctor(&Logger_inst.super, Q_STATE_CAST(&Logger_initial)); }

static QState Logger_initial(Logger * const me, void const * const par)
{
  Q_UNUSED_PAR(me); Q_UNUSED_PAR(par);
  return Q_TRAN(&Logger_idle);
}

static void done(Logger * const me, uint8_t aborted)
{
  LogDoneEvt * const d = Q_NEW(LogDoneEvt, LOG_DONE_SIG);
  Q_UNUSED_PAR(me);
  d->aborted = aborted;
  QACTIVE_POST(AO_Controller, &d->super, &me->super);
}

static QState Logger_idle(Logger * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case LOG_REQ_SIG:
      me->pos = 0U; me->t0 = BSP_us();
      BSP_sd_begin();
      QACTIVE_POST(&me->super, &evt_step, &me->super);
      status = Q_TRAN(&Logger_writing); break;
    case LOG_ABORT_SIG: status = Q_HANDLED(); break;    /* нічого переривати */
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Logger_writing(Logger * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case LOG_STEP_SIG:
    {
      uint16_t n = (uint16_t)(512U - me->pos);
      if (n > g_cfg.log_chunk) { n = g_cfg.log_chunk; }
      BSP_sd_data(me->pos, n); me->pos = (uint16_t)(me->pos + n);
      if (g_cfg.logger_block_ms != 0U) { BSP_block_ms(g_cfg.logger_block_ms); }   /* сценарій 9.3.2 */
      if (me->pos >= 512U)
      {
        BSP_sd_end(); BSP_stat(ST_LONG, BSP_us() - me->t0);
        done(me, 0U);
        status = Q_TRAN(&Logger_idle);
      }
      else
      {
        QACTIVE_POST(&me->super, &evt_step, &me->super);
        status = Q_HANDLED();
      }
      break;
    }
    case LOG_ABORT_SIG:
      BSP_sd_end(); BSP_stat(ST_ABORT, BSP_us() - Q_EVT_CAST(StampEvt)->t);
      done(me, 1U);
      status = Q_TRAN(&Logger_idle); break;
    case LOG_REQ_SIG: status = Q_HANDLED(); break;      /* уже пишемо */
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
