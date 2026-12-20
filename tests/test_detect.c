#include <stdio.h>
#include "detect.h"
#include "perfstat.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void)
{
  int32_t up[3] = {0, 0, 1000}, side[3] = {1000, 0, 0}, tilt30[3] = {500, 0, 866}, tilt70[3] = {940, 0, 342};
  vib_t v; corridor_t c; perf_stat_t s; uint32_t rms = 0, i;
  CHECK(det_impact(3000, 3000) && !det_impact(2999, 3000));
  CHECK(det_rotation(13120, 0, 0, 300) && !det_rotation(3280, 0, 0, 300));
  CHECK(!det_tilt_over_60(up, up) && !det_tilt_over_60(up, tilt30) && det_tilt_over_60(up, tilt70) && det_tilt_over_60(up, side));
  vib_init(&v, 4);
  for (i = 0; i < 3; i++) CHECK(!vib_add(&v, 1000, &rms));
  CHECK(vib_add(&v, 1000, &rms) && rms == 0);
  CHECK(!vib_add(&v, 500, &rms) && !vib_add(&v, 1500, &rms) && !vib_add(&v, 500, &rms) && vib_add(&v, 1500, &rms) && rms == 500);
  corridor_init(&c, 20, 80, 60000);
  CHECK(!corridor_update(&c, 50, 1000) && !corridor_update(&c, 120, 59000) && corridor_update(&c, 120, 1000) && !corridor_update(&c, 120, 1000));
  CHECK(!corridor_update(&c, 50, 1000) && !corridor_update(&c, 120, 59000));
  CHECK(det_light_jump(300, 100, 3) && !det_light_jump(299, 100, 3) && !det_light_jump(5, 0, 3));
  perf_stat_init(&s, "x"); perf_add(&s, 50); perf_add(&s, 700); perf_add(&s, 600000);
  CHECK(s.count == 3 && s.min == 50 && s.max == 600000 && perf_avg(&s) == 200250 && s.hist[0] == 1 && s.hist[2] == 1 && s.hist[7] == 1);
  printf("tests: %u checks, %u failed\n", (unsigned)checks, (unsigned)fails);
  return fails != 0;
}
