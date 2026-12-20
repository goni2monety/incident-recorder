# Bus

```mermaid
stateDiagram-v2
    [*] --> ready
    ready --> ready: BUS_REQ / транзакція I2C, BUS_DONE клієнту
    ready --> fault: 3 збої шини підряд
    fault --> fault: BUS_REQ / BUS_DONE(помилка) одразу
    fault --> ready: BUS_RECOVER (100 мс)
```
