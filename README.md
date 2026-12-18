<img src="assets/icon.png" alt="nanoNES icon" width="256" height="256">

# nanoNES

nanoNES is an NES emulator written in C and C++ with a GTK 3 desktop
frontend. It renders with Cairo and produces audio through SDL2.

## Features

- GTK 3 desktop application for Linux
- iNES and NES 2.0 ROM loading
- NTSC, PAL, and Dendy timing modes
- NROM, MMC1, UNROM/UxROM, CNROM, MMC3, MMC5, AxROM, and VRC2A mappers
- 4:3, fit-to-window, and integer scaling
- Optional bilinear and CRT-style filtering
- 0.5x through 4x emulation speed
- Pause, soft reset, and hard reset
- Two configurable keyboard controller layouts
- Battery-backed save import and export
- Command-line options for ROM, region, volume, speed, and CRT mode

## Building

The project uses CMake. The default build produces both the `nanones` shared
library and the GTK desktop executable.

### Linux

Ubuntu or Debian:

```sh
sudo apt update
sudo apt install build-essential cmake g++ pkg-config libgtk-3-dev libsdl2-dev
```

Arch Linux:

```sh
sudo pacman -S base-devel cmake gtk3 sdl2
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

The installed executable is `nanones`. Make sure `$HOME/.local/bin` is in
`PATH`.

### macOS

Install CMake and the development packages with Homebrew:

```sh
brew install cmake pkg-config gtk+3 sdl2
```

Build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Running the macOS application bundle depends on your installed build tools
and package paths. Native macOS packaging is included in the CMake target,
but it is not an official prebuilt distribution.

### Core-only build

To build only the emulator library, without GTK or SDL2:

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

The core-only build still requires a C11 C compiler and C++17 C++ compiler.

## Running

Open a ROM from the GTK interface:

```sh
./build/bin/nanones
```

Choose **File > Open ROM...** or pass a ROM path on the command line:

```sh
./build/bin/nanones game.nes
```

Supported command-line options:

```text
--region <ntsc|pal|dendy>  Force the emulated region
--crt                      Enable the CRT filter
--volume <0-150>           Set audio volume percentage
--speed <0.5|1|2|3|4>      Set emulation speed
--help                     Show help
```

Examples:

```sh
./build/bin/nanones game.nes --region pal
./build/bin/nanones game.nes --crt --volume 120
./build/bin/nanones game.nes --speed 2
```

Use `--` before a ROM filename if it should be treated as a positional
argument rather than an option.

## Controls

### Default keyboard controls

| Button | Player 1    | Player 2 |
| ------ | ----------- | -------- |
| A      | Q           | A        |
| B      | W           | S        |
| Select | I           | J        |
| Start  | O           | K        |
| Up     | Arrow Up    | F        |
| Down   | Arrow Down  | V        |
| Left   | Arrow Left  | C        |
| Right  | Arrow Right | B        |

Controls are remappable in **Preferences > Controls**.

| Shortcut | Action           |
| -------- | ---------------- |
| Space    | Pause or resume  |
| F5       | Soft reset       |
| F6       | Hard reset       |
| Escape   | Leave fullscreen |

Key mappings are stored in:

- Linux: `~/.config/nes-gtk/keymap.ini`
- macOS: `~/Library/Application Support/nes-gtk/keymap.ini` when that is the
  process's resolved user config directory
- Windows: `%LOCALAPPDATA%\nes-gtk\keymap.ini`

The application uses GLib's user configuration directory rather than a
hard-coded platform path.

## Battery saves

Use **File > Import battery save...** and **File > Export battery save...**.

The save buffer is the cartridge's PRG nonvolatile RAM followed by its CHR
nonvolatile RAM. Imported data must exactly match the loaded cartridge's save
size. Keep save files paired with their matching ROM.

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

`NesEmulator_load_game_data` takes a `NesROM` buffer and frees `rom.data`
after attempting to load it. Callers must therefore not free or reuse that
buffer themselves.

Notable API functions:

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

For save data, get the exact size with
`NesEmulator_get_save_data_size`. A zero result means that the cartridge has
no battery-backed save area.

## Cartridge support

The cartridge parser supports iNES and NES 2.0 headers. Implemented mappers
are:

| Mapper number | Implementation |
| ------------- | -------------- |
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

- [nanones-gtk/main.c](nanones-gtk/main.c) - GTK desktop application and SDL2
  audio
- [nanones-core/emulator.c](nanones-core/emulator.c) and
  [nanones-core/emulator.h](nanones-core/emulator.h) - public emulator API
- [nanones-core/core/](nanones-core/core/) - CPU, PPU, APU, memory, cartridge,
  and mapper implementations
- [tests/nestest.c](tests/nestest.c) - CPU nestest reference test
- [tests/performance.c](tests/performance.c) - emulator performance probe
- [test-roms/](test-roms/) - diagnostic and test ROM collection
- [assets/](assets/) - application and test assets

## Tests

The repository includes test sources, but they are not registered as CTest
targets. To compile the standalone nestest utility with Clang:

```sh
clang -O3 -std=c23 tests/nestest.c nanones-core/core/cpu.c -I. -o nestest
./nestest
```

The nestest utility requires C23 `#embed` support and is intended to validate
CPU instruction behavior against the bundled reference log.

## License

nanoNES is distributed under the [MIT License](LICENSE).
