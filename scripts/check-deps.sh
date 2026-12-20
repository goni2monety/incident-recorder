#!/usr/bin/env bash
# Перевірка правил залежностей шарів (див. docs/architecture.md):
#   App, Devices  -> не включають HAL/CMSIS/main.h/Platform
#   App           -> не включає Devices
# Код з порушенням змушує скрипт завершитись з ненульовим кодом.
set -u
cd "$(dirname "$0")/../firmware"
fail=0
check() {  # шар  регулярка  пояснення
  local hits
  hits=$(grep -rnE "^[[:space:]]*#[[:space:]]*include[[:space:]]*[<\"]($2)" "$1" --include='*.c' --include='*.h' || true)
  if [ -n "$hits" ]; then
    echo "ПОРУШЕННЯ ($1): $3"; echo "$hits"; fail=1
  fi
}
check App     'stm32f1xx|main\.h|core_cm3|cmsis|Platform|bus_i2c_hal|mpu6050|bmp180|bus\.h' "прикладний шар не залежить ні від HAL, ні від драйверів, ні від плати"
check Devices 'stm32f1xx|main\.h|core_cm3|cmsis|Platform|bus_i2c_hal|incident'                "драйвери залежать лише від bus.h"
[ "$fail" -eq 0 ] && echo "check-deps: OK (App і Devices не залежать від HAL/Platform)"
exit "$fail"
