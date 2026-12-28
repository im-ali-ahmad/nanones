#ifndef MMU_H
#define MMU_H

#include "apu.h"
#include "cartridge/cartridge.h"
#include "cpu.h"
#include "io/controller.h"
#include "ppu.h"

struct MainEmulator;
typedef void (*AudioCallback)(struct MainEmulator *emu, f64 sample);
typedef void (*FrameCallback)(struct MainEmulator *emu, framebuffer frame);

typedef struct GlobalMemory {
  struct MainEmulator *emulator;

  NesCPU       *cpu;
  NesPPU       *ppu;
  NesAPU       *apu;
  NesCartridge *cartridge;

  AudioCallback on_audio_ready;
  FrameCallback on_frame_ready;

  u8 cpu_ram[0x800];
  u8 ppu_ram[0x1000];
  u8 ppu_pal[0x20];

  f64 audio_accum;
  f64 audio_previous_sample;
  f64 steps_per_sample;

  u16 oamdma_addr;
  u16 oamdma_index;

  u32 audio_rate;

  u8 oamdma_latch;
  u8 ppu_bursts;

  NesController controllers[2];

  bool oamdma_pending;
  bool oamdma_active;

  bool last_was_cpu_read_cycle;
} GlobalMemory;

GlobalMemory *GlobalMemory_new(
  struct MainEmulator *emulator,
  u32                  audio_rate,
  AudioCallback        on_audio_ready,
  FrameCallback        on_frame_ready
);

void GlobalMemory_load_NesCartridge(GlobalMemory *mem, NesCartridge *cart);
bool GlobalMemory_soft_reset(GlobalMemory *mem);
bool GlobalMemory_hard_reset(GlobalMemory *mem);
bool GlobalMemory_unload_NesCartridge(GlobalMemory *mem);
void GlobalMemory_dump(GlobalMemory *mem);
void GlobalMemory_run(GlobalMemory *mem);

void GLobalMemory_get_save_data(GlobalMemory *mem, u8 **data, size *qty);
bool GLobalMemory_load_save_data(GlobalMemory *mem, u8 *data, size qty);

#endif
