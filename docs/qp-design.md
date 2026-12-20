# Дизайн прошивки на QP/C (ЛР5)

Фреймворк: QP/C 8.1.7 (`firmware/Middlewares/qpc/`), порт «QP/C поверх FreeRTOS»: кожен активний об'єкт (AO) — це задача FreeRTOS з власною чергою подій і стеком. Ядро FreeRTOS те саме, що в ЛР4 (V11.1.0, `ARM_CM3`), але тепер усі об'єкти ядра створюються статично, купи немає. Логіка продукту, драйвери та формат CLI/логу — ті самі, що в ЛР3/ЛР4.

Ліцензія: QP/C поширюється за GPLv3 (або комерційною ліцензією). Проєкт навчальний і відкритий, тому код фреймворку лишається в репозиторії під GPLv3; файл ліцензії — `firmware/Middlewares/qpc/LICENSE.txt`.

## Активні об'єкти

| AO | Пріоритет (QP = FreeRTOS) | Черга, подій | Стек, слів | Роль | Ієрархія |
|---|---|---|---|---|---|
| Capture | 6 | 4 | 128 | подія B: з ISR → `ALARM_B` до Controller | плоский: `disabled`, `enabled` |
| Bus | 5 | 4 | 320 | єдиний власник шини I²C: IMU, BMP180, перевірка присутності | плоский: `ready`, `fault` |
| Sensor | 4 | 4 | 256 | період IMU 25 мс, барометр 1 с, відмова датчика | ієрархічний: `active` ⊃ `idle`, `wait`; `fault` |
| Controller | 3 | 8 | 256 | режим «взведено», детектори, запуск запису, таймаут | ієрархічний: `armed` ⊃ `watch`, `incident`; `disarmed` |
| Console | 2 | 8 | 192 | складання рядка CLI з символів UART | плоский: `idle`, `line` |
| Logger | 1 | 4 | 192 | запис блоку на microSD кроками RTC | плоский: `idle`, `writing` |
| Hog | 7 (QP) / 3 (FreeRTOS) | 4 | 192 | тестовий об'єкт для сценаріїв (голодування, інверсія через Bus) | — |

Пріоритети ті самі, що в ЛР4 (за дедлайнами): подія B — найвищий, IMU і шина — вище за CLI, запис на microSD — найнижчий. Діаграми станів — `docs/statecharts/`.

## Події

Усі події — пул з 24 блоків по 20 байтів (`QF_poolInit`), максимальний розмір події — `BusDoneEvt`. Статичні (незмінні) події, що не потребують пулу, — `evt_cap_enable`, `evt_cap_disable`, `evt_log_req`, `evt_step`.

| Подія | Від → До | Тип | Зміст |
|---|---|---|---|
| `SENSOR_TICK` | часова подія → Sensor | QTimeEvt, 25 мс | початок циклу IMU |
| `SENSOR_BARO` | часова подія → Sensor | QTimeEvt, 1 с | запит барометра |
| `BUS_REQ` / `BUS_DONE` | Sensor ↔ Bus | пул | вид транзакції, відповідь зі статусом і даними |
| `SAMPLE_READY` | Sensor → Controller | пул | модуль прискорення, гіроскоп |
| `EVT_B` | ISR → Capture | пул (`Q_NEW_FROM_ISR`) | мітка часу ISR |
| `ALARM_B` | Capture → Controller | пул | та сама мітка |
| `CAP_ENABLE` / `CAP_DISABLE` | Controller → Capture | статична | взведення входу |
| `CHAR` | ISR → Console | пул | один символ |
| `CMD_ARM` / `CMD_DISARM` | Console → Controller | статична | команди |
| `LOG_REQ`, `LOG_ABORT`, `LOG_DONE` | Controller ↔ Logger | статична / пул | запит, скасування, завершення |
| `LOG_STEP` | Logger → Logger | статична | наступний крок RTC |
| `OP_TIMEOUT`, `LOG_TICK` | часові події → Controller | QTimeEvt | таймаут операції, період запису |

## Принципи, які виконано

1. Об'єкти взаємодіють лише подіями. У коді застосунку (`firmware/App`, крім `bsp.c` і `main.c`) немає `xSemaphore*`, `xQueue*`, `vTaskDelay`, `xTaskNotify*`, `xEventGroup*`, `xTimer*`, `HAL_Delay` — перевіряється `grep`, див. нижче.
2. Кожен спільний ресурс має єдиного власника: I²C — Bus, microSD — Logger, UART-приймання — Console, вхід події B — Capture, режим продукту — Controller. Мʼютексів немає: інверсія пріоритетів через шину неможлива за побудовою (клієнти шини не утримують нічого, чекають відповіді як події).
3. ISR лише публікують: тік-хук викликає `QTIMEEVT_TICK_FROM_ISR` і `QACTIVE_POST_FROM_ISR`, обробка — в AO.
4. Уся пам'ять статична: черги, стеки, пул подій і `QTimeEvt` — масиви/поля у `.bss`. `heap_4` не збирається.
5. Обробник стану не блокується: довга операція Logger розбита на кроки RTC по 8 байтів (`log_chunk`), між кроками Logger бачить `LOG_ABORT`.

## Перевірка принципів

```
grep -rnE 'xSemaphore|xQueue|vTaskDelay|TaskNotify|EventGroup|xTimer' firmware/App --include='*.c' --exclude=bsp.c --exclude=main.c
grep -rn 'HAL_Delay' firmware/App
```

Обидві команди нічого не виводять. Блокувальні обгортки (`BSP_block_ms`, `BSP_busy_us`, імітація навантаження сценаріїв) зосереджені в `bsp.c`; AO викликають їх тільки в сценаріях 9.3 (явно позначено в коді).

## Порт QP/C і зміни для Wokwi

- `Middlewares/qpc/ports/qp_port.h`, `qf_port.c` — порт QP/C 8.1.7 для FreeRTOS; критичні секції — `taskENTER_CRITICAL`, пул подій — `QMPool`, черги — черги FreeRTOS у статичній пам'яті. Файл `qf_actq.c` не використовується (це власна черга QP, у порті з FreeRTOS її замінює `xQueueCreateStatic`).
- Зміни порту FreeRTOS під Wokwi (див. також `docs/rtos-design.md`): `port.c` зберігає лічильник вкладеності критичних секцій окремо для кожної задачі, а запит перемикання (`portYIELD`) усередині критичної секції відкладається до виходу з неї. Причина: Wokwi виконує PendSV одразу після запису в `ICSR`, навіть при `PRIMASK = 1`, тобто перемикає контекст усередині критичної секції; на реальному Cortex-M3 PendSV чекав би. На реальній платі ці зміни не потрібні.
- Хук тіку (`bsp.c`): `HAL_IncTick`, `QTIMEEVT_TICK_FROM_ISR`, генератор події B, вибірка заповнення черг (`uxQueueMessagesWaitingFromISR`).

## Збірка

`make local` збирає `firmware/build/firmware.{elf,hex}`. Змінні: `RTOS_TICK_HZ=200` (частота тіку), `-DSCN_FATAL=1|2|3` (аварійні сценарії: переповнення стека, переповнення черги, вичерпання пулу), `-DSKIP_SCENARIOS`.
