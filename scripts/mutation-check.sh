#!/usr/bin/env bash
# Проста мутаційна перевірка: умисно ламаємо код і переконуємось, що хостові тести це помічають.
set -u
cd "$(dirname "$0")/.."
run() {  # файл  sed-вираз  опис
  cp "$1" "$1.orig"
  sed -i "$2" "$1"
  if cmp -s "$1" "$1.orig"; then echo "МУТАНТ НЕ ЗАСТОСОВАНО: $3"; mv "$1.orig" "$1"; return 2; fi
  if make -s test >/dev/null 2>&1; then echo "ВИЖИВ  (тести не помітили): $3"; res=1; else echo "ВБИТО  (тести впали):      $3"; res=0; fi
  mv "$1.orig" "$1"
  return $res
}
surv=0
run firmware/App/incident.c       's/dev >= s->threshold_mg/dev > s->threshold_mg/'       "поріг: >= замінено на >"        || surv=$((surv+1))
run firmware/Devices/mpu6050.c    's/MPU6050_LSB_PER_G;/MPU6050_LSB_PER_G * 2;/'          "масштаб акселерометра x2"       || surv=$((surv+1))
run firmware/Devices/bmp180.c     's/return (b5 + 8) >> 4;/return (b5 + 7) >> 4;/'        "округлення температури"         || surv=$((surv+1))
run firmware/Devices/bmp180.c     's/w\[i\] == 0xFFFFU/w[i] == 0xFFFEU/'                  "перевірка калібровки 0xFFFF"    || surv=$((surv+1))
run firmware/Devices/mpu6050.c    's/return (id == MPU6050_WHO_AM_I_VAL)/return (id != 0)/' "перевірка WHO_AM_I послаблена" || surv=$((surv+1))
echo "вижило мутантів: $surv"
exit $surv
