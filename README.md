# STM32F4 USB Audio Streamer

A USB microphone and sound card on an STM32F411 "Black Pill" board, with two microphones,
noise reduction, voice effects, a soundboard and an equaliser. All sound processing runs on
the board, so every program on every computer simply sees a normal USB microphone and speaker.
No driver is needed.

The desktop app is only a remote control. The board remembers its settings and works without it.

| | |
|---|---|
| **Microphone** | One channel, 48 kHz, 24 bit. Mic 1, mic 2, beam (steerable) or directional |
| **Noise reduction** | Up to 30 dB |
| **Voices** | Deep, High, Robot, Radio, Cave, Anonymous (for fun: it does not protect your identity) |
| **Equaliser** | 9 bands from 63 Hz to 16 kHz, ±12 dB, for the microphone |
| **Soundboard** | Sounds that are mixed into the microphone |
| **Sound output** | Stereo sound from the computer, 48 kHz, 24 bit, with volume control |
| **Presets** | 4 ready-made and 6 of your own, kept on the board |

**Contents:** [Quick start](#quick-start) · [Using it on Windows](#using-it-on-windows) ·
[Using it on Linux](#using-it-on-linux) · [Building the app](#building-the-app) ·
[Hardware](#hardware) · [Building the firmware](#building-the-firmware) ·
[Tests](#tests) · [Problems](#problems)

## Quick start

1. Connect the board with its USB-C cable. The blue LED blinks slowly when the computer has
   recognised it, and stays on while sound is recorded or played.
2. In your meeting or recording program, choose the microphone **STM32F4 Audio Streamer**.
3. To change voices, noise reduction and so on, start the app. The board needs its firmware
   only once: see [Building the firmware](#building-the-firmware).

## Using it on Windows

Windows 10 or 11, 64 bit. No driver, installation or administrator rights are needed.

1. [Build the app](#building-the-app), or copy the finished folder `app\dist\AudioStreamer` from
   another Windows PC. The whole folder is needed, not only the `.exe`.
2. Start `AudioStreamer.exe`.
3. **Microphone:** choose it in your program, or as the default in *Settings > System > Sound > Input*.
4. **Sound output:** choose **STM32F4 Audio Streamer** in *Settings > System > Sound > Output*.

If the Home page says "Windows sound enhancements are active", turn them off for this microphone
in the Windows sound settings. They would work against the board's own noise reduction.

## Using it on Linux

The microphone and the sound output work at once, with PipeWire and with PulseAudio. Choose
the board as input or output in the sound settings of your desktop. Linux may show it as
**Audio Speaker** or **Audio Speaker Analog Stereo / Mono** instead of "STM32F4 Audio Streamer",
because its own list of USB devices has that name for the board's USB number.

To control the board with the app:

1. **Allow access to the board, once per computer.** Without this only root may change its
   settings, and the app says that you have no permission:

   ```sh
   sudo cp app/linux/70-stm32f4-audio-streamer.rules /etc/udev/rules.d/
   sudo udevadm control --reload-rules
   ```

   Then unplug the board and connect it again: the rule only applies when it is plugged in.
2. [Build the app](#building-the-app) and start it:

   ```sh
   app/build/linux/AudioStreamer
   ```

The volume slider on the Sound page needs the program `pactl` (package `pulseaudio-utils`).

## Building the app

The app needs **Qt 6.8 or newer**, with the additional libraries **Qt Multimedia** and
**Qt Shader Tools**, and a C++20 compiler.

### On Windows

Needed: Qt for *MSVC 64-bit*, and Visual Studio 2022 or newer with *Desktop development with C++*.

```powershell
cd app
powershell -ExecutionPolicy Bypass -File build.ps1 -Package
```

The result is the folder `app\dist\AudioStreamer`, which also runs on PCs without Qt. The script
uses the newest Qt in `C:\Qt`. To choose another one, add its folder:
`-Qt D:\Qt\6.8.3\msvc2022_64`.

### On Linux

Tested with the board on Linux Mint 22.3 (Ubuntu 24.04, X11, PipeWire), GCC 13 and Qt 6.8.3.

1. Install the tools:

   ```sh
   sudo apt install build-essential cmake git libgl-dev libxkbcommon-dev libxcb-cursor0 pulseaudio-utils
   ```

2. Get Qt 6.8 or newer. The Qt packages of Ubuntu 24.04 and Mint 22 are too old (6.4). Use the
   [Qt Online Installer](https://www.qt.io/download-qt-installer), or without an account:

   ```sh
   python3 -m venv ~/qt-tool
   ~/qt-tool/bin/pip install aqtinstall
   ~/qt-tool/bin/aqt install-qt linux desktop 6.8.3 linux_gcc_64 -m qtmultimedia qtshadertools -O ~/Qt
   ```

3. Build, giving the folder of this Qt:

   ```sh
   cd app
   ./build.sh ~/Qt/6.8.3/gcc_64
   ```

The program is `app/build/linux/AudioStreamer`. It uses the Qt in that folder, so keep it.

### In Qt Creator

Open `app/CMakeLists.txt`, choose a kit with Qt 6.8 or newer (on Windows: MSVC, not MinGW), and
run the target `AudioStreamer`.

## Hardware

- WeAct Black Pill with STM32F411CEU6 (25 MHz crystal)
- 2 × INMP441 microphone, 20 mm apart
- GY-PCM5102 module for the sound output (optional)
- ST-Link V2 to flash the firmware

Unplug USB-C and the ST-Link while wiring, and keep the wires short (10 to 15 cm).

| Black Pill | Mic 1 | Mic 2 | PCM5102 |
|---|---|---|---|
| `PB13` | `SCK` | `SCK` | `BCK` |
| `PB12` | `WS` | `WS` | `LCK` |
| `PB15` | `SD` | `SD` | |
| `PB14` | | | `DIN` |
| `3.3V` | `VDD` | `VDD`, `L/R` | |
| `GND` | `GND`, `L/R` | `GND` | `GND`, `SCK` |
| `5V` | | | `VIN` |

- **Never connect the microphones to 5 V.**
- **PCM5102 settings,** by wire or with the solder jumpers on its back: `XSMT` to the module's own
  `A3V3` (otherwise it stays silent), and `FLT`, `DEMP` and `FMT` to `GND`.
- **The jack of the PCM5102 is a line output,** for powered speakers or an amplifier.
  Headphones can sound thin.
- **Microphones side by side, both facing you:** use *Beam*. *Directional* is only for microphones
  one behind the other, in line with your mouth.
- **For another distance between the microphones,** change `SPACING_M` in
  `firmware/tools/design_beam.py` and run it.

**ST-Link:** connect `SWDIO`, `SWCLK` and `GND`. Leave its 3.3 V pin open if the board is powered
through USB-C.

## Building the firmware

This is needed only once per board, or after changing the firmware. Your settings and presets
stay on the board when you flash it.

> The sounds you add yourself (see [below](#sounds-for-the-soundboard)) are not in this
> repository. Firmware built on another computer contains only the three calculated sounds.

### On Windows

Needed: STM32CubeIDE, and the package STM32CubeF4 **1.28.3** (in STM32CubeMX: *Help > Manage
embedded software packages*).

```powershell
cd firmware
powershell -ExecutionPolicy Bypass -File build.ps1 -Flash
```

Without `-Flash` it only builds.

### On Linux

1. Install the compiler (GCC 11 or newer) and the flash tool:

   ```sh
   sudo apt install cmake git gcc-arm-none-eabi libnewlib-arm-none-eabi openocd
   ```

2. Get ST's package, only the parts that are needed:

   ```sh
   git clone --depth 1 --branch v1.28.3 https://github.com/STMicroelectronics/STM32CubeF4.git ~/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3
   cd ~/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3
   git submodule update --init --depth 1 Drivers/CMSIS/Device/ST/STM32F4xx Drivers/STM32F4xx_HAL_Driver Middlewares/ST/STM32_USB_Device_Library
   ```

   If you keep it somewhere else, set `CUBE_F4` to that folder before building.
3. Build and flash, in the folder of this project:

   ```sh
   cd firmware
   ./build.sh --flash
   ```

   Without `--flash` it only builds. The linker warns that `_close`, `_lseek`, `_read` and `_write`
   are not implemented. That is normal: the firmware does not use files.

### Sounds for the soundboard

Put up to five recordings (mp3, m4a or wav, 5 seconds each) into `firmware/sounds/`. A number in
front sets the order, and the name becomes the label: `1 Cheering.mp3`. Then run this on Windows,
which decodes the files (Python with NumPy and SciPy), and flash the firmware:

```powershell
python firmware\tools\make_sounds.py
```

## Tests

The test scripts run on Windows only. They need Python with NumPy and SciPy, and most need the board.

| Command | Checks |
|---|---|
| `firmware\test\run.ps1` | Sound processing on the PC against NumPy and SciPy, without the board |
| `python firmware\test_mic.py --counter` | Recording: no sample is lost |
| `python firmware\test_play.py` | PC sound arrives bit for bit, and the volume |
| `python firmware\test_start_stop.py` | Starting and stopping PC sound many times |
| `python firmware\test_presets.py` | Presets on the board (`--restart`, `--fill`: see the script) |
| `app\build\release\ui_test.exe` | Clicks through the whole app; also in `app/build/linux/` |

`python firmware\control.py --help` shows how to change all settings without the app.

## Problems

| Problem | Solution |
|---|---|
| App says "Board not found" | Try another USB cable: some only charge. The LED must blink slowly |
| Linux: "no permission to control it" | Install the udev rule, see [Using it on Linux](#using-it-on-linux), and reconnect the board |
| Linux: `Could not load the Qt platform plugin "xcb"` | `sudo apt install libxcb-cursor0` |
| Linux: volume slider is grey | `sudo apt install pulseaudio-utils` |
| Build: Qt not found, or version too old | Give the folder of Qt 6.8 or newer, see [Building the app](#building-the-app) |
| Build: STM32CubeF4 not found | Install exactly version 1.28.3, or set `CUBE_F4` |
| No sound from the PCM5102 | Check `XSMT` and `SCK` in [Hardware](#hardware), and the volume of the computer |
| Voice is weak in *Directional* | Use *Beam* if both microphones face you |

## Project folders

| Folder | Content |
|---|---|
| `firmware/` | Firmware in C, with its own tests and tools |
| `app/` | Desktop app in C++ and QML |
| `usb_test/` | Small first test of the board's USB port |
