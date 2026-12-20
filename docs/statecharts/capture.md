# Capture

```mermaid
stateDiagram-v2
    [*] --> disabled
    disabled --> enabled: CAP_ENABLE
    enabled --> disabled: CAP_DISABLE
    enabled --> enabled: EVT_B / ALARM_B до Controller
    disabled --> disabled: EVT_B / відкинути, evt_ignored++
```
