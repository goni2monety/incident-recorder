# Incident Recorder — лабораторні з «Системного програмування»

Лабораторні роботи з дисципліни «Системне програмування вбудованих систем» (КПІ ім. Ігоря Сікорського, ФІОТ, ІО-34).

**Проєкт:** Incident Recorder (Cargo + Site) — «чорна скринька» для вантажів і складських приміщень, див. **[PRD](docs/PRD.md)**.

**Платформа:** STM32F103C8T6 (Blue Pill) у симуляторі Wokwi — форма B за методичкою.

## Лабораторна робота №1 — середовище розробки і bring-up

Результат — основа для наступних робіт: збірка прошивки в Docker (`arm-none-eabi-gcc`), HAL-проєкт у структурі STM32CubeMX, схема Wokwi з датчиками, тестова прошивка (UART, сканер I²C, MPU-6050, BMP180, microSD по SPI, АЦП, кнопка).

**[Звіт](docs/report.md)** · **[Компоненти й розводка](docs/hardware-components.md)** · **[Скриншоти](docs/screenshots/README.md)** · **[CubeMX](docs/cubemx-setup.md)**

## Структура репозиторію

| Шлях | Призначення |
|---|---|
| `docker/Dockerfile` | Образ `ubuntu:22.04` з `gcc-arm-none-eabi`, newlib і srecord |
| `Makefile` | Кореневий Makefile: збірка в контейнері, запуск симуляції, UART-монітор |
| `firmware/` | Проєкт для STM32F103C8 (`Core/`, `Drivers/`, `firmware/Makefile`, лінкер-скрипт, `startup_stm32f103xb.s`) |
| `wokwi.toml`, `diagram.json` | Конфігурація і схема симулятора Wokwi |
| `test/lab1.test.yaml` | Сценарій автоматизації Wokwi (CI) |
| `docs/` | PRD, звіт, опис компонентів, скриншоти, VCD-захоплення |

## Збірка і запуск

Образ збирається один раз:

```bash
docker build -t stm32-build docker/
```

| Команда | Дія |
|---|---|
| `make build` | Збирає `firmware/build/firmware.{elf,hex,bin}` у контейнері |
| `make local` | Те саме без Docker (потрібен `arm-none-eabi-gcc` у PATH) |
| `make clean` | Очищає артефакти збірки |
| `make size` | Розмір секцій (`arm-none-eabi-size`) |
| `make flash` | Збирає і нагадує, як перезапустити симуляцію (у Wokwi «прошивання» — це перезапуск з новим ELF) |
| `make monitor` | UART-монітор симульованої плати (`wokwi-cli --interactive`) |
| `make sim-test` | Сценарій `test/lab1.test.yaml` (потрібен `WOKWI_CLI_TOKEN`) |

Запуск у VS Code: встановити розширення **Wokwi for VS Code**, відкрити корінь репозиторію, `F1 → Wokwi: Start Simulator`. Serial Monitor показує вивід `printf`. Змінні `IMAGE` і `DOCKER_USER` можна перевизначити; на Windows запускайте `make` з WSL або Git Bash.

## Конфігурація периферії

| Периферія | Піни | Параметри |
|---|---|---|
| USART1 | PA9 (TX), PA10 (RX) | 115200, 8N1; `printf` через `_write()` |
| I2C1 | PB6 (SCL), PB7 (SDA) | 100 кГц, 7-бітна адресація; MPU-6050 (0x68), BMP180 (0x77) |
| SPI1 | PA5 (SCK), PA6 (MISO), PA7 (MOSI), PA4 (CS) | Master, 8 біт, режим 0, ≈ 281 кГц (microSD) |
| ADC1 | PA0 (IN0) | одиночне перетворення, 55,5 циклу, фоторезистор |
| GPIO | PB12 (кнопка), PB13 (LED), PC13 (LED плати) | кнопка з підтяжкою, активна низьким рівнем |

Тактування: HSE 8 МГц → PLL ×9 → SYSCLK = HCLK = 72 МГц; PCLK1 = 36 МГц; PCLK2 = 72 МГц; тактування АЦП = PCLK2 / 6 = 12 МГц.

## Лабораторна робота №5 — QP/C

Продукт перенесено на активні об'єкти QP/C 8.1.7 (порт поверх FreeRTOS): шість об'єктів (Capture, Bus, Sensor, Controller, Console, Logger) спілкуються лише подіями, спільні ресурси мають єдиного власника, мʼютексів і `vTaskDelay` у застосунку немає.

**[Звіт](docs/lab5-report.md)** · **[Дизайн QP](docs/qp-design.md)** · **[Діаграми станів](docs/statecharts/README.md)** · **[Порівняння трьох підходів](docs/comparison.md)** · **[Метрики](docs/metrics/lab5-bench-uart.txt)** · **[Записи аналізатора](docs/captures/README.md)**

### Ліцензія QP/C

Каталог `firmware/Middlewares/qpc/` — QP/C 8.1.7 від Quantum Leaps, ліцензія **GPLv3** (текст — `firmware/Middlewares/qpc/LICENSE.txt`; для закритих продуктів існує комерційна ліцензія). Проєкт навчальний і відкритий, тож код фреймворку залишається в репозиторії під GPLv3; власний код проєкту (`firmware/App/`) поширюється на тих самих умовах, коли збирається разом із QP/C.

Збірка: `make local` (1000 Гц), `make local RTOS_TICK_HZ=200`, аварійні збірки — `make local SCN_FATAL=1|2|3|4`.

## Автор

Мартиненко Іван Романович, ІО-34.

## Драйвери HAL/CMSIS

Каталог `firmware/Drivers/` не зберігається в Git (≈7 МБ сторонніх файлів ST). Його завантажує `make drivers`
(скрипт `scripts/fetch-drivers.sh`, зафіксовані коміти `stm32f1xx_hal_driver` v1.1.10, `cmsis_device_f1`, `cmsis_core`);
цей крок виконується автоматично перед `make build` і `make local`. Потрібен лише `git`.

## Звіти

| ЛР | Тема | Звіт | PDF | Гілка / тег |
|---|---|---|---|---|
| 1 | Середовище розробки, bring-up | [docs/report.md](docs/report.md) | [lab1-report.pdf](docs/lab1-report.pdf) | `lab1` |
| 2 | Периферія, аналіз шин, архітектура, тести | [docs/lab2-report.md](docs/lab2-report.md) | [lab2-report.pdf](docs/lab2-report.pdf) | `lab2` |
| 3 | Суперцикл і вимірювання | [docs/lab3-report.md](docs/lab3-report.md) | [lab3-report.pdf](docs/lab3-report.pdf) | `lab3` |
| 4 | FreeRTOS і порівняння | [docs/lab4-report.md](docs/lab4-report.md) | [lab4-report.pdf](docs/lab4-report.pdf) | `lab4` |
| 5 | QP/C (активні об'єкти) і порівняння трьох підходів | [docs/lab5-report.md](docs/lab5-report.md) | [lab5-report.pdf](docs/lab5-report.pdf) | `lab5` |
