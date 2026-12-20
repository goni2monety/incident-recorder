# Звіт до лабораторної роботи №1. Налаштування середовища розробки та bring-up STM32-платформи

Виконав: Мартиненко Іван Романович, група ІО-34. Викладач: Гордієнко Н. Ю.

## Тема і мета

Тема: налаштування середовища розробки та bring-up STM32-платформи.

Мета: отримати повний робочий цикл розробки прошивки для мікроконтролера STM32 — від ізольованого тулчейну в Docker до першої відповіді «пристрою» по UART — і перевірити, що інтерфейси UART, I²C, SPI та АЦП справді працюють, а не лише проходять ініціалізацію. Наприкінці роботи я мав: зібрати прошивку командою `make build`, запустити її у Wokwi, згенерувати в STM32CubeMX скелет проєкту, переконатися логічним аналізатором, що лінії I²C і SPI не «мертві», визначити тему проєкту й написати PRD.

Форма виконання: форма B — симулятор Wokwi (без фізичного обладнання), робота індивідуальна.

## Опис проєкту

Репозиторій містить Docker-образ з тулчейном `arm-none-eabi`, кореневий Makefile (`build`, `local`, `clean`, `size`, `flash`, `monitor`, `sim-test`), HAL-проєкт для STM32F103C8T6 у структурі STM32CubeMX, схему Wokwi (`diagram.json`, `wokwi.toml`) та тестову прошивку.

Тема проєкту — «Мультирежимний реєстратор інцидентів» (Incident Recorder: Cargo + Site, проєкт 4 з каталогу методички). Це «чорна скринька» на одній апаратній платформі з двома режимами. *Cargo* (мобільний) фіксує удари, перекидання, різке обертання, зміну висоти та вихід температури за коридор. *Site* (стаціонарний) фіксує вібрацію, відкриття дверей і ввімкнення світла. Режим обирається через CLI, події та знімок стану датчиків зберігаються на microSD. У цій роботі зроблено лише підготовку платформи; повний PRD — у `docs/PRD.md`.

Чому Blue Pill, а не Nucleo-F411RE. Методичка згадує Nucleo-F411RE/F446RE, але для форми B потрібен симулятор. За документацією Wokwi, з STM32 він підтримує лише STM32C031 (Nucleo-C031C6), STM32L031 (Nucleo-L031K6) та STM32F103C8 (Blue Pill). Із них Blue Pill найближчий до F4: ядро Cortex-M3 на 72 МГц, 64 КБ flash, 20 КБ RAM, USART, I²C і SPI симулюються. Подробиці — у проблемі №1.

| Компонент | Інтерфейс | Що перевіряється в цій лабораторній |
| --- | --- | --- |
| Blue Pill (STM32F103C8T6) | USART1, I2C1, SPI1, ADC1, GPIO | прошивка запускається, `printf` іде в UART |
| MPU-6050 (акселерометр + гіроскоп) | I²C, 0x68 | відповідь на адресі; `WHO_AM_I` = 0x68; один відлік прискорення |
| BMP180 (тиск + температура) | I²C, 0x77 | відповідь на адресі; `Chip-id` = 0x55 |
| microSD-картка | SPI | `CMD0` → R1 = 0x01; `CMD8` → R7 = `00 00 01 AA` |
| Модуль фоторезистора | АЦП (PA0) | одне перетворення на старті й на кожному «тіку» |
| Кнопка ARM + LED EVENT | GPIO | постановка/зняття з охорони, індикація |
| Логічний аналізатор Wokwi | 8 каналів | захоплення SCL, SDA, SCK, MISO, MOSI, CS, UART TX, кнопки |

Склад компонентів вибрано з обмежень Wokwi (немає камери, SPI-флешу W25Q64 і LSM303D/L3GD20) і описано в `docs/hardware-components.md`.

Репозиторій: https://github.com/goni2monety/incident-recorder (гілка lab1, Pull Request №1)

