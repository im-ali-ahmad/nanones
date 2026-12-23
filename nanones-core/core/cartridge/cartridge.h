#ifndef CARTRIDGE_H
#define CARTRIDGE_H

#include "mapper.hpp"

typedef struct private_NesMemory {
  Memory rom;
  Memory ram;
  Memory nvram;
} private_NesMemory;

typedef struct NesCartridge {
  private_NesMemory prg;
  private_NesMemory chr;
  Memory            trainer;

  struct Mapper *mapper;

  NesMirroring mirror;
  NesMirroring initial_mirror;
  NesRegion    region;

  u16 mapper_id;
  u8  submapper_id;

  bool nes2 : 1;
  bool battery : 1;
  bool has_trainer : 1;
} NesCartridge;

NesCartridge *NesCartridge_build(Memory rom_data, const char **error);
void          NesCartridge_dump(NesCartridge *cartridge);
bool          NesCartridge_reset_mapper(NesCartridge *cartridge);

void Cartridge_read_cpu(NesCartridge *cartridge, u16 addr, u8 *val);
void Cartridge_write_cpu(NesCartridge *cartridge, u16 addr, u8 val);

bool Cartridge_read_ppu(NesCartridge *cartridge, u16 addr, u8 *val);
bool Cartridge_write_ppu(NesCartridge *cartridge, u16 addr, u8 val);
void Cartridge_ppu_bus_tick(NesCartridge *cartridge, u16 addr);

bool Cartridge_irqLine(NesCartridge *cartridge);
void Cartridge_notifyScanline(NesCartridge *cartridge);
void Cartridge_latch(NesCartridge *cartridge, u8 val);

void Cartridge_cpu_step(NesCartridge *cartridge);

void Cartridge_get_save_data(NesCartridge *cart, u8 **data, size *qty);
bool Cartridge_load_save_data(NesCartridge *cart, u8 *data, size qty);

#endif
