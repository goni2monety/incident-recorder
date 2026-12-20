# Архітектура прошивки (ЛР2)

## Шари

```
firmware/
├── Core/       згенерований CubeMX код (main, init периферії, IRQ); власний код — лише в USER CODE
├── Drivers/    CMSIS + HAL від ST (завантажується scripts/fetch-drivers.sh за зафіксованими комітами)
├── Platform/   адаптація до плати: i2c_bus_t поверх HAL (bus_i2c_hal.c) — єдине місце, де драйвери торкаються HAL;
│               також код, привʼязаний до плати і планувальника (rtos.c, bsp.c, bus.c — Bus AO володіє шиною)
├── Devices/    драйвери MPU6050 і BMP180; залежать лише від bus.h
└── App/        прикладна логіка (incident.c): охорона і виявлення удару; не знає про HAL і про датчики
tests/          хостові тести (gcc), fake-шина
```

![Component diagram](lab_2/img/component-diagram.png)

## Правила залежностей

| Шар | Може включати | Не може |
|---|---|---|
| App | стандартну бібліотеку | HAL, CMSIS, `main.h`, Platform, Devices |
| Devices | `bus.h`, стандартну бібліотеку | HAL, CMSIS, `main.h`, Platform, App |
| Platform | HAL, `bus.h`, `main.h` | App |
| Core (main) | усе | — |

Правила перевіряє `scripts/check-deps.sh` (`make check-deps`; входить у `make test` і в CI): скрипт шукає заборонені `#include` у `App/` і `Devices/` і завершується з ненульовим кодом при порушенні.

## Доступ драйвера до шини

Драйвер отримує `i2c_bus_t` — структуру з вказівником на функцію `xfer(ctx, addr, tx, ntx, rx, nrx)` і `delay_ms`. На платі її заповнює `platform_i2c1_bus()` (HAL), у тесті — fake-шина, яка записує транзакції й віддає заготовлені байти. Тому той самий код драйвера виконується і на МК, і на хості.

## CubeMX і повторна генерація

`firmware.ioc` лежить у `firmware/`. Власний код розміщено поза `Core/` (Platform, Devices, App) і у блоках `USER CODE` у `main.c`, тому повторна генерація їх не знищує.

## Збірка і попередження

`make build` (Docker) збирає з `-Wall`; власні об'єкти (`main`, `bus_i2c_hal`, `mpu6050`, `bmp180`, `incident`) — додатково з `-Wextra`. Вендорський HAL збирається без `-Wextra`. Хостові тести збираються з `-Wall -Wextra -Werror`.

## Тести

`make test` — перевірка залежностей + хостові тести (без плати). `make coverage` — покриття gcov. `scripts/mutation-check.sh` — мутаційна перевірка: 5 умисно зламаних варіантів коду, тести мають упасти на кожному.

Що свідомо не покрито: `Platform/bus_i2c_hal.c` і `Core/` (потребують HAL і периферії — перевіряються у Wokwi), драйвер microSD (у ЛР2 залишається в `main.c` як діагностика; винесення — ЛР3).