## Мета лабораторної: як я її розумів

На старті я розумів завдання як «зібрати прошивку й побачити `hello` в UART». Під час роботи мета уточнилася: основне — відтворюваний конвеєр (одна команда збирає в контейнері однаковий бінарник на будь-якому ноутбуку), розуміння того, які піни за що відповідають, і доказ незалежним вимірюванням (логічним аналізатором), що шини живі. Окремо важливим виявилося питання, що саме замінює обладнання, якого немає в симуляторі, — це визначило склад датчиків у PRD.

## Виконання роботи

Журнал виконання (час — за `git log` гілки `lab1`, 20.12.2026):

| Час | Що зроблено | Коміт |
|---|---|---|
| 03:24 | `.gitignore`, Docker-образ, кореневий Makefile, скрипт завантаження HAL/CMSIS | [5ef5cd3](https://github.com/goni2monety/incident-recorder/commit/5ef5cd3), [40407d6](https://github.com/goni2monety/incident-recorder/commit/40407d6) |
| 03:24 | Проєкт STM32F103C8 у структурі CubeMX, тестова прошивка bring-up | [4b80b89](https://github.com/goni2monety/incident-recorder/commit/4b80b89) |
| 03:24 | Схема Wokwi, `wokwi.toml`, автотест | [0956742](https://github.com/goni2monety/incident-recorder/commit/0956742) |
| 03:24 | PRD, опис компонентів, інструкція CubeMX, README | [3cf5c07](https://github.com/goni2monety/incident-recorder/commit/3cf5c07) |
| 04:03 | Діагностика I²C і SPI у Wokwi (проблеми 6, 7) | [b68ef09](https://github.com/goni2monety/incident-recorder/commit/b68ef09) |
| 04:07 | Програмний SPI як запасний шлях для microSD | [a089486](https://github.com/goni2monety/incident-recorder/commit/a089486) |
| 05:41 | Знімки PulseView (рис. 6–8), полегшений VCD | [ce84b0e](https://github.com/goni2monety/incident-recorder/commit/ce84b0e) |
| 05:46 | Знімки схеми Wokwi, UART, кнопки (рис. 3–5) | [95abd0b](https://github.com/goni2monety/incident-recorder/commit/95abd0b) |
| 06:40 | Знімок `make build` (рис. 9) | [23296c7](https://github.com/goni2monety/incident-recorder/commit/23296c7) |
| 06:44 | `firmware.ioc`, знімки Pinout і Clock Configuration (рис. 1–2) | [77d49c0](https://github.com/goni2monety/incident-recorder/commit/77d49c0) |

Перші чотири коміти зроблено одним пакетом після локальної підготовки, тому вони мають однаковий час.

### 1. Середовище збірки

Dockerfile (`docker/Dockerfile`) базується на `ubuntu:22.04` і встановлює `make`, `gcc-arm-none-eabi`, `binutils-arm-none-eabi`, `libnewlib-arm-none-eabi`, `libstdc++-arm-none-eabi-newlib`, `python3`, `git`, `ca-certificates`, `srecord`; робочий каталог контейнера — `/workspace`. Образ збирається один раз: `docker build -t stm32-build docker/`.

Кореневий Makefile запускає збірку командою `docker run --rm -v "$(CURDIR)":/workspace -w /workspace --user $(id -u):$(id -g) stm32-build make -C firmware all`. Прапорець `--user` потрібен, щоб артефакти не належали root. Ціль `local` збирає те саме без Docker. У Wokwi немає програматора, тому «прошивання» (`make flash`) — це збірка і перезапуск симуляції з новим ELF; `make monitor` відкриває UART симульованої плати.

`firmware/Makefile` має типову структуру CubeMX: `-mcpu=cortex-m3 -mthumb`, `-DSTM32F103xB -DUSE_HAL_DRIVER`, `-specs=nano.specs`, лінкер-скрипт `STM32F103C8Tx_FLASH.ld` (64 КБ flash, 20 КБ RAM), результати — `build/firmware.elf`, `.hex`, `.bin`.

Команда `make build` у контейнері: результат на рис. 9. Збірку тією самою прошивкою перевірено нативним `arm-none-eabi-gcc 13.2.1`: без помилок і без попереджень (`-Wall`), `text` = 21 476 байт, `data` = 104, `bss` = 2 192 (тобто ≈ 33 % flash і ≈ 11 % RAM, не рахуючи резерву під heap і стек).

![](screenshots/09-make-build.png)

Рисунок 9 — завершення make build у Docker-контейнері: розміри секцій (text 21912, data 112, bss 1880 байт) і створені firmware.hex та firmware.bin.

### 2. Скелет проєкту в STM32CubeMX

У CubeMX для `STM32F103C8Tx` налаштовано (кроки — у `docs/cubemx-setup.md`):

- USART1 (Asynchronous): PA9 — TX, PA10 — RX; 115200 бод, 8N1;
- I2C1: PB6 — SCL, PB7 — SDA; 100 кГц, 7-бітна адресація;
- SPI1 (Full-Duplex Master): PA5 — SCK, PA6 — MISO, PA7 — MOSI; передільник 256 (≈ 281 кГц — SD-картка при ініціалізації вимагає 100…400 кГц); NSS програмний, лінія CS — GPIO PA4, початково High;
- ADC1\_IN0: PA0, одиночне перетворення, 55,5 циклу вибірки;
- GPIO: PC13 — LED плати, PB12 — кнопка з підтяжкою, PB13 — LED події;
- тактування (рис. 2): HSE 8 МГц → PLL ×9 → SYSCLK = HCLK = 72 МГц; APB1 = 36 МГц (дільник /2), APB2 = 72 МГц; тактування АЦП = PCLK2 / 6 = 12 МГц (межа — 14 МГц).

Toolchain у Project Manager — Makefile; файл `firmware.ioc` збережено в Git, як вимагає методичка.

![](screenshots/01-cubemx-pinout.png)

Рисунок 1 — STM32CubeMX, Pinout view: USART1 (PA9/PA10), I²C1 (PB6/PB7), SPI1 (PA5/PA6/PA7), ADC1\_IN0 (PA0), HSE (PD0/PD1), SWD (PA13/PA14) та GPIO PC13, PA4, PB12, PB13.

![](screenshots/02-cubemx-clock.png)

Рисунок 2 — STM32CubeMX, Clock Configuration: HSE 8 МГц → PLL ×9 → SYSCLK = HCLK = 72 МГц, PCLK1 = 36 МГц, PCLK2 = 72 МГц, ADC = 12 МГц (дільник /6).

### 3. Схема Wokwi

У `diagram.json` на Blue Pill підключено: MPU-6050 і BMP180 на спільну шину I²C (PB6/PB7), microSD на SPI1 (PA5/PA6/PA7, CS — PA4), модуль фоторезистора на PA0, кнопку на PB12 (другий контакт — на GND), світлодіод PB13 через 220 Ом, а також логічний аналізатор на сигнали SCL, SDA, SCK, MISO, MOSI, CS, UART TX і кнопку. Serial Monitor під'єднано до USART1 (RX монітора — до PA9, TX монітора — до PA10). Запис логічного аналізатора зберігається у `docs/captures/lab1-bringup.vcd` (параметр `vcdFile` у `wokwi.toml`).

![](screenshots/03-wokwi-diagram.png)

Рисунок 3 — схема в редакторі Wokwi: Blue Pill (STM32F103C8), MPU6050 і BMP180 на I²C1, microSD на SPI1, датчик світла на ADC, кнопка ARM, світлодіод EVENT та логічний аналізатор.

### 4. Прошивка bring-up: UART, I²C, SPI, АЦП, кнопка

У `main.c` (у блоках `USER CODE`) реалізовано:

- `_write()` — перенаправлення `printf` у USART1 з таймаутом 1 с (щоб прошивка не зависала, якщо UART нікому слухати); буферизацію stdout вимкнено;
- привітання та частоти шин (`HAL_RCC_Get*Freq`);
- сканування I²C1 для адрес 0x01…0x7F через `HAL_I2C_IsDeviceReady`; читання `WHO_AM_I` (0x75) MPU-6050 з очікуваним значенням 0x68, вихід зі сну (`PWR_MGMT_1` = 0) і один відлік прискорення; читання `Chip-id` (0xD0) BMP180 з очікуваним 0x55;
- перевірку microSD у SPI-режимі: ≥ 74 такти при CS = High, `CMD0` (`40 00 00 00 00 95`) з очікуваною відповіддю R1 = 0x01 та `CMD8` (`48 00 00 01 AA 87`) з очікуваними R1 = 0x01 і R7 = `00 00 01 AA`;
- одне перетворення АЦП1 (канал 0) з перерахунком у мВ (Vref = 3,3 В);
- рядки самоперевірки у форматі `SELFTEST,<пристрій>,<OK|FAIL>` — заготовка FR-11 з PRD;
- головний цикл: кожну секунду `tick N`, перемикання LED плати та значення АЦП; кнопка опитується кожні 10 мс — по спадному фронту стан охорони перемикається, LED на PB13 відображає його, у UART виводиться `ARMED`/`DISARMED`.

При помилці ініціалізації будь-якої периферії `Error_Handler` швидко блимає LED плати, щоб збій було видно навіть без UART.


![](lab_1/img/code-lab1-write.png)

Лістинг 1 — перенаправлення printf у USART1 і формат рядка самоперевірки (`firmware/Core/Src/main.c`)


![](lab_1/img/code-lab1-loop.png)

Лістинг 2 — головний цикл bring-up: опитування кнопки, щосекундний tick, вимір АЦП

Фактичний вивід після запуску у Wokwi (скопійовано з Serial Monitor; повний вивід — на рис. 4):

```
hello from STM32 Blue Pill (F103C8)
Incident Recorder, lab 1: platform bring-up
SYSCLK = 72000000 Hz, HCLK = 72000000 Hz, PCLK1 = 36000000 Hz, PCLK2 = 72000000 Hz
SELFTEST,UART1,OK  (USART1 115200 8N1)
[I2C1] scan 0x01..0x7F (PB6=SCL, PB7=SDA, 100 kHz)
  -> ACK from 0x68
  -> ACK from 0x77
[I2C1] devices found: 2
[I2C1] 0x68 reg 0x75: Mem_Read failed (status=1, error=0x200)
[I2C1] 0x68 reg 0x75: write+read fallback OK (status=0, error=0x0)
[MPU6050] WHO_AM_I = 0x68 (expected 0x68)
SELFTEST,MPU6050,OK  (WHO_AM_I)
[MPU6050] accel raw: x=0 y=0 z=16384  (~1000 mg on Z)
[BMP180] CHIP_ID = 0x55 (expected 0x55)
SELFTEST,BMP180,OK  (CHIP_ID)
[SPI1] SPI peripheral gave no card answer -> trying software SPI on the same pins
[SPI1] software SPI: CMD0 -> R1 = 0x01
SELFTEST,SD_CMD0,OK  (SPI-mode reset)
[SPI1] CMD8 -> R1 = 0x01, R7 = 00 00 01 AA (expected 01 | 00 00 01 AA)
SELFTEST,SD_CMD8,OK  (voltage check)
[ADC1] IN0 (PA0) = 1001 (806 mV)
SELFTEST,ADC_LIGHT,OK  (ADC1 single conversion)
tick 1  | light ADC = 1001 (806 mV) | disarmed
```

![](screenshots/04-wokwi-uart.png)

Рисунок 4 — вивід у Serial Monitor Wokwi після запуску: привітання, самоперевірки SELFTEST (UART1, MPU6050, BMP180, SD\_CMD0, SD\_CMD8, ADC\_LIGHT — усі OK) та періодичні повідомлення tick 1–5.

![](screenshots/05-wokwi-button.png)

Рисунок 5 — вивід після натискання кнопки PB12: стан змінюється з disarmed на armed (t = 7432 мс), далі tick 7 | armed.

Критерій кроку 4 методички — у терміналі видно `tick 1`, `tick 2`, `tick 3`, що оновлюються щосекунди: виконано, лічильник іде далі (у проганянні дійшов до tick 108 і більше).

### 5. Перевірка інтерфейсів логічним аналізатором

Логічний аналізатор Wokwi записує зміни рівнів у файл VCD, який відкрито в PulseView. На каналах SCL/SDA очікується послідовність транзакцій сканера: адреса + біт запису для кожної з адрес 0x01…0x7F, з ACK лише для 0x68 і 0x77 та NACK для всіх інших; на каналах SCK/MOSI/MISO/CS — кадр `CMD0` і відповідь `01`.

![](screenshots/06-pulseview-overview.png)

Рисунок 6 — PulseView, оглядове захоплення (0–700 мс): I²C-сканування шини, пізніше обмін по SPI з microSD. Для PulseView використано полегшену копію запису (перші 700 мс, дискретизація 100 нс); повний файл Wokwi має роздільність 1 нс і в PulseView не відкривається.

![](screenshots/07-pulseview-i2c-zoom.png)

Рисунок 7 — PulseView, I²C-декодер: звернення до MPU6050 (старт, адреса запису 0x68, ACK, байт даних 0x75 — регістр WHO\_AM\_I, ACK).

![](screenshots/08-pulseview-spi-sd.png)

Рисунок 8 — PulseView, SPI-декодер: MOSI 40 00 00 00 00 95 (CMD0), відповідь картки на MISO 01; далі CMD8 (48 00 00 01 AA 87) і відповідь 01 00 00 01 AA.

Застереження. Wokwi симулює ідеальні фронти, без шумів і дребезгу живлення, тому це перевірка логіки протоколу, а не електричних властивостей шини (час наростання фронтів із підтяжкою, ємність ліній, просідання напруги). На реальному залізі це перевіряється логічним аналізатором Saleae разом з осцилографом.

### 6. PRD і відео

PRD винесено в `docs/PRD.md`: загальна ідея, 13 функціональних вимог (FR-01…FR-13), перелік датчиків з альтернативами та план тестування, зокрема що саме Wokwi перевірити не може. Відеозвіт (2–3 хв: представлення — ім'я, курс, група; демонстрація запуску прошивки і логів у Wokwi, запис екрана) — на Google Drive: ________________.

## Проблеми та складнощі

### Проблема №1: Wokwi не підтримує STM32F411 (плату з методички)

Що відбувалося. Методичка і репозиторій, на який я орієнтувався, використовують NUCLEO-F411RE (STM32F411RET6). Для форми B потрібен Wokwi, але сам проєкт під F411 у ньому не запускається.

Що виявилось причиною. У списку підтримуваного обладнання Wokwi з STM32 є лише STM32C031 (Nucleo-C031C6), STM32L031 (Nucleo-L031K6) і STM32F103C8 (Blue Pill). Родини F4 у списку немає.

Як вирішено. Обрано Blue Pill (F103C8): Cortex-M3 на 72 МГц, 64 КБ flash, 20 КБ RAM — найближчий до F4 варіант, достатній для FreeRTOS в ЛР4. Замість HAL для F4 використано HAL для F1; змінилися піни (USART1 PA9/PA10, I²C1 PB6/PB7), частота тактування (72 МГц замість 84 МГц) та лінкер-скрипт. Nucleo-C031C6 відкинуто: Cortex-M0+ з 12 КБ RAM занадто тісний для наступних робіт. Коміт 4b80b89: https://github.com/goni2monety/incident-recorder/commit/4b80b89

### Проблема №2: у Wokwi немає камери, SPI-флешу W25Q64 і датчиків GY-89 (LSM303D, L3GD20)

Що відбувалося. Тема проєкту (Incident Recorder) у каталозі методички спирається на OV7670, W25Q64 і GY-89, а в Wokwi таких деталей немає.

Що виявилось причиною. Перелік деталей Wokwi обмежений. Є `wokwi-mpu6050`, `board-bmp180`, `wokwi-microsd-card`, `wokwi-photoresistor-sensor`, `wokwi-logic-analyzer`; камери й SPI-флешу немає. Методичка для форми B камеру не вимагає.

Як вирішено. PRD переписано під наявні деталі: MPU-6050 замінює акселерометр і гіроскоп, BMP180 лишається, microSD по SPI замінює W25Q64, фоторезистор — функцію «світло». Фото оточення замінено знімком стану датчиків (32 відліки до і після події). Відкриті питання для реального заліза винесено в PRD (розділ D). Коміт 3cf5c07: https://github.com/goni2monety/incident-recorder/commit/3cf5c07

### Проблема №3: стартовий рівень лінії CS при ініціалізації

Що відбувалося. В еталонному прикладі (репозиторій іншої команди з тією ж темою) `CS` SPI-флешу після `MX_GPIO_Init()` опинявся на низькому рівні ще до початку обміну, тобто мікросхему було вибрано одразу після старту, а результат `HAL_SPI_Transmit` не перевірявся. Для SD-картки це критично: послідовність ініціалізації вимагає ≥ 74 тактів саме при `CS` = High.

Що виявилось причиною. Типова поведінка згенерованого CubeMX-коду для GPIO\_Output без явного початкового рівня.

Як вирішено. Для PA4 у CubeMX задано початковий рівень High; перед `CMD0` код додатково виставляє `CS` = High і відправляє 10 байтів `0xFF`. Передільник SPI = 256, щоб тактова частота під час ініціалізації була ≈ 281 кГц, тобто в межах 100…400 кГц за специфікацією SD. Помилки HAL у SPI-обміні враховуються через перевірку відповіді (R1 ≠ 0xFF). Коміт 4b80b89: https://github.com/goni2monety/incident-recorder/commit/4b80b89

### Проблема №4: обмеження симулятора для АЦП і DMA

Що відбувалося. При проєктуванні вимірювання освітленості виявилося, що на Blue Pill у Wokwi АЦП реалізовано частково, а DMA — зовсім ні.

Що виявилось причиною. За документацією Wokwi для STM32F103C8: ADC1 — лише базове перетворення, ADC2 — не реалізовано; DMA — не реалізовано; IWDG, PWR, RTC — не реалізовано.

Як вирішено. АЦП опитується програмно (`HAL_ADC_Start` → `HAL_ADC_PollForConversion` із таймаутом 10 мс), без DMA і без другого АЦП. Калібрування АЦП (`HAL_ADCEx_Calibration_Start`) виконується, але його збій не вважається фатальним. Це обмеження занесено до PRD як «що Wokwi перевірити не може»; для ЛР3–ЛР5 враховуватиму, що вимірювання швидкодії в симуляторі потрібно позначати як отримані в симуляторі. Коміт 4b80b89: https://github.com/goni2monety/incident-recorder/commit/4b80b89

### Проблема №5: ліцензія лінкер-скрипта і зміна структури CMSIS Core

Що відбувалося. (а) Під час підготовки Drivers я намагався скопіювати заголовок `mpu_armv7.h` із CMSIS Core, і копіювання завершилося помилкою «немає такого файлу». (б) Готовий лінкер-скрипт для F103xB у репозиторії `cmsis_device_f1` має шапку із застереженням, що розповсюдження файлу не дозволене.

Що виявилось причиною. (а) У новій версії CMSIS Core (v6) `core_cm3.h` підключає `m-profile/armv7m_mpu.h`, і файли MPU/кешу переїхали в каталог `m-profile`. (б) Скрипт створено в Ac6 (System Workbench), і його ліцензія не підходить для публікації в репозиторії.

Як вирішено. (а) До `Drivers/CMSIS/Include` скопійовано весь каталог `m-profile`; збірка проходить без помилок і попереджень. (б) Лінкер-скрипт `STM32F103C8Tx_FLASH.ld` написано заново (64 КБ flash, 20 КБ RAM, резерв heap 0x200 і stack 0x400, збережено символи `_sidata`, `_sdata`, `_edata`, `_sbss`, `_ebss`, яких вимагає startup-файл). При повторній генерації в CubeMX він замінить цей файл своїм — карта пам'яті та сама. Коміти 40407d6 (завантаження драйверів) і 4b80b89 (лінкер-скрипт): https://github.com/goni2monety/incident-recorder/commits/lab1

### Проблема №6: читання регістрів I²C завершується помилкою через повторний START

Що відбувалося. Сканер знаходив обидва датчики (ACK від 0x68 і 0x77), але `HAL_I2C_Mem_Read` для MPU-6050 і BMP180 повертав `HAL_ERROR`, а `SELFTEST` для обох виводив FAIL. Другий датчик ще й падав слідом за першим.

Що виявилось причиною. Код помилки `0x200` — це `HAL_I2C_WRONG_START`: `Mem_Read` формує повторний START, а модель I²C для STM32F1 у Wokwi не виставляє прапорець SB після нього. Адресація і самі датчики справні, бо звичайний запис проходить. Після таймауту шина залишалася в стані busy, тому наступне читання теж падало.

Як вирішено. Додано функцію `I2C_ReadReg`: вона друкує статус і код помилки HAL, перезапускає периферію (`HAL_I2C_DeInit`/`Init`) і читає регістр двома транзакціями — `HAL_I2C_Master_Transmit` з номером регістру, потім `HAL_I2C_Master_Receive`. Результат: `WHO_AM_I = 0x68`, `CHIP_ID = 0x55`, відлік акселерометра z = 16384 (≈ 1 g). На реальному залізі спрацює вже перший варіант, запасний лишається для симулятора. Коміт b68ef09: https://github.com/goni2monety/incident-recorder/commit/b68ef09

### Проблема №7: апаратний SPI1 у Wokwi не читає відповідь microSD-картки

Що відбувалося. `CMD0` повертав R1 = 0x00 замість 0x01, `CMD8` — R1 = 0x00 і R7 = 00 00 00 00. Навіть із CS = High лінія MISO читалася як `00 00 00 00`, хоча без вибраної картки вона має бути в High (підтяжка).

Що виявилось причиною. Схему перевірено: SCK — PA5, MISO (DO картки) — PA6, MOSI — PA7, CS — PA4, живлення 3V3. Підтяжка до живлення на PA6 (`GPIO_PULLUP`) нічого не змінила. Коли ті самі піни було опитано програмно (bit-bang, режим 0), MISO з CS = High читалася як `FF`, а картка відповіла на `CMD0` R1 = 0x01 і на `CMD8` значенням R7 = `00 00 01 AA`. Отже карта і проводка справні, а проблема в тому, що SPI-периферія STM32F1 у Wokwi не повертає прийняті дані. Точну причину всередині симулятора я не встановлював.

Як вирішено. `SPI_Probe_SD` спочатку пробує апаратний SPI1, а якщо відповіді немає — перемикає ті самі піни на програмний SPI (`SD_BitBangInit`, ≈ 100 кГц) і повторює ініціалізацію. У виводі видно, який режим спрацював. Для наступних робіт це обмеження врахую: на реальній платі працюватиме апаратний SPI, у симуляторі — запасний шлях. Коміт a089486: https://github.com/goni2monety/incident-recorder/commit/a089486

## Висновок

У ході лабораторної роботи я створив технічну основу для наступних робіт: відтворюване середовище збірки на Docker (ubuntu:22.04 + arm-none-eabi), кореневий Makefile з цілями `build`, `local`, `clean`, `flash`, `monitor`, проєкт для STM32F103C8 у структурі CubeMX з USART1, I²C1, SPI1, ADC1 та тактуванням 72 МГц, схему Wokwi з п'ятьма типами пристроїв і логічним аналізатором, а також тестову прошивку із самоперевіркою. Прошивка збирається без помилок і попереджень (21,5 КБ flash із 64 КБ). Результати запуску у Wokwi (рис. 4–8) підтверджують ланцюг «Git → Docker/Makefile → CubeMX → симулятор → UART → перевірка інтерфейсів»: усі самоперевірки пройшли (UART, MPU-6050, BMP180, SD CMD0 і CMD8, АЦП), частоти шин збіглися з розрахунковими (72/72/36/72 МГц). Запуск виявив два розходження між симулятором і реальним залізом — повторний START в I²C і читання MISO апаратним SPI, — обидва описано в проблемах №6 і №7 і обійдено запасними шляхами в коді.

Конкретно навчився: що тактування HAL будується від HSE через PLL з множником ×9 і від чого залежать частоти шин та АЦП; чому SD-картка в SPI-режимі вимагає `CS` = High і 74 тактів до `CMD0`, а також тактової частоти до 400 кГц; як відокремити власний код від згенерованого за допомогою блоків `USER CODE`; чим Wokwi відрізняється від реального заліза (немає DMA, частковий АЦП, ідеальні фронти).

У ЛР2 перейду до інтеграції всіх датчиків на одному стенді та верифікації шин логічним аналізатором із вимірюванням часових параметрів. З наявними знаннями я б одразу починав із перевірки, які деталі підтримує симулятор, а потім уже вибирав платформу і склад датчиків, щоб не переписувати PRD.

## Матеріали та посилання

1. STM32F103x8/xB datasheet (DS5319) і RM0008 (STMicroelectronics).
2. InvenSense, *MPU-6000 and MPU-6050 Register Map and Descriptions*, RM-MPU-6000A-00.
3. Bosch Sensortec, *BMP180 Digital pressure sensor*, BST-BMP180-DS000-09.
4. SD Association, *Physical Layer Simplified Specification*; STMicroelectronics, AN5595 (MMC/SD по SPI).
5. Wokwi: підтримуване обладнання — <https://docs.wokwi.com/getting-started/supported-hardware>; Blue Pill — <https://docs.wokwi.com/parts/board-stm32-bluepill>; MPU-6050 — <https://docs.wokwi.com/parts/wokwi-mpu6050>; BMP180 — <https://docs.wokwi.com/parts/board-bmp180>; microSD — <https://docs.wokwi.com/parts/wokwi-microsd-card>; фоторезистор — <https://docs.wokwi.com/parts/wokwi-photoresistor-sensor>; логічний аналізатор — <https://docs.wokwi.com/parts/wokwi-logic-analyzer>; конфігурація проєкту — <https://docs.wokwi.com/vscode/project-config>.
6. Приклад STM32-проєкту для Wokwi — <https://github.com/wokwi/stm32-hello-wokwi>.
7. STMicroelectronics, драйвери `stm32f1xx_hal_driver` (v1.1.10) і `cmsis_device_f1` — <https://github.com/STMicroelectronics/stm32f1xx_hal_driver>.
8. Методичка до ЛР1, розділ 4 і додаток A (проєкт 4).
9. Репозиторій іншої команди з тією ж темою (еталон структури звіту, Docker/Makefile і PRD) — <https://github.com/Krendelyky/System-Programming-Labs>.

Запис захисту: відео на Google Drive — ________________

GitHub: https://github.com/goni2monety/incident-recorder (Pull Request: https://github.com/goni2monety/incident-recorder/pull/1)
