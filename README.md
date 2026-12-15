# ROG Monitor Tool

A small tray app for Linux, macOS and Windows that switches the input, brightness
and power of an ASUS ROG monitor over DDC/CI. Click the tray icon, pick an input,
and the monitor switches to it. It also comes with `rog-monitor-cli`, a
command-line tool that does the same things.

![The popup](docs/popup.png)

## Features

- **Input switching**: the popup lists every input the monitor reports and
  highlights the active one. Click an input, or press `1`, `2`, `3` ..., to
  switch to it.
- **Brightness**: you can change it with a slider. Drag it, click it, scroll
  over it or use the `←` `→` keys.
- **Power off**: the power button in the popup's corner turns the monitor off,
  the same as its own power button.
- **Start with session**: a toggle in the popup starts the tool when you log in.
- **Monitor name** taken from the monitor's EDID.
- **Keeps working when the monitor stops answering**: some monitors stop
  responding to DDC/CI while they show another input. The popup still lists the
  inputs it saw before, and switching often works anyway.
- **No main window**: the app is just a tray icon and a popup. `Esc` or a click
  elsewhere closes the popup. The exit button in the popup quits the app (on
  Windows and KDE, the tray icon's menu has a Quit item too).
- **Command-line tool** (`rog-monitor-cli`) for scripts and keyboard shortcuts.

Everything goes over DDC/CI on the video cable (VCP `0x60` input source, `0x10`
brightness, `0xD6` power mode). The monitor's USB hub only carries its RGB
lighting controller, not a monitor-control interface.

## Supported platforms and monitors

| Platform | Status |
|----------|--------|
| Linux    | Built and tested |
| Windows  | Built and tested |
| macOS    | Built and tested (Apple silicon) |

Tested with the **ASUS ROG Strix OLED XG27AQDMG Gen2 (XG27AQDMGR)**. Other
monitors that support DDC/CI may work as well. If several monitors are
connected, the tool uses the first ASUS one. Set `ROG_MONITOR_MODEL` to pick a
different one.

**Not supported yet:**

- More than one monitor at a time
- DDC/CI on Intel Macs (only Apple silicon Macs have the interface the tool uses)
- Other monitor settings such as GameVisual or KVM

## Requirements

- CMake 3.24 or newer
- A C++20 compiler: GCC or Clang on Linux, Xcode's clang on macOS, Visual
  Studio 2022 or newer on Windows
- Ninja (recommended)
- **Internet access on the first CMake configure.** The app's GUI dependencies
  (GLFW, Dear ImGui, nanosvg, nlohmann/json) are downloaded by CMake
  (FetchContent). The core library and the CLI need none of them.
- DDC/CI must be **enabled in the monitor's OSD menu**.

Rendering uses Direct3D 11 on Windows and OpenGL on Linux and macOS. On Linux
the window is an X11 window (XWayland on a Wayland session).

## Build and install

### Linux

```bash
sudo apt install cmake ninja-build pkg-config g++ libgl-dev libx11-dev libxext-dev \
    libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libdbus-1-dev

publish/Linux/build.sh      # Release build into build-linux/ and run the tests (--clean for a fresh build)
publish/Linux/install.sh    # build, then install for the current user
```

`libdbus-1-dev` is optional. It is only needed for the StatusNotifierItem tray
icon that KDE uses.

The installer puts:

- the app in `~/.local/opt/rog-monitor-tool`
- `rog-monitor-tool` and `rog-monitor-cli` in `~/.local/bin`
- a launcher in `~/.local/share/applications`

Set `ROG_INSTALL_PREFIX` to install somewhere else.

**udev rule:** on a standard Linux system only root can access `/dev/i2c-*`.
The installer adds `/etc/udev/rules.d/60-rog-monitor-tool.rules` (from
`packaging/linux/`), which gives the logged-in user access to the graphics
cards' I2C buses, as ddcutil's own rule does. This is the only step that needs
root, so you will be asked for your password (through `sudo`, or `pkexec` when
there is no terminal). Pass `--no-udev` to skip it. Without the rule, the popup
shows "ACCESS DENIED".

### macOS

```bash
brew install cmake ninja

publish/MacOS/Build.command     # Release build into build/ and run the tests
publish/MacOS/Install.command   # build, sign and copy to /Applications
```

The app bundle is signed ad hoc unless `ROG_SIGN_IDENTITY` names a signing
certificate. It runs as a menu bar app with no Dock icon. DDC/CI needs a Mac
with Apple silicon; on Intel Macs the tool builds but finds no monitor.

### Windows

```bat
publish\Windows\Build.cmd       :: build with Visual Studio's C++ tools (found automatically)
publish\Windows\Installer.cmd   :: build and create a setup program in publish\Windows\Output
```

The installer needs [Inno Setup 6](https://jrsoftware.org/isinfo.php). The setup
installs for the current user only, with no administrator rights required. It
puts the app, `rog-monitor-cli.exe` and the C++ runtime in
`%LOCALAPPDATA%\Programs\ROG Monitor Tool` and adds a Start menu entry. A
running copy is closed before the update. Uninstalling also removes the
autostart entry.

## Command-line usage

`rog-monitor-cli` does everything the popup does, without a window:

```bash
rog-monitor-cli                   # the monitor, its inputs and the active one
rog-monitor-cli list              # every external monitor found
rog-monitor-cli input             # the active input
rog-monitor-cli input hdmi1       # switch: dp, hdmi1, hdmi2 ..., or a code (0x11)
rog-monitor-cli brightness        # current brightness and its maximum
rog-monitor-cli brightness 40     # set brightness (0 up to the maximum)
rog-monitor-cli off               # power off, like the monitor's button
rog-monitor-cli on                # power on (ROG monitors ignore this)
rog-monitor-cli capabilities      # the monitor's DDC/CI capabilities string
```

## Environment variables

| Variable | Effect |
|----------|--------|
| `ROG_MONITOR_MODEL` | Selects the monitor by its EDID model name (full or partial match). |
| `ROG_TRAY` | Linux only: `xembed` or `sni` forces that kind of tray icon. |
| `ROG_NO_TRAY=1` | Opens the popup as a normal window instead of a tray icon. |
| `ROG_MONITOR_DEMO=1` | Uses a simulated monitor, for working on the UI without real hardware (nothing is switched). `none`, `noaccess` and `noreply` simulate the error cases. |
| `ROG_FPS=1` | Prints the popup's frame rate. |
| `ROG_DEBUG=1` | Verbose logging to stderr. |
| `ROG_INSTALL_PREFIX` | Linux: install location for `install.sh`. |
| `ROG_SIGN_IDENTITY` | macOS: code-signing identity for `Install.command`. |

The app also accepts the `--background` flag, which starts it with only the
tray icon (no popup). This is what autostart uses.

## Troubleshooting

- **"ACCESS DENIED"** (Linux): the udev rule is missing. Run
  `publish/Linux/install.sh` without `--no-udev`; it installs the rule and
  applies it at once, no new login needed.
- **"NO ANSWER"**: the monitor does not respond to DDC/CI. Enable DDC/CI in the
  monitor's OSD menu.
- **No tray icon on GNOME**: GNOME has no tray of its own. Install or enable the
  AppIndicator extension (Ubuntu ships it). On a desktop without any tray, the
  popup opens as a centered window and the app quits when it closes.
- **Icon missing on Windows**: new tray icons land in the overflow area (`^`).
  Drag it onto the taskbar to keep it visible.

## Legacy shell scripts (Linux only)

`ddc.sh`, `input.sh` and `roundtrip-test.sh` came before the app. They run
ddcutil in a Docker container that is given the monitor's I2C bus, so they work
for a user who can use Docker but has no udev rule. The image is built from the
`Dockerfile` on first use.

```bash
./input.sh                   # show the active input
./input.sh hdmi1             # dp, hdmi1 or hdmi2
./ddc.sh getvcp 10           # any ddcutil command, e.g. read brightness
./ddc.sh capabilities        # every setting the monitor accepts
./roundtrip-test.sh hdmi1 10
```

`MONITOR_MODEL` selects the monitor (default `XG27AQDMG`).

## Input codes (VCP feature 0x60)

| Code   | Input       |
|--------|-------------|
| `0x0f` | DisplayPort |
| `0x11` | HDMI-1      |
| `0x12` | HDMI-2      |

The popup lists the inputs the monitor's capabilities string reports for
feature 0x60. Reading that string takes about two seconds, so it is cached in
`monitors.json`:

- Linux: `~/.config/rog-monitor-tool`
- macOS: `~/Library/Application Support/ROG Monitor Tool`
- Windows: `%APPDATA%\ROG Monitor Tool`

If a monitor reports no inputs, the three above are assumed.

On the XG27AQDMGR the monitor keeps answering on DisplayPort while it shows
HDMI, so the computer that switched it away can switch it back.

## Project layout

```
src/monitor/   Monitor core, no GUI dependencies: DDC/CI messages, capabilities
               string, EDID, input names, and the platform backends:
                 MonitorLinux.cpp   /dev/i2c-N, found via /sys/class/drm
                 MonitorMac.cpp     IOAVService (Apple silicon)
                 MonitorWin.cpp     Windows monitor configuration API (dxva2)
src/ui/        The project's own small UI layer on GLFW and Dear ImGui
src/app/       The app: tray icon, popup, monitor controller, autostart,
               settings store
tools/         rog-monitor-cli and helper scripts
tests/         Unit tests (no window and no monitor needed)
```

DDC/CI waits tens of milliseconds for each answer, so the monitor is never
accessed from the UI thread. The controller talks to it on a worker thread and
posts the results back.

## Development

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
```

- `-DROG_BUILD_APP=OFF` builds only the core, the CLI and their tests, with no
  GUI dependencies (and no download).
- `ROG_MONITOR_DEMO=1` and `ROG_NO_TRAY=1` are handy when working on the popup.
- `python3 tools/make-icon.py` regenerates the app icon (needs Pillow).

## Third-party components

| Component | Version | License | How it is included |
|-----------|---------|---------|--------------------|
| [GLFW](https://www.glfw.org/) | 3.5.1 | zlib | Downloaded at build time |
| [Dear ImGui](https://github.com/ocornut/imgui) | 1.93.1 | MIT | Downloaded at build time |
| [nanosvg](https://github.com/memononen/nanosvg) | commit `239e102` | zlib | Downloaded at build time |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | Downloaded at build time |
| [Inter](https://rsms.me/inter/) font | 4.1 | SIL Open Font License 1.1 | Bundled in `resources/fonts/` (license in `resources/fonts/OFL.txt`) |
| ROG mark from [Simple Icons](https://simpleicons.org/) | | CC0 1.0 | Bundled as `resources/icons/rog.svg` |

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.

## License

MIT. See [LICENSE](LICENSE).

## Trademarks

"ROG", "Republic of Gamers" and the ROG mark are trademarks of ASUSTeK Computer
Inc. This project is not affiliated with or endorsed by ASUS.
