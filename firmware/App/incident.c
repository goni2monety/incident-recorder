#include "incident.h"

#define ONE_G_MG 1000UL

void incident_init(incident_t *s, uint32_t threshold_mg)
{
  s->armed = 0U;
  s->threshold_mg = threshold_mg;
  s->events = 0U;
}

uint8_t incident_toggle_arm(incident_t *s)
{
  s->armed ^= 1U;
  return s->armed;
}

incident_event_t incident_update(incident_t *s, uint32_t accel_mag_mg)
{
  uint32_t dev = (accel_mag_mg > ONE_G_MG) ? (accel_mag_mg - ONE_G_MG) : (ONE_G_MG - accel_mag_mg);

  if (s->armed != 0U && dev >= s->threshold_mg)
  {
    s->events++;
    return INC_IMPACT;
  }
  return INC_NONE;
}
