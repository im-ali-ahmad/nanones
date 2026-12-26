#ifndef NROM_CPP
#define NROM_CPP

#include "../../serializer.h"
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
    if (!data || !qty) {
      return;
    }

    *data = nullptr;
    *qty  = 0;

    Serial counter = serial_counter();
    serialize(counter);

    if (!counter.ok) {
      return;
    }

    u8 *buffer = static_cast<u8 *>(malloc(counter.pos));

    if (!buffer) {
      return;
    }

    Serial writer = serial_writer(buffer, counter.pos);
    serialize(writer);

    if (!serial_finish(&writer)) {
      free(buffer);
      return;
    }

    *data = buffer;
    *qty  = writer.pos;
  }

  bool load_save_data(u8 *data, size qty) override {
    if (!data) {
      return false;
    }

    Serial check = serial_reader(SERIAL_CHECK, data, qty);
    serialize(check);

    if (!serial_finish(&check)) {
      return false;
    }

    Serial loader = serial_reader(SERIAL_LOAD, data, qty);
    serialize(loader);

    if (!serial_finish(&loader)) {
      return false;
    }

    return true;
  }

private:
  void serialize(Serial &s) {
    u64 mask = serial_uint(&s, static_cast<u64>(prg_mask), 8);

    serial_require(
      &s,
      cart->prg.rom.qty != 0 && mask == static_cast<u64>(cart->prg.rom.qty - 1)
    );

    if (serial_commit(&s)) {
      prg_mask = static_cast<size_t>(mask);
    }
  }
};

#endif
