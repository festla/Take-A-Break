# ReminderApp

Windows desktop reminder app that shows a full-screen alert on every monitor every N minutes.

## Features

- Runs in the system tray
- Shows a topmost full-screen reminder on all monitors
- Reminder animation fades in and out 3 times in 3 seconds
- `settings.ini` can be edited to change the reminder interval and text
- Tray menu supports test, reload config, open config file, and exit

## Build

1. Open `ReminderApp.sln` in Visual Studio 2022
2. Build `x64` or `Win32`
3. Run the generated `ReminderApp.exe`

## Download from Release

1. unzip the file
2. execute the reminder.exe
3. setting.ini for config

## Config

The app reads `settings.ini` from the executable directory.

```ini
[schedule]
interval_minutes=15

[display]
message=起身活动一下\n活动肩颈，喝点水，看向远处
```

- `interval_minutes` is the reminder interval in minutes
- Valid range is `1` to `1440`
- `\n` in `message` becomes a line break on screen
