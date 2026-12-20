/* Детектори подій з PRD (ЛР3). Чисті функції без HAL: тестуються на хості. */
#ifndef APP_DETECT_H
#define APP_DETECT_H

#include <stdint.h>

/* FR-01: |a| >= поріг (мг) */
int det_impact(uint32_t mag_mg, uint32_t thr_mg);

/* FR-03: кутова швидкість |g| > поріг (°/с); вхід — сирі відліки гіроскопа, 32,8 LSB/(°/с) (діапазон ±1000 °/с) */
int det_rotation(int16_t gx, int16_t gy, int16_t gz, uint32_t thr_dps);

/* FR-02: кут між опорним і поточним вектором > 60° (cos < 0,5), вхід у мг */
int det_tilt_over_60(const int32_t ref[3], const int32_t cur[3]);

/* FR-06: СКВ модуля прискорення за вікно */
typedef struct { uint32_t n, win; int64_t sum, sumsq; } vib_t;
void vib_init(vib_t *v, uint32_t window);
/* додає відлік; коли вікно заповнено — повертає 1 і в *rms_mg кладе СКВ, скидаючи вікно */
int vib_add(vib_t *v, uint32_t mag_mg, uint32_t *rms_mg);

/* FR-05: температура (0,1 °C) поза коридором довше за hold_ms */
typedef struct { int32_t lo_x10, hi_x10; uint32_t hold_ms, out_ms; uint8_t fired; } corridor_t;
void corridor_init(corridor_t *c, int32_t lo_x10, int32_t hi_x10, uint32_t hold_ms);
int corridor_update(corridor_t *c, int32_t t_x10, uint32_t dt_ms);   /* 1 — одноразово, коли час вичерпано */

/* FR-07 (частина «світло»): поточна освітленість >= K * опорної */
int det_light_jump(uint32_t now, uint32_t ref, uint32_t k);

uint32_t det_isqrt64(uint64_t v);

#endif
