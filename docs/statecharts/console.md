# Console

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> line: CHAR (перший символ)
    line --> line: CHAR
    line --> idle: CHAR('\r') / виконати команду
```
