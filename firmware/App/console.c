/* Console: власник UART (приймання рядків команд, відповіді). Символи надходять з ISR як події CHAR. */
#include "app.h"
#include <string.h>

Q_DEFINE_THIS_MODULE("console")

typedef struct {
  QActive super;
  char line[32];
  uint8_t n;
  uint32_t t0;
} Console;

static Console Console_inst;
QActive * const AO_Console = &Console_inst.super;

static QState Console_initial(Console * const me, void const * const par);
static QState Console_idle(Console * const me, QEvt const * const e);
static QState Console_line(Console * const me, QEvt const * const e);

static QEvt const evt_arm = QEVT_INITIALIZER(CMD_ARM_SIG);
static QEvt const evt_disarm = QEVT_INITIALIZER(CMD_DISARM_SIG);

void Console_ctor(void) { QActive_ctor(&Console_inst.super, Q_STATE_CAST(&Console_initial)); }

static QState Console_initial(Console * const me, void const * const par)
{
  Q_UNUSED_PAR(par); me->n = 0U;
  return Q_TRAN(&Console_idle);
}

static void execute(Console * const me)
{
  me->line[me->n] = '\0';
  if (strcmp(me->line, "arm") == 0)         { QACTIVE_POST(AO_Controller, &evt_arm, &me->super); }
  else if (strcmp(me->line, "disarm") == 0) { QACTIVE_POST(AO_Controller, &evt_disarm, &me->super); }
  else if (me->n != 0U)                     { BSP_uart_puts("?\r\n"); }
  me->n = 0U;
  BSP_stat(ST_CLI, BSP_us() - me->t0);
}

static QState Console_idle(Console * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case CHAR_SIG:
    {
      char c = Q_EVT_CAST(CharEvt)->ch;
      g_cnt.rx_consumed++;
      if (g_cfg.console_work_us != 0U) { BSP_busy_us(g_cfg.console_work_us); }   /* повільний споживач (сценарій 4) */
      if (c == '\r' || c == '\n') { status = Q_HANDLED(); }
      else { me->t0 = BSP_us(); me->line[0] = c; me->n = 1U; status = Q_TRAN(&Console_line); }
      break;
    }
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}

static QState Console_line(Console * const me, QEvt const * const e)
{
  QState status;
  switch (e->sig)
  {
    case CHAR_SIG:
    {
      char c = Q_EVT_CAST(CharEvt)->ch;
      g_cnt.rx_consumed++;
      if (g_cfg.console_work_us != 0U) { BSP_busy_us(g_cfg.console_work_us); }
      if (c == '\r' || c == '\n') { execute(me); status = Q_TRAN(&Console_idle); }
      else { if (me->n < sizeof(me->line) - 1U) { me->line[me->n++] = c; } status = Q_HANDLED(); }
      break;
    }
    default: status = Q_SUPER(&QHsm_top); break;
  }
  return status;
}
