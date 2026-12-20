#include "detect.h"

uint32_t det_isqrt64(uint64_t v)
{
  uint64_t r = 0U, bit = 1ULL << 62;
  while (bit > v)
  {
    bit >>= 2;
  }
  while (bit != 0U)
  {
    if (v >= r + bit)
    {
      v -= r + bit;
      r = (r >> 1) + bit;
    }
    else
    {
      r >>= 1;
    }
    bit >>= 2;
  }
  return (uint32_t)r;
}

int det_impact(uint32_t mag_mg, uint32_t thr_mg)
{
  return mag_mg >= thr_mg;
}

int det_rotation(int16_t gx, int16_t gy, int16_t gz, uint32_t thr_dps)
{
  int64_t s = (int64_t)gx * gx + (int64_t)gy * gy + (int64_t)gz * gz;
  uint64_t lim = (uint64_t)thr_dps * 328U / 10U;      /* ±1000 °/с: 32,8 LSB/(°/с) */
  return (uint64_t)s > lim * lim;
}

int det_tilt_over_60(const int32_t ref[3], const int32_t cur[3])
{
  int64_t dot = (int64_t)ref[0] * cur[0] + (int64_t)ref[1] * cur[1] + (int64_t)ref[2] * cur[2];
  int64_t r2 = (int64_t)ref[0] * ref[0] + (int64_t)ref[1] * ref[1] + (int64_t)ref[2] * ref[2];
  int64_t c2 = (int64_t)cur[0] * cur[0] + (int64_t)cur[1] * cur[1] + (int64_t)cur[2] * cur[2];
  if (r2 == 0 || c2 == 0)
  {
    return 0;
  }
  if (dot <= 0)
  {
    return 1;                                   /* кут >= 90° */
  }
  /* cos < 1/2  <=>  4*dot^2 < r2*c2 */
  return (4 * dot * dot) < (r2 * c2);
}

void vib_init(vib_t *v, uint32_t window)
{
  v->n = 0U;
  v->win = window;
  v->sum = 0;
  v->sumsq = 0;
}

int vib_add(vib_t *v, uint32_t mag_mg, uint32_t *rms_mg)
{
  v->sum += (int64_t)mag_mg;
  v->sumsq += (int64_t)mag_mg * (int64_t)mag_mg;
  v->n++;
  if (v->n < v->win)
  {
    return 0;
  }
  {
    int64_t mean = v->sum / (int64_t)v->n;
    int64_t var = v->sumsq / (int64_t)v->n - mean * mean;
    *rms_mg = det_isqrt64((uint64_t)(var < 0 ? 0 : var));
  }
  v->n = 0U;
  v->sum = 0;
  v->sumsq = 0;
  return 1;
}

void corridor_init(corridor_t *c, int32_t lo_x10, int32_t hi_x10, uint32_t hold_ms)
{
  c->lo_x10 = lo_x10;
  c->hi_x10 = hi_x10;
  c->hold_ms = hold_ms;
  c->out_ms = 0U;
  c->fired = 0U;
}

int corridor_update(corridor_t *c, int32_t t_x10, uint32_t dt_ms)
{
  if (t_x10 >= c->lo_x10 && t_x10 <= c->hi_x10)
  {
    c->out_ms = 0U;
    c->fired = 0U;
    return 0;
  }
  c->out_ms += dt_ms;
  if (c->out_ms >= c->hold_ms && c->fired == 0U)
  {
    c->fired = 1U;
    return 1;
  }
  return 0;
}

int det_light_jump(uint32_t now, uint32_t ref, uint32_t k)
{
  return ref != 0U && now >= ref * k;
}
