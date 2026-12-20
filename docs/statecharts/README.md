# Діаграми станів (ЛР5)

Діаграми записані в Mermaid (`stateDiagram-v2`) і відображаються просто на GitHub. Кожна відповідає одному активному об'єкту в `firmware/App/`.

| Файл | Активний об'єкт | Тип |
|---|---|---|
| `sensor.md` | Sensor (`sensor.c`) | ієрархічний: батьківський стан `active`, вкладені `idle` і `wait`, окремий `fault` |
| `controller.md` | Controller (`controller.c`) | ієрархічний: `armed` ⊃ `watch`, `incident` |
| `bus.md` | Bus (`bus.c`) | плоский: `ready`, `fault` |
| `capture.md` | Capture (`capture.c`) | плоский: `disabled`, `enabled` |
| `logger.md` | Logger (`logger.c`) | плоский: `idle`, `writing` |
| `console.md` | Console (`console.c`) | плоский: `idle`, `line` |
