<img src="assets/icon.png" alt="nanoNES icon" width="256" height="256">

# nanoNES

**A high-performance, cross-platform Nintendo Entertainment System emulator written in C and C++.**

nanoNES features a standalone emulation core and a modern desktop frontend built with Dear ImGui, SDL3, and OpenGL 3.3.

## Features

- iNES and NES 2.0 cartridge support.
- NTSC, PAL, and Dendy timing.
- CPU, PPU, APU, DMA, IRQ, and NMI emulation.
- Mappers: NROM, MMC1, UNROM/UxROM, CNROM, MMC3, MMC5, AxROM, and VRC2A.
- Two-player keyboard and SDL3 gamepad support.
- Configurable display scaling, aspect ratio, and filtering.
- Adjustable emulation speed, pause, and unrestricted maximum-speed mode.
- Battery-backed save import and export.
- Dockable interface with Emulator Viewport, Performance Monitor, and Settings.

## Performance

Measured on an AMD Ryzen 3 7330U laptop:

- **450+ FPS** (PEAK: **483.2 FPS**) in the core performance benchmark.
- **250+ FPS** (PEAK: **292.8 FPS**) in desktop maximum-speed mode.

Results depend on hardware and workload. These figures represent emulation throughput, not native NES refresh rates.

## Tests

| RESULT  | QTY |
| ------- | --- |
| PASSED  | 170 |
| FAILED  | 0   |
| UNKNOWN | 1   |

Known test ACCURACY: **100.00%**

For [given ROMs](assets/test-roms) only

## Mappers

|  HEX  | NUMBER | SAVE SUPPORT |
| :---: | :----: | :----------: |
| 0x000 |   0    |     YES      |
| 0x001 |   1    |      NO      |
| 0x002 |   2    |      NO      |
| 0x003 |   3    |      NO      |
| 0x004 |   4    |      NO      |
| 0x005 |   5    |      NO      |
| 0x007 |   7    |      NO      |
| 0x016 |   22   |      NO      |

## Screenshots

| 'Super Mario' on nanoNES                                          | 'Konami Contra' on nanoNES                               | 'Battleloads Double Dragon' on nanoNES                             |
| ----------------------------------------------------------------- | -------------------------------------------------------- | ------------------------------------------------------------------ |
| ![Super Mario NANONES](assets/screenshots/supermario-nanones.png) | ![Contra NANONES](assets/screenshots/contra-nanones.png) | ![Battleloads NANONES](assets/screenshots/battleloads-nanones.png) |

<details open>
<summary><b>Super Mario — nanoNES</b></summary>

https://github.com/user-attachments/assets/f7fa65b6-eeea-44ad-b83d-dcee0bbae9d1

</details>

<details>
<summary><b>Contra — nanoNES</b></summary>

https://github.com/user-attachments/assets/4e248d48-484a-4766-bd71-85d7ca013fac

</details>

<details>
<summary><b>Battleloads Double Dragon — nanoNES</b></summary>

https://github.com/user-attachments/assets/1019fdc7-71be-4a9d-8afa-5ede9161b2a5

</details>

## Architecture

```text
nanoNES/
├── assets/             # Icons, test ROMs and reference data
├── nanones-core/       # Standalone C/C++ emulator library
│   ├── core/           # CPU, PPU, APU, MMU and cartridges
│   ├── emulator.c
│   └── emulator.h
├── nanones-desktop/    # SDL3, OpenGL and Dear ImGui frontend
├── nanones-tests/      # CPU tests and performance benchmark
├── LICENSE
└── README.md
```

## Building

**Requirements:** CMake 3.21+, C23/C++23 compilers, Git, SDL3 and OpenGL 3.3.

Arch Linux:

```bash
sudo pacman -S base-devel cmake git sdl3 mesa
```

Ubuntu/Debian:

```bash
sudo apt install build-essential cmake git \
    pkg-config libsdl3-dev libgl-dev
```

### Desktop application

```bash
cmake -S nanones-desktop -B build/desktop \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build/desktop --parallel

./build/desktop/bin/nanones
```

#### Keyboard Controls

| PLAYER 1 | PLAYER 2 | NES    |
| -------- | -------- | ------ |
| W        | ↑        | UP     |
| A        | ←        | LEFT   |
| S        | ↓        | DOWN   |
| D        | →        | RIGHT  |
| U        | NUMPAD 4 | SELECT |
| I        | NUMPAD 5 | START  |
| K        | NUMPAD 2 | A      |
| J        | NUMPAD 1 | B      |

#### Controller Support

nanoNES supports SDL3-compatible gamepads with automatic controller detection and hot-plugging.

| Controllers |  PLAYER 1  |  PLAYER 2  |
| ----------: | :--------: | :--------: |
|           0 | Keyboard 1 | Keyboard 2 |
|           1 | Gamepad 1  | Keyboard 1 |
|   2 or more | Gamepad 1  | Gamepad 2  |

**Gamepad Mapping**

| GAMEPAD INPUT                     | NES    |
| --------------------------------- | ------ |
| South (A / Cross) \| LT           | A      |
| East (B / Circle) \| RT           | B      |
| North (Y / Triangle)              | SELECT |
| West (X / Box)                    | START  |
| Left Analog Stick ↑ \| DPAD UP    | UP     |
| Left Analog Stick ↓ \| DPAD DOWN  | DOWN   |
| Left Analog Stick ← \| DPAD LEFT  | LEFT   |
| Left Analog Stick → \| DPAD RIGHT | RIGHT  |

Analog stick input uses a deadzone to prevent unintended movement caused by stick drift.

#### Keyboard Shortcuts

| SHORTCUT         | ACTION                     |
| ---------------- | -------------------------- |
| CTRL + O         | Open ROM                   |
| SPACE            | Pause / Resume             |
| CTRL + S         | Save state                 |
| CTRL + SHIFT + O | Load state                 |
| F11              | Toggle fullscreen          |
| F1–F10           | Load state from slots 1–10 |
| CTRL + F1–F10    | Save state to slots 1–10   |

### Core-only library

Shared library:

```bash
cmake -S nanones-core -B build/core \
    -DBUILD_SHARED_CORE=ON \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build/core --parallel
```

Use `-DBUILD_SHARED_CORE=OFF` for a static library.

### Tests

```bash
cmake -S nanones-tests -B build/tests \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build/tests --parallel

cmake --build build/tests --target run-tests
```

The test utilities include `nestest` and `nanones-performance`. Additional diagnostic ROMs are available in `assets/test-roms/`.

## Library API

Include the public header:

```c
#include <emulator.h>

NesEmulator *emu = NesEmulator_new(
    48000, on_audio, on_frame
);

const char *error = NULL;
NesEmulator_load_game_file(emu, "game.nes", &error);

if (!error)
    NesEmulator_clock(emu);
```

See `nanones-core/emulator.h` for the complete API.

## License

Distributed under the [MIT License](LICENSE).

## Disclaimer & Third-Party Trademarks

All video game screenshots, titles, characters, and related imagery displayed in this repository are the property of their respective copyright holders and trademark owners.

These images are used strictly for non-commercial, educational, and technical demonstration purposes (such as showcasing shader effects). No copyright infringement is intended, and the use of these assets does not imply any affiliation with, sponsorship by, or endorsement from the respective game publishers or developers.
