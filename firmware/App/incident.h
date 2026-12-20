/* Прикладна логіка Incident Recorder: постановка на охорону і виявлення удару.
 * Не знає про HAL і про конкретні датчики — отримує готові фізичні величини. */
#ifndef APP_INCIDENT_H
#define APP_INCIDENT_H

#include <stdint.h>

typedef enum { INC_NONE = 0, INC_IMPACT = 1 } incident_event_t;

typedef struct
{
  uint8_t armed;
  uint32_t threshold_mg;   /* відхилення |a| від 1 g, яке вважається ударом */
  uint32_t events;
} incident_t;

void incident_init(incident_t *s, uint32_t threshold_mg);
uint8_t incident_toggle_arm(incident_t *s);
incident_event_t incident_update(incident_t *s, uint32_t accel_mag_mg);

#endif
