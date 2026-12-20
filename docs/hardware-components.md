# Компоненти і розводка (ЛР1)

Пін-мапінг Blue Pill, який використано в `diagram.json` і в коді (`firmware/Core/Inc/main.h`).

| Сигнал | Пін МК | Периферія / AF | Підключено до |
|---|---|---|---|
| USART1_TX | PA9 | USART1, AF push-pull | Serial Monitor (RX) |
| USART1_RX | PA10 | USART1, вхід | Serial Monitor (TX) |
| I2C1_SCL | PB6 | I2C1, AF open-drain | MPU-6050 SCL, BMP180 SCL |
| I2C1_SDA | PB7 | I2C1, AF open-drain | MPU-6050 SDA, BMP180 SDA |
| SPI1_SCK | PA5 | SPI1, AF push-pull | microSD SCK |
| SPI1_MISO | PA6 | SPI1, вхід | microSD DO |
| SPI1_MOSI | PA7 | SPI1, AF push-pull | microSD DI |
| SD_CS | PA4 | GPIO вихід, початково HIGH | microSD CS |
| ADC1_IN0 | PA0 | ADC1, аналоговий вхід | AO модуля фоторезистора |
| BTN_ARM | PB12 | GPIO вхід, підтяжка до живлення | кнопка (інший контакт на GND) |
| LED_EVENT | PB13 | GPIO вихід | LED через 220 Ом на GND |
| LED_BOARD | PC13 | GPIO вихід | вбудований LED плати (активний низьким рівнем) |

Живлення всіх модулів — 3,3 В (піни `3V3`); земля — `GND`.

## Компоненти

| Компонент | Wokwi-деталь | Інтерфейс | Ідентифікація / параметри, які використано в коді | Джерело |
|---|---|---|---|---|
| MPU-6050 | `wokwi-mpu6050` | I²C, адреса 0x68 (AD0 = GND) | `WHO_AM_I` (регістр 0x75) = 0x68; вихід зі сну: `PWR_MGMT_1` (0x6B) = 0; прискорення з `ACCEL_XOUT_H` (0x3B), 6 байтів; діапазон ±2 g → 16384 LSB/g | [RM-MPU-6000A-00](#джерела), розділи «Register 107 – Power Management 1», «Register 117 – Who Am I», карта регістрів (0x3B…0x40); [Wokwi: wokwi-mpu6050](https://docs.wokwi.com/parts/wokwi-mpu6050) |
| BMP180 | `board-bmp180` | I²C, адреса 0x77 | `Chip-id` (регістр 0xD0) = 0x55; діапазон тиску 300…1100 гПа, температури −40…+85 °C | [BST-BMP180-DS000](#джерела), розділ 5 «I²C interface», опис регістра D0h; [Wokwi: board-bmp180](https://docs.wokwi.com/parts/board-bmp180) |
| microSD | `wokwi-microsd-card` | SPI, режим 0 | ініціалізація в SPI-режимі: ≥ 74 такти при CS = 1; `CMD0` = `40 00 00 00 00 95` → R1 = 0x01; `CMD8` = `48 00 00 01 AA 87` → R1 = 0x01, R7 = `00 00 01 AA`; тактова частота при ініціалізації 100…400 кГц | SD Physical Layer Simplified Specification; ST AN5595, розділ 6; [Wokwi: wokwi-microsd-card](https://docs.wokwi.com/parts/wokwi-microsd-card) |
| Фоторезистор (модуль) | `wokwi-photoresistor-sensor` | аналоговий вихід AO | дільник LDR + 10 кОм; напруга AO зменшується зі зростанням освітленості | [Wokwi: wokwi-photoresistor-sensor](https://docs.wokwi.com/parts/wokwi-photoresistor-sensor) |
| Кнопка, LED, резистор | `wokwi-pushbutton`, `wokwi-led`, `wokwi-resistor` | GPIO | кнопка активна низьким рівнем, дребезг у Wokwi вимкнено (`bounce = 0`) для вимірювань; обмежувальний резистор 220 Ом | Wokwi docs |
| Логічний аналізатор | `wokwi-logic-analyzer` | 8 каналів | канали: SCL, SDA, SCK, MISO, MOSI, CS, UART_TX, BTN; запис у VCD (`vcdFile` у `wokwi.toml`) | [Wokwi: wokwi-logic-analyzer](https://docs.wokwi.com/parts/wokwi-logic-analyzer) |

## Обмеження Wokwi для Blue Pill (STM32F103C8)

За документацією Wokwi: USART, I²C, SPI, GPIO, EXTI, SysTick, RCC — симулюються; **ADC — частково** (лише базове перетворення ADC1); **DMA — не реалізовано**; IWDG, PWR, RTC — не реалізовано. Звідси рішення прошивки: АЦП опитується програмно (без DMA), сторожовий таймер у ЛР1 не використовується.

## Джерела

- STM32F103x8/xB datasheet (DS5319) — таблиця призначення виводів, альтернативні функції; RM0008 — розділи I2C, SPI, USART, ADC, RCC.
- InvenSense, *MPU-6000 and MPU-6050 Register Map and Descriptions*, RM-MPU-6000A-00 (rev 4.0 / 4.2).
- Bosch Sensortec, *BMP180 Digital pressure sensor*, BST-BMP180-DS000-09 (rev 2.5).
- SD Association, *Physical Layer Simplified Specification*; ST AN5595.
- Wokwi: <https://docs.wokwi.com/getting-started/supported-hardware>, <https://docs.wokwi.com/parts/board-stm32-bluepill>.

> Номери сторінок у PDF-версіях різняться за ревізіями документів, тому посилання наведено на розділи й регістри; перед здачею варто додати номери сторінок зі своєї копії даташитів.
