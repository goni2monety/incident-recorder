/* Статистика вимірювань (ЛР3): min/avg/max + гістограма. Чистий C, без HAL. */
#ifndef APP_PERFSTAT_H
#define APP_PERFSTAT_H

#include <stdint.h>

#define PERF_BINS 8U

typedef struct {
  const char *name;
  uint32_t count, min, max;
  uint64_t sum;
  uint32_t hist[PERF_BINS];   /* межі див. perf_bin_limit_us */
} perf_stat_t;

void perf_stat_init(perf_stat_t *s, const char *name);
void perf_add(perf_stat_t *s, uint32_t us);
uint32_t perf_avg(const perf_stat_t *s);
uint32_t perf_bin_limit_us(uint32_t bin);       /* верхня межа кошика; останній — "більше" */
uint32_t perf_bin_of(uint32_t us);

#endif
