/* Створення активних об'єктів, пулів подій і запуск QF. Статична памʼять: черги, стеки, пул. */
#include "app.h"

Q_DEFINE_THIS_MODULE("app_main")

#define STK(name, words) static StackType_t name##_stk[words]
static QEvtPtr bus_q[4], cap_q[4], sen_q[8], ctl_q[8], con_q[8], log_q[4], hog_q[4];
STK(bus, 320); STK(cap, 128); STK(sen, 256); STK(ctl, 256); STK(con, 192); STK(log, 192); STK(hog, 192);

static union { uint32_t align; uint8_t b[APP_POOL_BLOCKS * ((APP_EVT_MAX_SIZE + 3U) & ~3U)]; } pool_sto;

#define START(ao, name, prio, q, stk) do { \
  QActive_setAttr((ao), TASK_NAME_ATTR, (name)); \
  QActive_start((ao), (QPrioSpec)(prio), (q), Q_DIM(q), (stk), sizeof(stk), (void *)0); } while (0)

int app_run(void)
{
  BSP_init();
  QF_init();
  QF_poolInit(pool_sto.b, sizeof(pool_sto.b), APP_EVT_MAX_SIZE);

  Bus_ctor(); Capture_ctor(); Sensor_ctor(); Controller_ctor(); Console_ctor(); Logger_ctor(); Hog_ctor();

  /* Controller стартує останнім: його початковий перехід уже шле події в Capture */
  START(AO_Logger,     "logger", 1U, log_q, log_stk);
  START(AO_Console,    "console", 2U, con_q, con_stk);
  START(AO_Capture,    "capture", 6U, cap_q, cap_stk);
  START(AO_Bus,        "bus", 5U, bus_q, bus_stk);
  START(AO_Sensor,     "sensor", 4U, sen_q, sen_stk);
  START(AO_Hog,        "hog", QF_prioSpec(7U, 3U), hog_q, hog_stk);   /* FreeRTOS-пріоритет 3 задає сценарій */
  START(AO_Controller, "control", 3U, ctl_q, ctl_stk);

  return QF_run();
}
