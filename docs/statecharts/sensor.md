# Sensor

```mermaid
stateDiagram-v2
    [*] --> active
    state active {
        [*] --> idle
        idle --> wait: SENSOR_TICK / BUS_REQ(IMU)
        wait --> idle: BUS_DONE ok
        wait --> wait: SENSOR_TICK / imu_missed++
    }
    active --> fault: 3 збої підряд
    fault --> active: SENSOR_RECOVER, BUS_DONE(PROBE) ok
```

Entry `active`: запуск часових подій IMU (25 мс) і барометра (1 с). Exit `active`: зупинка обох. Подія `SENSOR_BARO_SIG` і `BUS_DONE` для барометра обробляються у батьківському стані `active`, тому працюють і в `idle`, і в `wait`. У `fault` стан `active` залишається, обидва таймери вимкнено, раз на 100 мс надсилається `BUS_REQ(PROBE)`; після успіху — перехід у `active`.
