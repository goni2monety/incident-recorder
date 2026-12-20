/* Controller: логіка продукту. Ієрархічний автомат:
 *   disarmed | armed { watch | incident }
 * Взведення вмикає Capture, періодично і за детекцією ставить задачу запису Logger. */
#include "app.h"
#include "detect.h"

Q_DEFINE_THIS_MODULE("controller")

typedef struct {
  QActive super;
  QTimeEvt logtick, optimeout;
  uint8_t log_pending;
} Controller;

static Controller Ctrl_inst;
QActive * const AO_Controller = &Ctrl_inst.super;

static QState Ctrl_initial(Controller * const me, void const * const par);
static QState Ctrl_disarmed(Controller * const me, QEvt const * const e);
static QState Ctrl_armed(Controller * const me, QEvt const * const e);
static QState Ctrl_watch(Controller * const me, QEvt const * const e);
static QState Ctrl_incident(Controller * const me, QEvt const * const e);

static QEvt const evt_cap_enable = QEVT_INITIALIZER(CAP_ENABLE_SIG);
static QEvt const evt_cap_disable = QEVT_INITIALIZER(CAP_DISABLE_SIG);
static QEvt const evt_log_req = QEVT_INITIALIZER(LOG_REQ_SIG);

void Controller_ctor(void)
{
  Controller * const me = &Ctrl_inst;
  QActive_ctor(&me->super, Q_STATE_CAST(&Ctrl_initial));
  QTimeEvt_ctorX(&me->logtick, &me->super, LOG_TICK_SIG, 0U);
  QTimeEvt_ctorX(&me->optimeout, &me->super, OP_TIMEOUT_SIG, 0U);
}

static QState Ctrl_initial(Controller * const me, void const * const par)
{
  Q_UNUSED_PAR(me); Q_UNUSED_PAR(par);
  return Q_TRAN(&Ctrl_disarmed);
}

static QState Ctrl_disarmed(Controller * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      QACTIVE_POST(AO_Capture, &evt_cap_disable, &me->super);
      status = Q_HANDLED(); break;
    case CMD_ARM_SIG:
      BSP_uart_puts("ARMED\r\n");
      status = Q_TRAN(&Ctrl_armed); break;
    case CMD_DISARM_SIG:
      BSP_uart_puts("DISARMED\r\n");
      status = Q_HANDLED(); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Ctrl_armed(Controller * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      QACTIVE_POST(AO_Capture, &evt_cap_enable, &me->super);
      QTimeEvt_armX(&me->logtick, BSP_MS(1000U), BSP_MS(g_cfg.log_period_ms));   /* перший запис через 1 с, як у ЛР4 */
      me->log_pending = 0U;
      status = Q_HANDLED(); break;
    case Q_EXIT_SIG:
      (void)QTimeEvt_disarm(&me->logtick); (void)QTimeEvt_disarm(&me->optimeout);
      status = Q_HANDLED(); break;
    case Q_INIT_SIG: status = Q_TRAN(&Ctrl_watch); break;
    case CMD_DISARM_SIG:
      BSP_uart_puts("DISARMED\r\n");
      status = Q_TRAN(&Ctrl_disarmed); break;
    case CMD_ARM_SIG: status = Q_HANDLED(); break;
    case ALARM_B_SIG:   /* реакція на подію B: від ISR до цього обробника */
      BSP_stat(ST_ALARM, BSP_us() - Q_EVT_CAST(StampEvt)->t);
      status = Q_HANDLED(); break;
    case LOG_DONE_SIG:  /* запізніле завершення (після таймауту) — відкидається тут, не приймається за нову операцію */
      g_cnt.late_done++;
      status = Q_HANDLED(); break;
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Ctrl_watch(Controller * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case SAMPLE_READY_SIG:
    {
      SampleEvt const * const s = Q_EVT_CAST(SampleEvt);
      if (g_cfg.ctrl_work_us != 0U) { BSP_busy_us(g_cfg.ctrl_work_us); }   /* сценарій 9.3.3 */
      if (det_impact(s->mag, 3000U) || det_rotation(s->gx, s->gy, s->gz, 300U)) { status = Q_TRAN(&Ctrl_incident); }
      else { status = Q_HANDLED(); }
      break;
    }
    case LOG_TICK_SIG: status = Q_TRAN(&Ctrl_incident); break;
    default: status = Q_SUPER(&Ctrl_armed); break;
  }
  return status;
}

static QState Ctrl_incident(Controller * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case Q_ENTRY_SIG:
      g_cnt.ctrl_incidents++; me->log_pending = 0U;
      QACTIVE_POST(AO_Logger, &evt_log_req, &me->super);
      QTimeEvt_armX(&me->optimeout, BSP_MS(g_cfg.op_timeout_ms), 0U);
      status = Q_HANDLED(); break;
    case Q_EXIT_SIG:
      (void)QTimeEvt_disarm(&me->optimeout);
      status = Q_HANDLED(); break;
    case LOG_TICK_SIG:       /* запис ще триває: запам'ятати, що наступний період уже настав */
      me->log_pending = 1U;
      status = Q_HANDLED(); break;
    case LOG_DONE_SIG:
      g_cnt.long_runs++;
      status = (me->log_pending != 0U) ? Q_TRAN(&Ctrl_incident) : Q_TRAN(&Ctrl_watch); break;
    case OP_TIMEOUT_SIG:
    {
      StampEvt * const a = Q_NEW(StampEvt, LOG_ABORT_SIG);
      a->t = BSP_us(); g_cnt.aborts++;
      QACTIVE_POST(AO_Logger, &a->super, &me->super);
      status = Q_TRAN(&Ctrl_watch); break;
    }
    case SAMPLE_READY_SIG: status = Q_HANDLED(); break;   /* під час інциденту відліки не аналізуються */
    default: status = Q_SUPER(&Ctrl_armed); break;
  }
  return status;
}
