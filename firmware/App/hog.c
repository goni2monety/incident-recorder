/* Hog: тестовий AO для сценаріїв (інверсія пріоритетів, голодування). У продукті не бере участі. */
#include "app.h"

Q_DEFINE_THIS_MODULE("hog")

typedef struct { QActive super; } Hog;

static Hog Hog_inst;
QActive * const AO_Hog = &Hog_inst.super;

static QState Hog_initial(Hog * const me, void const * const par);
static QState Hog_idle(Hog * const me, QEvt const * const e);
static QState Hog_run(Hog * const me, QEvt const * const e);

static QEvt const evt_step = QEVT_INITIALIZER(HOG_STEP_SIG);

void Hog_ctor(void) { QActive_ctor(&Hog_inst.super, Q_STATE_CAST(&Hog_initial)); }

static QState Hog_initial(Hog * const me, void const * const par)
{
  Q_UNUSED_PAR(me); Q_UNUSED_PAR(par);
  return Q_TRAN(&Hog_idle);
}

static QState Hog_idle(Hog * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case HOG_START_SIG:
      QACTIVE_POST(&me->super, &evt_step, &me->super);
      status = Q_TRAN(&Hog_run); break;
    case HOG_STEP_SIG: status = Q_HANDLED(); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Hog_run(Hog * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case HOG_STEP_SIG:
      BSP_busy_us(g_cfg.hog_step_us); g_cnt.hog_steps++;
      QACTIVE_POST(&me->super, &evt_step, &me->super);   /* безперервно шле собі подію */
      status = Q_HANDLED(); break;
    case HOG_STOP_SIG: status = Q_TRAN(&Hog_idle); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
