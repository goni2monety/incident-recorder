# Logger

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> writing: LOG_REQ / початок блоку, LOG_STEP собі
    writing --> writing: LOG_STEP / 8 байтів, наступний LOG_STEP
    writing --> idle: LOG_STEP (кінець блоку) / LOG_DONE
    writing --> idle: LOG_ABORT / LOG_DONE(aborted)
```

Довга операція розбита на кроки RTC по 8 байтів блоку; між кроками Logger обробляє `LOG_ABORT` з черги.
