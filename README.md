# BubiC-8801MA

<p align="center">
  <img src="assets/icon_src.png" alt="BubiC-8801MA" width="128" height="128">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-maintenance%20mode-yellow" alt="Maintenance Mode">  
  <a href="https://github.com/bubio/BubiC-8801MA/releases/latest">
    <img src="https://img.shields.io/github/v/release/bubio/BubiC-8801MA" alt="Latest Release">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/blob/main/LICENSE">
    <img src="https://img.shields.io/github/license/bubio/BubiC-8801MA" alt="License">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/actions/workflows/Linux_arm64.yml">
    <img src="https://github.com/bubio/BubiC-8801MA/actions/workflows/Linux_arm64.yml/badge.svg" alt="Linux arm64">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/actions/workflows/Linux_x86_64.yml">
    <img src="https://github.com/bubio/BubiC-8801MA/actions/workflows/Linux_x86_64.yml/badge.svg" alt="Linux x86_64">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/actions/workflows/macOS.yml">
    <img src="https://github.com/bubio/BubiC-8801MA/actions/workflows/macOS.yml/badge.svg" alt="macOS">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/actions/workflows/Windows.yml">
    <img src="https://github.com/bubio/BubiC-8801MA/actions/workflows/Windows.yml/badge.svg" alt="Windows">
  </a>
  <a href="https://github.com/bubio/BubiC-8801MA/releases/latest">
    <img src="https://img.shields.io/github/downloads/bubio/BubiC-8801MA/total.svg" alt="Downloads">
  </a>
</p>

> **Maintenance mode:** This project is no longer under active development. Bug fixes and compatibility updates may still be made, but new features are not planned. Issues and pull requests may be reviewed slowly.


BubiC-8801MA is a cross-platform emulator for the NEC PC-8801MA, based on
Takeda Toshiya's ePC-8801MA from the Common Source Project. It uses SDL3 and
Dear ImGui to run on macOS, Linux, and Windows.

<p align="center">
  <img src="assets/Screenshot.png" alt="BubiC-8801MA emulator window" width="752">
</p>

## Features

- N88-BASIC V1(S), V1(H), and V2, plus N mode. Select a 4 MHz or 8 MHz Z80 and adjust the emulation speed.
- SOUND BOARD II (YM2608/OPNA) and PCG-8100, with master volume and individual mute controls for FM, SSG, ADPCM, and rhythm.
- Two floppy drives, with D88 multi-disk images, recent disks, write protection, and blank 2D or 2HD D88 image creation.
- CD-ROM drive (PC-8801MC compatible) with CD-DA audio, using `.cue` or `.ccd` images.
- CMT tape playback and recording, ten save-state slots with previews, and screenshot capture.
- Video recording to MP4 (60, 30, or 15 fps, requires `ffmpeg`) and sound recording to WAV.
- Resizable display with fullscreen, scanline, and screen filter options, US/JIS keyboard layouts, mouse input, and gamepad-to-keyboard mapping.
- Main and sub CPU debuggers and memory dumps.

## Download and install

