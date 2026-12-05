# DoomSaver

A Windows screensaver (`.scr`) that plays Doom demos. It doesn't contain a Doom engine itself but it's a small C++ wrapper that launches a Doom source port (primarily DSDA-Doom but can run Crispy, Chocolate, etc.) fullscreen, plays demos back-to-back, and kills the port the instant you touch the keyboard or mouse.

## What you need

| Thing | Notes |
|---|---|
| A Doom source port | Default config expects DSDA-Doom at `C:\Doom\dsda-doom.exe`. Any port that supports `-iwad` and `-playdemo` works. |
| An IWAD | e.g. `DOOM.WAD` (default path `C:\Doom\DOOM.WAD`). Not included. |
| Demos (optional) | `.lmp` files in `C:\Doom\demos`. The IWAD's built-in demos play even without any. |

Good demo source: [Doom Speed Demo Archive](https://dsdarchive.com) — pick Doom / Doom II category runs (they play straight on the IWAD). UV-Max runs are longer and suit a screensaver better than speedruns.

## Configuration

`%APPDATA%\DoomSaver\doomsaver.ini` is created with the below defaults on first run:

```ini
[DoomSaver]
Port=C:\Doom\dsda-doom.exe
Iwad=C:\Doom\DOOM.WAD
DemoDir=C:\Doom\demos
ExtraArgs=-fullscreen -nosound -nomusic -nomouse
BuiltInDemos=1
Shuffle=1
BlackoutPrimary=1
MaxSeconds=600
```

| Key | Meaning |
|---|---|
| `Port` | Full path to the source port exe. Its folder is used as the working directory. |
| `Iwad` | Full path to the IWAD. |
| `DemoDir` | Folder of `.lmp` demos (top level only, not subfolders). |
| `ExtraArgs` | Extra port arguments. Adjust for your port — the defaults assume DSDA-Doom. |
| `BuiltInDemos` | `1` = include the IWAD's `demo1`–`demo4` lumps in the playlist. |
| `Shuffle` | `1` = randomise the playlist each cycle. |
| `BlackoutPrimary` | `1` = black window behind the port on the main monitor, hiding the desktop between demos. Set `0` if the screen stays black and Doom never shows. |
| `MaxSeconds` | Kill the port after this long per demo, in case it loops instead of exiting. `0` = no limit. |

Log file: `%APPDATA%\DoomSaver\doomsaver.log` — check here first when something doesn't work.
