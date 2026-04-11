# ReminderApp

Windows tray reminder app that shows a full-screen overlay on all monitors.

## Features

- Settings UI from tray menu (`打开设置`)
- Interval reminder from app start, every `N` minutes
- Editable message text
- Editable gradient top/bottom colors
- Editable animation total duration, fade count, and peak hold time
- After all fade cycles finish, overlay stays visible until any key press or mouse move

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

[display]
top_color=#3CA95E
bottom_color=#124B2A
message=起身活动一下\n活动肩颈，喝点水，看向远处
```
