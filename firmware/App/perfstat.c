#include "perfstat.h"

static const uint32_t limits[PERF_BINS - 1U] = {100U, 500U, 1000U, 5000U, 20000U, 100000U, 500000U};

void perf_stat_init(perf_stat_t *s, const char *name)
{
  uint32_t i;
  s->name = name;
  s->count = 0U;
  s->min = 0U;
  s->max = 0U;
  s->sum = 0U;
  for (i = 0U; i < PERF_BINS; i++)
  {
    s->hist[i] = 0U;
  }
}

uint32_t perf_bin_of(uint32_t us)
{
  uint32_t i;
  for (i = 0U; i < PERF_BINS - 1U; i++)
  {
    if (us < limits[i])
    {
      return i;
    }
  }
  return PERF_BINS - 1U;
}

uint32_t perf_bin_limit_us(uint32_t bin)
{
  return (bin < PERF_BINS - 1U) ? limits[bin] : 0xFFFFFFFFU;
}

void perf_add(perf_stat_t *s, uint32_t us)
{
  if (s->count == 0U || us < s->min)
  {
    s->min = us;
  }
  if (us > s->max)
  {
    s->max = us;
  }
  s->sum += us;
  s->count++;
  s->hist[perf_bin_of(us)]++;
}

uint32_t perf_avg(const perf_stat_t *s)
{
  return (s->count == 0U) ? 0U : (uint32_t)(s->sum / s->count);
}
