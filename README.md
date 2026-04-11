# ReminderApp

Windows tray reminder app that shows a full-screen overlay on all monitors.

## Features

- Settings UI from tray menu
- Interval reminder from app start, every `N` minutes
- Editable message text
- Editable gradient top/bottom colors
- Selectable text color for popup content
- Mixed-language font rendering in one sentence:
  - Chinese chars use selected Chinese font (`Microsoft YaHei`, `SimSun`, `KaiTi`)
  - English chars use selected English font (`Times New Roman`, `Consolas`, `Microsoft YaHei`)
- Configurable font size percent
- Built-in recommended color presets (green, blue, warm, dark)
- Editable animation total duration, fade count, and peak hold time
- `Code Red` uses independent fast flashing settings (flash cycle ms + flash count)
- `Code Red` can be limited to one selected monitor, while normal reminders still cover all monitors
- Last fade cycle no longer fades out; it transitions directly into final hold
- After all fade cycles finish, overlay stays visible until any key press or mouse move
- Small always-on-top desktop button to send `Code Red` broadcast
- Small always-on-top desktop widget:
  - top box shows daily accumulated work time (`HH:MM:SS`)
  - bottom button sends `Code Red`
- LAN `Code Red` broadcast: all running clients show a red alert with text `Code Red`
- Adapter selection supports `Auto` (default) and manual override in Settings
- Auto mode prioritizes active LAN/default-route adapters and deprioritizes common VPN/virtual adapters

## Build

1. Open `ReminderApp.sln` in Visual Studio 2022
2. Build `Release x64`
3. Run `ReminderApp.exe`

## Config File

The app reads and writes `settings.ini` in the executable directory.

```ini
[schedule]
interval_minutes=15

[animation]
duration_ms=6000
fade_cycles=3
peak_hold_ms=350

[code_red]
flash_cycle_ms=60
flash_count=6

[display]
top_color=#3CA95E
bottom_color=#124B2A
text_color=#FFFFFF
chinese_font_name=Microsoft YaHei
english_font_name=Times New Roman
font_size_percent=100
message=起身活动一下\n活动肩颈，喝点水，看向远处
code_red_monitor_id=

[network]
adapter_mode=auto
adapter_id=
```
