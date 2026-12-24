#ifndef NROM_CPP
#define NROM_CPP

#include "base_mapper.hpp"

class NROM : public Mapper {
  size_t prg_mask;

public:
  NROM(NesCartridge *cartridge)
      : Mapper(cartridge)
      , prg_mask(cartridge->prg.rom.qty - 1) {}

  ~NROM() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      *val = cart->prg.rom.content[addr & prg_mask];
      return;
    }

    if (addr >= 0x6000) {
      read_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x6000 && addr < 0x8000) {
      write_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (cart->chr.rom.content) {
      *val = cart->chr.rom.content[addr % cart->chr.rom.qty];
      return true;
    }

    read_memory(cart->chr.ram, cart->chr.nvram, addr, 0x2000, val);
    return true;
  }

  bool write_ppu(u16 addr, u8 val) override {
    if (addr >= 0x2000)
      return false;

    if (cart->chr.rom.content)
      return true;

    write_memory(cart->chr.ram, cart->chr.nvram, addr, 0x2000, val);
    return true;
  }

  bool irqLine() override { return false; }
  void notifyScanline() override {}
  void latch(u8 val) override {}
  void cpu_step() override {}

  void get_save_data(u8 **data, size *qty) override {
    *qty   = 8;
    size i = 0;
    *data  = (u8 *)calloc(8, sizeof(u8));

    if (!*data)
      goto fail;
    load_64_bit(*data, &i, prg_mask);
    return;

  fail:
    *data = NULL;
    *qty  = 0;
  }

  bool load_save_data(u8 *data, size qty) override {
    if (!data || qty < 8)
      return false;

    size i   = 0;
    prg_mask = (size)unload_64_bit(data, &i);
    return true;
  }
};

#endif
