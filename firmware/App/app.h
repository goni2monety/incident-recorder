/* Події, типи подій і активні об'єкти Incident Recorder (ЛР5, QP/C поверх FreeRTOS). */
#ifndef APP_H
#define APP_H

#include "qpc.h"
#include "bsp.h"

enum AppSignals {
  SENSOR_TICK_SIG = Q_USER_SIG,   /* часова подія Sensor, період 25 мс */
  SENSOR_BARO_SIG,                /* часова подія Sensor, барометр 1 с */
  SENSOR_RECOVER_SIG,             /* часова подія Sensor у fault */
  BUS_RECOVER_SIG,                /* часова подія Bus у fault */
  LOG_TICK_SIG,                   /* часова подія Controller: період запису */
  OP_TIMEOUT_SIG,                 /* часова подія Controller: таймаут довгої операції */
  BUS_REQ_SIG, BUS_DONE_SIG,      /* Sensor <-> Bus */
  SAMPLE_READY_SIG,               /* Sensor -> Controller */
  EVT_B_SIG,                      /* ISR -> Capture */
  ALARM_B_SIG,                    /* Capture -> Controller */
  CAP_ENABLE_SIG, CAP_DISABLE_SIG,/* Controller -> Capture */
  CHAR_SIG,                       /* ISR -> Console */
  CMD_ARM_SIG, CMD_DISARM_SIG,    /* Console -> Controller */
  LOG_REQ_SIG, LOG_ABORT_SIG,     /* Controller -> Logger */
  LOG_DONE_SIG,                   /* Logger -> Controller */
  LOG_STEP_SIG,                   /* Logger -> Logger (наступний RTC-крок) */
  HOG_START_SIG, HOG_STOP_SIG, HOG_STEP_SIG,   /* тестовий AO */
  MAX_SIG
};

enum { BUSK_IMU = 1, BUSK_BARO, BUSK_PROBE };

typedef struct { QEvt super; QActive *client; uint8_t kind; } BusReqEvt;
typedef struct { QEvt super; uint8_t kind, status; int16_t gx, gy, gz; uint32_t mag; } BusDoneEvt;
typedef struct { QEvt super; uint32_t mag; int16_t gx, gy, gz; } SampleEvt;
typedef struct { QEvt super; uint32_t t; } StampEvt;       /* EVT_B, ALARM_B, LOG_ABORT */
typedef struct { QEvt super; char ch; } CharEvt;
typedef struct { QEvt super; uint8_t aborted; } LogDoneEvt;

#define APP_EVT_MAX_SIZE sizeof(BusDoneEvt)
#define APP_POOL_BLOCKS 24U      /* блоків у єдиному пулі подій */

extern QActive * const AO_Bus;
extern QActive * const AO_Capture;
extern QActive * const AO_Sensor;
extern QActive * const AO_Controller;
extern QActive * const AO_Console;
extern QActive * const AO_Logger;
extern QActive * const AO_Hog;

void Bus_ctor(void);
void Capture_ctor(void);
void Sensor_ctor(void);
void Controller_ctor(void);
void Console_ctor(void);
void Logger_ctor(void);
void Hog_ctor(void);

#endif /* APP_H */
