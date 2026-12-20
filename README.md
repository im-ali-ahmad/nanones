<img src="assets/icon.png" alt="nanoNES icon" width="256" height="256">

# nanoNES

nanoNES is a cross-platform NES emulator written in C and C++ with a Dear ImGui desktop frontend. It renders using OpenGL 3.3 and handles windowing, input, and audio through SDL3.

## Features

- Cross-platform desktop application for Linux, macOS, and Windows.
- SDL3, OpenGL 3.3, and Dear ImGui desktop frontend.
- Dockable interface with Emulator Viewport, Performance Monitor, and Settings panels.
- iNES and NES 2.0 ROM loading.
- NTSC, PAL, and Dendy timing modes.
- NROM, MMC1, UNROM/UxROM, CNROM, MMC3, MMC5, AxROM, and VRC2A mappers.
- Configurable aspect ratio, scaling, and display filtering.
- Emulation speed control, pause, soft reset, and hard reset.
- Two-player keyboard controls and SDL3 gamepad support.
- Battery-backed save import and export.

## Performance

The tests were done on AMD Ryzen 3 7330U Laptop.

- **450+ FPS** in performance test.
- **250+ FPS** in 'Max' mode in app.

## Building

The project uses CMake. The default build produces both the `nanones` core library and the `nanones-desktop` executable.

### Linux

**Ubuntu or Debian:**

```sh
sudo apt update
sudo apt install build-essential cmake g++ pkg-config libsdl3-dev libgl-dev
```

**Arch Linux:**

```sh
sudo pacman -S base-devel cmake sdl3 mesa
```

Build in the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Run the desktop application:

```sh
./build/bin/nanones
```

To install into a custom prefix:

```sh
cmake --install build --prefix "$HOME/.local"
```

Make sure `$HOME/.local/bin` is in your `PATH`.

### macOS

Install CMake and SDL3 using Homebrew:

```sh
brew install cmake sdl3
```

Build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

### Windows

Install CMake, a C23/C++23 toolchain (MSVC or MinGW), and SDL3.

Configure and build from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

## Core-only build

To build only the emulator library without SDL3 or OpenGL:

```sh
cmake -S . -B build-core \
    -DBUILD_CORE_ONLY=ON \
    -DBUILD_SHARED_CORE=ON \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build-core --parallel
```

To build the core as a static library:

```sh
cmake -S . -B build-core \
    -DBUILD_CORE_ONLY=ON \
    -DBUILD_SHARED_CORE=OFF \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build-core --parallel
```

The core-only build requires a C23 C compiler and a C++23 C++ compiler.

## Running

Launch the desktop application:

```sh
./build/bin/nanones
```

Open a ROM using **File > Open ROM...** or pass a ROM path on the command line:

```sh
./build/bin/nanones game.nes
```

## UI Layout & Configuration

nanoNES uses Dear ImGui's docking interface. The desktop application provides dockable panels, including:

- **Emulator Viewport** - Displays the emulated NES screen.
- **Performance Monitor** - Displays emulator performance information.
- **Settings** - Provides emulator configuration options.

Window layout and docking state are automatically saved to `imgui.ini` inside the platform's user preference directory using SDL3's `SDL_GetPrefPath("nanoNES", "nanoNES")`.

Default locations:

- Linux: `~/.local/share/nanoNES/nanoNES/imgui.ini`
- macOS: `~/Library/Application Support/nanoNES/nanoNES/imgui.ini`
- Windows: `%APPDATA%\nanoNES\nanoNES\imgui.ini`

Delete `imgui.ini` from the corresponding directory to reset the UI layout to its defaults.

## Controls

### Default keyboard controls

| Button | Player 1    | Player 2 |
| :----- | :---------- | :------- |
| A      | Q           | A        |
| B      | W           | S        |
| Select | I           | J        |
| Start  | O           | K        |
| Up     | Arrow Up    | F        |
| Down   | Arrow Down  | V        |
| Left   | Arrow Left  | C        |
| Right  | Arrow Right | B        |

SDL3 gamepads are also supported.

## Battery saves

Use **File > Import Save...** and **File > Export Save...** from the menu bar to import or back up cartridge save data.

The save buffer consists of the cartridge's PRG nonvolatile RAM followed by its CHR nonvolatile RAM.

Imported data must exactly match the loaded cartridge's save size. Keep save files paired with their corresponding ROMs.

## Emulator library API

Applications can include the public header as:

```c
#include <nanones/emulator.h>
```

The main lifecycle is:

```c
NesEmulator *emu = NesEmulator_new(
    48000,
    on_audio,
    on_frame
);

const char *error = NULL;
NesEmulator_load_game_file(emu, "game.nes", &error);

if (error) {
    /* Handle the cartridge-loading error. */
}

NesEmulator_clock(emu);

NesEmulator_dump(emu);
```

`NesEmulator_load_game_data` takes a `NesROM` buffer and frees `rom.data` after attempting to load it. Callers must therefore not free or reuse that buffer themselves.

### Notable API functions

- `NesEmulator_load_game_file`
- `NesEmulator_load_game_data`
- `NesEmulator_soft_reset`
- `NesEmulator_hard_reset`
- `NesEmulator_unload`
- `NesEmulator_dump`
- `NesEmulator_clock`
- `NesEmulator_is_loaded`
- `NesEmulator_is_jammed`
- `NesEmulator_get_frame_rate`
- `NesEmulator_get_current_mapper`
- `NesEmulator_force_region`
- `NesEmulator_set_button_state`
- `NesEmulator_get_button_state`
- `NesEmulator_get_save_data_size`
- `NesEmulator_get_save_data`
- `NesEmulator_load_save_data`

For save data, retrieve the exact size using `NesEmulator_get_save_data_size`. A zero result means that the cartridge has no battery-backed save area.

## Cartridge support

The cartridge parser supports iNES and NES 2.0 headers.

Implemented mappers:

| Mapper number | Implementation |
| :------------ | :------------- |
| 000 (`0x000`) | NROM           |
| 001 (`0x001`) | MMC1           |
| 002 (`0x002`) | UNROM/UxROM    |
| 003 (`0x003`) | CNROM          |
| 004 (`0x004`) | MMC3           |
| 005 (`0x005`) | MMC5           |
| 007 (`0x007`) | AxROM          |
| 022 (`0x016`) | VRC2A          |

Unsupported mapper numbers are rejected when the ROM is loaded.

## Project layout

- [nanones-desktop/](nanones-desktop/) - SDL3, OpenGL 3.3, and Dear ImGui desktop frontend.
- [nanones-core/emulator.c](nanones-core/emulator.c) and [nanones-core/emulator.h](nanones-core/emulator.h) - Public C23 emulator API.
- [nanones-core/core/](nanones-core/core/) - CPU, PPU, APU, memory, cartridge, and mapper implementations.
- [tests/nestest.c](tests/nestest.c) - CPU nestest reference test.
- [tests/performance.c](tests/performance.c) - Emulator performance probe.
- [test-roms/](test-roms/) - Diagnostic and test ROM collection.
- [assets/](assets/) - Application and test assets.

## Tests

The repository includes standalone test sources.

To compile the nestest utility with Clang:

```sh
clang -O3 -std=c23 tests/nestest.c nanones-core/core/cpu.c -I. -o nestest
./nestest
```

The nestest utility requires C23 `#embed` support and validates CPU instruction behavior against the bundled reference log.

## License

nanoNES is distributed under the [MIT License](LICENSE).
