/* Capture: приймає імпульс події B від ISR; працює, лише коли Controller взведений. */
#include "app.h"

Q_DEFINE_THIS_MODULE("capture")

typedef struct { QActive super; } Capture;

static Capture Capture_inst;
QActive * const AO_Capture = &Capture_inst.super;

static QState Capture_initial(Capture * const me, void const * const par);
static QState Capture_disabled(Capture * const me, QEvt const * const e);
static QState Capture_enabled(Capture * const me, QEvt const * const e);

void Capture_ctor(void) { QActive_ctor(&Capture_inst.super, Q_STATE_CAST(&Capture_initial)); }

static QState Capture_initial(Capture * const me, void const * const par)
{
  Q_UNUSED_PAR(me); Q_UNUSED_PAR(par);
  return Q_TRAN(&Capture_disabled);
}

static QState Capture_disabled(Capture * const me, QEvt const * const e)
{
  QState status;
  Q_UNUSED_PAR(me);
  switch (e->sig)
  {
    case CAP_ENABLE_SIG: status = Q_TRAN(&Capture_enabled); break;
    case EVT_B_SIG:      /* подію отримано, але вхід не взведено: подія відкидається тут */
      BSP_evt_ack(Q_EVT_CAST(StampEvt)->t); g_cnt.evt_ignored++;
      status = Q_HANDLED(); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Capture_enabled(Capture * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case CAP_DISABLE_SIG: status = Q_TRAN(&Capture_disabled); break;
    case EVT_B_SIG:
    {
      StampEvt * const a = Q_NEW(StampEvt, ALARM_B_SIG);
      a->t = Q_EVT_CAST(StampEvt)->t;
      BSP_evt_ack(a->t);                       /* затримка ISR -> обробник Capture */
      QACTIVE_POST(AO_Controller, &a->super, &me->super);
      status = Q_HANDLED(); break;
    }
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
