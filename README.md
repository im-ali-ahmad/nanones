 <div align="center">

<img src="assets/icon.png" alt="nanoNES icon" width="256" height="256">

# nanoNES

**A high-performance, cross-platform Nintendo Entertainment System emulator written in C and C++.**

A standalone emulation core with a modern desktop frontend powered by Dear ImGui, SDL3, and OpenGL 3.3.

<p>
  <a href="https://github.com/im-ali-ahmad/nanones/stargazers"><img src="https://img.shields.io/github/stars/im-ali-ahmad/nanones?style=for-the-badge&logo=github&logoColor=e0def4&label=STARS&color=c4a7e7&labelColor=2a273f" alt="GitHub Stars"></a>
  <img src="https://img.shields.io/badge/PLATFORM-Linux%20%7C%20Windows%20%7C%20macOS-9ccfd8?style=for-the-badge&labelColor=2a273f" alt="Platforms">
  <img src="https://img.shields.io/badge/IMPORT-iNES%20%7C%20NES%202.0-ea9a97?style=for-the-badge&labelColor=2a273f" alt="ROM Formats">
</p>

</div>

---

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

Measured on an AMD Ryzen 3 7330U laptop.

| Benchmark        |  Average |          Peak |
| :--------------- | -------: | ------------: |
| Core benchmark   | 450+ FPS | **483.2 FPS** |
| Desktop MAX mode | 250+ FPS | **292.8 FPS** |

<sub>Emulation throughput, not native NES refresh rate. Results vary by hardware and workload.</sub>

## Tests

| Result                                     | Quantity |
| :----------------------------------------- | -------: |
| <span style="color:#9ccfd8">PASSED</span>  |      170 |
| <span style="color:#eb6f92">FAILED</span>  |        0 |
| <span style="color:#f6c177">UNKNOWN</span> |        1 |

**Recognized test accuracy: 100.00%**

<sub>Based on recognized results from the diagnostic ROMs in <a href="assets/test-roms/">assets/test-roms/</a>. Unknown results are excluded.</sub>

## Mappers

|   HEX   | Number | Save Support |
| :-----: | :----: | :----------: |
| `0x000` |   0    |     YES      |
| `0x001` |   1    |      NO      |
| `0x002` |   2    |      NO      |
| `0x003` |   3    |      NO      |
| `0x004` |   4    |      NO      |
| `0x005` |   5    |      NO      |
| `0x007` |   7    |      NO      |
| `0x016` |   22   |      NO      |

## Screenshots

|                   Super Mario — nanoNES                   |                 Contra — nanoNES                 |                   Battletoads Double Dragon — nanoNES                    |
| :-------------------------------------------------------: | :----------------------------------------------: | :----------------------------------------------------------------------: |
| ![Super Mario](assets/screenshots/supermario-nanones.png) | ![Contra](assets/screenshots/contra-nanones.png) | ![Battletoads Double Dragon](assets/screenshots/battleloads-nanones.png) |

<details>
<summary><b>Gameplay Videos</b></summary>

**Super Mario**

https://github.com/user-attachments/assets/f7fa65b6-eeea-44ad-b83d-dcee0bbae9d1

**Contra**

https://github.com/user-attachments/assets/4e248d48-484a-4766-bd71-85d7ca013fac

**Battletoads Double Dragon**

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
├── nanones-tests/      # Diagnostic tests and benchmarks
├── LICENSE
└── README.md
```

## Building

**Requirements:** CMake 3.21+, C23/C++23 compilers, Git, SDL3, and OpenGL 3.3.

**Arch Linux**

```bash
sudo pacman -S base-devel cmake git sdl3 mesa
```

**Ubuntu / Debian**

```bash
sudo apt install build-essential cmake git \
    pkg-config libsdl3-dev libgl-dev
```

### Desktop Application

```bash
cmake -S nanones-desktop -B build/desktop \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build/desktop --parallel

./build/desktop/bin/nanones
```

### Keyboard Controls

| Player 1 | Player 2 |  NES   |
| :------: | :------: | :----: |
|   `W`    |   `↑`    |   UP   |
|   `A`    |   `←`    |  LEFT  |
|   `S`    |   `↓`    |  DOWN  |
|   `D`    |   `→`    | RIGHT  |
|   `U`    | NUMPAD 4 | SELECT |
|   `I`    | NUMPAD 5 | START  |
|   `K`    | NUMPAD 2 |   A    |
|   `J`    | NUMPAD 1 |   B    |

### Controller Support

SDL3-compatible gamepads support automatic detection and hot-plugging.

| Controllers |  Player 1  |  Player 2  |
| ----------: | :--------: | :--------: |
|           0 | Keyboard 1 | Keyboard 2 |
|           1 | Gamepad 1  | Keyboard 1 |
|   2 or more | Gamepad 1  | Gamepad 2  |

**Gamepad Mapping**

| Gamepad Input           |    NES     |
| :---------------------- | :--------: |
| South (A / Cross) or LT |     A      |
| East (B / Circle) or RT |     B      |
| North (Y / Triangle)    |   SELECT   |
| West (X / Square)       |   START    |
| Left Stick / D-Pad      | Directions |

Analog stick input uses a deadzone to prevent unintended movement.

### Keyboard Shortcuts

| Shortcut           | Action                |
| :----------------- | :-------------------- |
| `CTRL + O`         | Open ROM              |
| `SPACE`            | Pause / Resume        |
| `CTRL + S`         | Save state            |
| `CTRL + SHIFT + O` | Load state            |
| `F11`              | Toggle fullscreen     |
| `F1–F10`           | Load state slots 1–10 |
| `CTRL + F1–F10`    | Save state slots 1–10 |

### Core-only Library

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

Test utilities include `nestest` and `nanones-performance`. Additional diagnostic ROMs are available in `assets/test-roms/`.

## Library API

The standalone core exposes a C API through `emulator.h`.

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

See [`nanones-core/emulator.h`](nanones-core/emulator.h) for the complete API.

## License

Distributed under the [MIT License](LICENSE).

## Disclaimer

Nintendo, NES, game titles, characters, screenshots, and related imagery are the property of their respective copyright holders and trademark owners.

Game imagery is used for non-commercial educational and technical demonstration purposes. nanoNES is an independent project and is not affiliated with, sponsored by, or endorsed by Nintendo or any game publisher.
