#!/usr/bin/env bash
# Завантажує драйвери STM32F1 (HAL + CMSIS) у firmware/Drivers за зафіксованими комітами.
# Те саме, що робить CubeMX при генерації проєкту, але відтворювано й без CubeMX.
# Потрібні: git, bash.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/firmware/Drivers"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

HAL_URL=https://github.com/STMicroelectronics/stm32f1xx_hal_driver.git
HAL_REV=a56ee24aeeff053494f33c4e8fc9598cf569f0d0     # HAL v1.1.10
DEV_URL=https://github.com/STMicroelectronics/cmsis_device_f1.git
DEV_REV=c8e9a4a4f16b6d2cb2a2083cbe5161025280fb22
CORE_URL=https://github.com/STMicroelectronics/cmsis_core.git
CORE_REV=1f0cb46299afcb71934d25ce1763915d407c2a5b

fetch() { # url rev dir
  git init -q "$3"
  git -C "$3" fetch -q --depth 1 "$1" "$2"
  git -C "$3" checkout -q FETCH_HEAD
}

if [ -f "$DEST/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c" ] && [ "${1:-}" != "--force" ]; then
  echo "Drivers уже є ($DEST). Для повторного завантаження: $0 --force"
  exit 0
fi

fetch "$HAL_URL"  "$HAL_REV"  "$TMP/hal"
fetch "$DEV_URL"  "$DEV_REV"  "$TMP/dev"
fetch "$CORE_URL" "$CORE_REV" "$TMP/core"

rm -rf "$DEST"
mkdir -p "$DEST/STM32F1xx_HAL_Driver" "$DEST/CMSIS/Include" "$DEST/CMSIS/Device/ST/STM32F1xx/Include"

cp -r "$TMP/hal/Inc" "$TMP/hal/Src" "$TMP/hal/LICENSE.md" "$DEST/STM32F1xx_HAL_Driver/"
cp "$TMP/dev/Include/stm32f1xx.h" "$TMP/dev/Include/stm32f103xb.h" \
   "$TMP/dev/Include/system_stm32f1xx.h" "$DEST/CMSIS/Device/ST/STM32F1xx/"Include/
cp "$TMP/dev/License.md" "$DEST/CMSIS/Device/ST/STM32F1xx/LICENSE.md"
cp "$TMP/core/CMSIS/Core/Include/"{cmsis_compiler.h,cmsis_gcc.h,cmsis_version.h,core_cm3.h} "$DEST/CMSIS/Include/"
cp -r "$TMP/core/CMSIS/Core/Include/m-profile" "$DEST/CMSIS/Include/"
cp "$TMP/core/LICENSE.md" "$DEST/CMSIS/LICENSE.md"
# шаблони та Legacy не потрібні
rm -rf "$DEST/STM32F1xx_HAL_Driver/Src/Legacy" "$DEST"/STM32F1xx_HAL_Driver/Inc/*_template.h "$DEST"/STM32F1xx_HAL_Driver/Src/*_template.c

echo "Drivers завантажено у $DEST"