Choose the build for your operating system and CPU under **Assets**. [GitHub Releases](https://github.com/bubio/BubiC-8801MA/releases/latest)

| Platform | Architectures | Release files |
| --- | --- | --- |
| macOS 13 Ventura or later | Apple silicon, Intel | `BubiC-8801MA-macos-apple_silicon.dmg`, `BubiC-8801MA-macos-intel.dmg` |
| Windows 11 | `x64`, `arm64` | `BubiC-8801MA-windows-<arch>.zip` |
| Linux | `x86_64`, `arm64` | `BubiC-8801MA-linux-<arch>.AppImage`, `.deb`, or `.rpm` |

- **macOS** — Download the `apple_silicon` or `intel` DMG to match your Mac. Open the DMG and drag `BubiC-8801MA.app` into Applications. If Gatekeeper blocks the first launch, open System Settings → Privacy & Security → Open Anyway. [Apple Support](https://support.apple.com/102445)
- **Windows** — Extract the ZIP and launch `BubiC-8801MA.exe`. Keep the required `SDL3.dll` in the same folder as the executable.
- **Linux** — Mark the AppImage as executable and launch it. To install a package from the download directory, use `sudo apt install ./BubiC-8801MA-linux-x86_64.deb` on Debian or Ubuntu, or `sudo dnf install ./BubiC-8801MA-linux-x86_64.rpm` on Fedora. Substitute `arm64` for `x86_64` if you downloaded the ARM64 build.

## ROM setup

Supply your own PC-8801 ROM dumps in either of these layouts.

| Layout | Files |
| --- | --- |
| Combined ROM | `PC88.ROM`, containing the BASIC, extension, and floppy controller ROMs |
| Separate ROMs | `N88.ROM` for N88-BASIC, `N80.ROM` for N mode, and `DISK.ROM` for floppy disk access. Add `N88_0.ROM` through `N88_3.ROM` for the N88 extension ROM banks. |

Add `KANJI1.ROM` and `KANJI2.ROM` for software that uses the corresponding Kanji ROMs. Add `CDBIOS.ROM` to use the CD-ROM drive. Use the filenames exactly as shown.

Place the files directly in the application data directory. You can create the directory manually, or launch the app once to have it created.

| Platform | Application data directory |
| --- | --- |
| macOS | `~/Library/Application Support/BubiC-8801MA/` |
| Windows | `%APPDATA%\BubiC-8801MA\` |
| Linux | `~/.local/share/BubiC-8801MA/` |

The emulator checks its working directory first, then the application data directory. If the missing-ROM dialog appears, check the search paths listed in the dialog and restart the app after placing the files.

## Getting started

1. Launch the emulator. Under **Device → Boot**, select the BASIC mode required by the software you want to run.
2. To boot from a floppy, choose **FD1 → Insert** and select a bootable PC-8801 disk image, such as a `.d88` file. Use **FD2** for a second disk. For a multi-disk D88 file, select a disk from the list in the drive's menu.
3. Select **Control → Reset**. With **Device → Boot Device** set to **Auto**, an empty FD1 starts BASIC from ROM and an inserted disk selects floppy boot. Use **ROM**, **FD**, or **CD-ROM** to select the boot device explicitly.

You can also drop a disk image onto the emulator window. The first disk goes into FD1. If the image contains a second disk, it goes into FD2 and replaces any disk already there. **Host → System → Reset on D&D** controls whether dropping a disk resets the emulator.

### Command line

The command line follows QUASI88's format:

```
BubiC-8801MA [-option ...] [image-file [image-No] [image-file [image-No]]]
```

The first image goes into FD1 and the second into FD2. A number after an image file selects a disk inside a multi-disk D88 file. A single multi-disk file with no number puts disk 1 in FD1 and disk 2 in FD2. For example, `BubiC-8801MA -v2 -8mhz game.d88 2 4` boots disks 2 and 4 of `game.d88` in V2 mode at 8MHz.

Supported options include `-v2`/`-v1h`/`-v1s`/`-n`, `-4mhz`/`-8mhz`, `-sd`/`-sd2`, `-romboot`/`-diskboot`, `-extram <n>`, `-24k`/`-15k`, `-tapeload <file>`, `-speed <rate>` (25–5000), `-nowait`, `-fullscreen`, `-ro`, `-resume`, `-resumefile <file>`, and `-noconfig`. Run with `-help` for the full list. Options set on the command line apply only to that run and are not saved to the settings file. Only the QUASI88 options that match a BubiC feature are supported; any other option is reported as unknown and skipped. Relative paths are resolved against the current folder. When you start the app with `open BubiC-8801MA.app --args ...`, the current folder is `/`, so use absolute paths.

On macOS you can also open a disk, tape, or CD image (`.d88`, `.d77`, `.2d`, `.2hd`, `.cas`, `.cmt`, `.t88`, `.n80`, `.cue`, `.ccd`) from Finder with **Open With**, or drop it on the Dock icon. To open these files by double-clicking, select BubiC-8801MA in **Get Info → Open with**. A file that launches the app is handled like an image on the command line: disks go into FD1 and FD2, a tape goes into the CMT, a CD goes into the CD drive, and the machine starts from them. A file opened while the app is running is handled like drag and drop.

Any command-line argument, or a file opened from Finder at launch, turns off **Resume where you left off** for that run: the state from the last quit isn't restored, and the state at quit isn't saved. `-resume` loads the resume state explicitly. It overrides disk images and machine options such as `-v2` and `-8mhz`, and is not saved at quit.

### Tape images

Choose **CMT → Play...** to open a `.cas`, `.cmt`, or `.t88` tape image, then load it from BASIC using the command required by the program. You can also drop the image onto the emulator window. Opening an `.n80` file loads it directly into memory. Use **CMT → Rec...** to record to a `.cas` or `.cmt` file.

### CD-ROM

CD-ROM software requires `CDBIOS.ROM` and **Device → Boot → N88-V2 mode**. Choose **CD → Insert...** and select the `.cue` or `.ccd` file, keeping the matching `.img` file in the same folder with the same base name, then select **Control → Reset**. With **Device → Boot Device** set to **Auto**, a CD in the drive takes priority over FD1. Select **CD-ROM** to always start through the CD BIOS, for example to hold Space for the CD player with no disc that boots. You can also drop a `.cue` or `.ccd` file onto the emulator window.

### Save states, display, and debugging

| To | Use |
| --- | --- |
| Save or restore an emulator state | **Control → Save / Load State...** |
| Continue from where you quit on the next launch | **Host → System → Resume where you left off** |
| Change the window scale, enter fullscreen, or save a screenshot | **Host → Screen** |
| Record video | **Host → Screen → Record Video**. Requires `ffmpeg`. |
| Record sound | **Host → Sound → Record Sound...** |
| Type text from the clipboard into the emulator | **Control → Paste** |
| Change the keyboard layout or enable mouse input | **Host → Input**. Press `F12` to release the captured mouse. |
| Debug either CPU or dump memory | **Debug → Debug Main CPU**, **Debug → Debug Sub CPU**, or **Debug → Dump Memory...** |
| Change the interface language | **Debug → Language** |

Video recording uses an `ffmpeg` you install separately. The emulator looks for it in the application's folder, then on `PATH`. On macOS it also checks the Homebrew and MacPorts locations (`/opt/homebrew/bin`, `/usr/local/bin`, `/opt/local/bin`). To use a different copy, set `FfmpegPath` in the `[Recording]` section of the settings file. If `ffmpeg` isn't found, **Record Video** is unavailable. Fast-forward is disabled while recording.

<details>
<summary>Debugger screenshot</summary>

![BubiC-8801MA CPU debugger](assets/Screenshot2.png)

</details>

### Gamepad mapping

Connected joysticks and gamepads recognized by SDL use a fixed keyboard mapping. Button numbers follow the device's SDL button order.

| Input | PC-8801 key |
| --- | --- |
| D-pad | Cursor keys, or numpad directions when **Host → Input → Map cursor keys to Numpad** is enabled |
| Left stick | Numpad `2`, `4`, `6`, `8` |
| Right stick | Cursor keys |
| Buttons 1–4 | `Z`, `X`, `Space`, `Return`, respectively |

## Build from source

Run the commands from the repository root. The build requires Git, CMake, and a C++17 toolchain. The first build fetches Dear ImGui and SDL3 dependencies.

### macOS

Install Xcode and CMake 3.20 or later. With Xcode 26 or later, `actool` compiles the app icon, including the macOS 26 Liquid Glass icon. With older Xcode, the build creates a standard `AppIcon.icns` with `iconutil` instead. The script builds `build/BubiC-8801MA.app` for the CPU of your Mac; pass `arm64` or `x86_64` as the second argument to choose the architecture.

```bash
./scripts/build_macos.sh
# For a debug build
./scripts/build_macos.sh Debug
# For an Intel build on Apple silicon
./scripts/build_macos.sh Release x86_64
```

### Linux

On Debian or Ubuntu, install the compiler, CMake (3.20 or later), and the system libraries needed to build SDL3. The script builds for the host architecture and writes the executable to `build/BubiC-8801MA`.

```bash
sudo apt install build-essential git cmake ninja-build pkg-config \
  libasound2-dev libpulse-dev libdbus-1-dev libudev-dev \
  libx11-dev libxcursor-dev libxext-dev libxi-dev \
  libxinerama-dev libxrandr-dev libxss-dev libxtst-dev \
  libwayland-dev libxkbcommon-dev libdecor-0-dev libgbm-dev libdrm-dev

./scripts/build_linux.sh
# For a debug build
./scripts/build_linux.sh Debug
```

### Windows

Install Visual Studio 2026 with the Desktop development with C++ workload and CMake 4.2 or later. Run the script from Developer PowerShell. By default, the executable and its SDL3 runtime DLL are placed in `build_x64\Release\`. [CMake generator documentation](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2018%202026.html)

```powershell
.\scripts\build_windows.ps1
# For a debug build
.\scripts\build_windows.ps1 -BuildType Debug
# For an ARM64 release build
.\scripts\build_windows.ps1 -Arch ARM64
```

## Credits and license

- **ePC-8801MA** by Takeda Toshiya, based on the January 1, 2026 edition of the Common Source Project. [Upstream project](https://takeda-toshiya.my.coocan.jp/common/index.html)
- **BubiC-8801MA and the ePC-8801MA code it builds on** are distributed under the GNU General Public License, version 2. [License](LICENSE)
- **SDL3** is distributed under the zlib license. [SDL license](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt)
- **Dear ImGui** is distributed under the MIT license. [Dear ImGui license](https://github.com/ocornut/imgui/blob/master/LICENSE.txt)

Related PC-8801 emulators include [M88M](https://github.com/bubio/M88M) and [XM8M](https://github.com/bubio/xm8m).
