# SysOverlay

A lightweight, always-on-top Windows system monitor overlay. Single exe, no install, near-zero CPU use.

![Settings](settings.png)

## Download
Grab `SysOverlay.exe` from the [Releases](../../releases) page, then run it.
Windows SmartScreen may warn because the app is unsigned: **More info -> Run anyway**
(if blocked, right-click the exe -> Properties -> tick **Unblock**).

## Features
- CPU %, GPU %, RAM % + GB, VRAM % + GB
- FPS (main screen, desktop + borderless games)
- GPU temperature / clock / fan (NVIDIA), CPU temperature via PawnIO (install driver from pawnio.eu, run as Administrator), with HWiNFO shared memory / LibreHardwareMonitor fallback
- Disk activity, network MB/s, commit memory, process count, battery, free space, uptime
- Drag to move anywhere on any monitor; drag edges/corners to resize (text scales)
- Custom text/background color, font, opacity, update interval
- Alarms with suggestions when CPU/GPU/RAM exceed your limits
- Optional hotkeys (blank by default), start with Windows, dark/light settings UI

## CPU temperature
Install the [PawnIO](https://pawnio.eu) driver and run SysOverlay as Administrator.
Without it, CPU TEMP shows why it is unavailable; HWiNFO shared memory and
LibreHardwareMonitor are also supported as fallbacks.

## Usage
- Drag overlay: move. Drag edges/corners: resize. Double-click: settings. Right-click: menu.
- Settings are saved in `SysOverlay.ini` next to the exe.

## Build
`x86_64-w64-mingw32-g++ -Os -mwindows -static -o SysOverlay.exe main.cpp -lpdh -lcomdlg32 -lgdi32 -luser32 -lshell32 -lole32 -loleaut32 -lwbemuuid -ladvapi32 -ld3d11 -ldxgi -lpsapi -s`

## License

SysOverlay's own code is MIT licensed (see [LICENSE](LICENSE)).
The embedded PawnIO `AMDFamily17` module is LGPL-2.1-or-later, and the
PawnIO driver (installed separately, not bundled) is GPL-2.0 with an IOCTL
exception — see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
