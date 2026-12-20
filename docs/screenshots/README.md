# Скриншоти лабораторної роботи №1

Скриншоти робляться під час запуску проєкту; нижче — що саме треба зняти і під яким іменем зберегти. Імена наведено для відповідних рисунків у `docs/report.md`.

| Файл (збережіть під цим іменем) | Що має бути видно | Рисунок у звіті |
|---|---|---|
| `01-cubemx-pinout.png` | STM32CubeMX, *Pinout view*: USART1 (PA9/PA10), I2C1 (PB6/PB7), SPI1 (PA5/PA6/PA7), ADC1_IN0 (PA0), PC13, PA4, PB12, PB13 | Рис. 1 |
| `02-cubemx-clock.png` | STM32CubeMX, *Clock Configuration*: HSE 8 МГц → PLL ×9 → HCLK = 72 МГц | Рис. 2 |
| `03-wokwi-diagram.png` | VS Code, вкладка `diagram.json`: схема з усіма деталями і дротами | Рис. 3 |
| `04-wokwi-uart.png` | Serial Monitor Wokwi після старту: привітання, `SELFTEST,…,OK`, `tick 1`, `tick 2`, `tick 3` | Рис. 4 |
| `05-wokwi-button.png` | Serial Monitor після натискання кнопки: `ARMED`/`DISARMED`, світиться LED PB13 | Рис. 5 |
| `06-pulseview-overview.png` | PulseView: захоплення `docs/captures/lab1-bringup.vcd` під час сканування I²C (канали SCL, SDA) | Рис. 6 |
| `07-pulseview-i2c-zoom.png` | PulseView, збільшений фрагмент з I²C-декодером: адреси 0x68 і 0x77 з ACK, адреси без відповіді з NACK | Рис. 7 |
| `08-pulseview-spi-sd.png` | PulseView, SPI-декодер: `40 00 00 00 00 95` і відповідь `01` на MISO | Рис. 8 |
| `09-make-build.png` | Термінал: `make build` (у контейнері) із підсумком `arm-none-eabi-size` | Рис. 9 |
