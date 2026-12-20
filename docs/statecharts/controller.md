# Controller

```mermaid
stateDiagram-v2
    [*] --> disarmed
    disarmed --> armed: CMD_ARM
    state armed {
        [*] --> watch
        watch --> incident: SAMPLE_READY (удар/обертання) або LOG_TICK / LOG_REQ
        incident --> watch: LOG_DONE
        incident --> watch: OP_TIMEOUT / LOG_ABORT
        incident --> incident: LOG_DONE + log_pending
    }
    armed --> disarmed: CMD_DISARM
```

Entry `armed`: `CAP_ENABLE` для Capture, запуск часової події періоду запису. Exit `armed`: `CAP_DISABLE`, зупинка таймерів. `ALARM_B` (подія B від Capture) обробляється в батьківському `armed` в обох підстанах. Запізніле `LOG_DONE` після таймауту відкидається в `armed`.
