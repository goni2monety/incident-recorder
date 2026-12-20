# Як відтворити проєкт у STM32CubeMX

Каталог `firmware/Core` написано у структурі, яку генерує CubeMX (Makefile-toolchain), з усім власним кодом усередині блоків `USER CODE`. Файл `firmware.ioc` треба створити в CubeMX і закомітити — це «сирцевий код» конфігурації. Після `Generate Code` код у `USER CODE` зберігається.

1. **New Project → MCU Selector** → `STM32F103C8Tx` (LQFP48) → Start Project.
2. **System Core → SYS** → Debug: *Serial Wire* (Timebase Source — SysTick).
3. **System Core → RCC** → High Speed Clock (HSE): *Crystal/Ceramic Resonator*.
4. **Connectivity → USART1** → Mode: *Asynchronous*; Parameter Settings: 115200 Bits/s, 8 bits, None parity, 1 stop bit (піни PA9 — TX, PA10 — RX).
5. **Connectivity → I2C1** → Mode: *I2C*; Standard Mode, 100000 Hz (піни PB6 — SCL, PB7 — SDA).
6. **Connectivity → SPI1** → Mode: *Full-Duplex Master*; Hardware NSS: *Disable*; Data Size 8 bits, MSB first, **Prescaler 256** (281,25 кбіт/с при PCLK2 = 72 МГц — потрібно для ініціалізації SD-картки), CPOL = Low, CPHA = 1 Edge (піни PA5/PA6/PA7).
7. **Analog → ADC1** → *IN0* (PA0); Continuous Conversion — Disabled; Sampling Time — 55.5 cycles.
8. **GPIO** (клікаючи на піни у Pinout view):
   - PC13 → GPIO_Output, User Label `LED_BOARD`, початковий рівень *High* (LED вимкнений);
   - PA4 → GPIO_Output, `SD_CS`, початковий рівень *High*;
   - PB12 → GPIO_Input, `BTN_ARM`, Pull-up;
   - PB13 → GPIO_Output, `LED_EVENT`, початковий рівень *Low*.
9. **Clock Configuration** → вхід HSE = 8 МГц; PLL Source Mux = HSE, `*PLLMul` = ×9; System Clock Mux = PLLCLK → **HCLK = 72 МГц**; APB1 prescaler /2 (PCLK1 = 36 МГц); APB2 /1 (72 МГц); ADC prescaler /6 (12 МГц).
10. **Project Manager** → Project Name `firmware`, Project Location — корінь репозиторію, **Toolchain/IDE = Makefile**; Code Generator → *Keep User Code when re-generating*; Heap 0x200, Stack 0x400.
11. **Generate Code**, потім `git diff`: у `main.c` мають змінитися лише службові частини, а блоки `USER CODE` лишитися.
12. Збережіть `firmware.ioc` у `firmware/` і закомітьте.

**Скриншоти для звіту:** вкладка *Pinout & Configuration* (видно USART1, I2C1, SPI1, ADC1_IN0 і позначені GPIO) та вкладка *Clock Configuration* (видно 72 МГц) — див. `docs/screenshots/README.md`.

Якщо CubeMX замінить `Makefile` або `STM32F103C8Tx_FLASH.ld`, перевірте `git diff`: потрібні лише `C_SOURCES`, `C_DEFS` (`-DSTM32F103xB`) і карта пам'яті 64 КБ flash / 20 КБ RAM.
