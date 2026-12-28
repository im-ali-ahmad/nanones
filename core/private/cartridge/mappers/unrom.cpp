#ifndef UNROM_CPP
#define UNROM_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class UNROM : public Mapper {
  size prg_bank_count;
  u8   bank_select;
  bool bus_conflicts;

public:
  UNROM(NesCartridge *cartridge, u8 submapper)
      : Mapper(cartridge)
      , prg_bank_count(cartridge->prg.rom.qty / 0x4000)
      , bank_select(0)
      , bus_conflicts(submapper == 2) {}

  ~UNROM() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      *val = read_prg(addr);
      return;
    }

    if (addr >= 0x6000) {
      read_memory(&cart->prg.ram, &cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x8000) {
      if (bus_conflicts) {
        val &= read_prg(addr);
      }

      bank_select = val;
      return;
    }

    if (addr >= 0x6000) {
      write_memory(
        &cart->prg.ram, &cart->prg.nvram, addr - 0x6000, 0x2000, val
      );
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000) {
      return false;
    }

    if (cart->chr.rom.content && cart->chr.rom.qty) {
      *val = cart->chr.rom.content[addr % cart->chr.rom.qty];
      return true;
    }

    read_memory(&cart->chr.ram, &cart->chr.nvram, addr, 0x2000, val);
    return true;
  }

  bool write_ppu(u16 addr, u8 val) override {
    if (addr >= 0x2000)
      return false;

    if (cart->chr.rom.content) {
      return true;
    }

    write_memory(&cart->chr.ram, &cart->chr.nvram, addr, 0x2000, val);
    return true;
  }

  bool irqLine() override { return false; }
  void notifyScanline() override {}
  void latch(u8 val) override {}
  void cpu_step() override {}

private:
  u8 read_prg(u16 addr) const {
    if (!prg_bank_count) {
      return 0xFF;
    }

    size_t bank =
      addr < 0xC000 ? bank_select % prg_bank_count : prg_bank_count - 1;

    size_t offset = bank * 0x4000 + (addr & 0x3FFF);

    return cart->prg.rom.content[offset];
  }

  static void
  read_memory(Memory *ram, Memory *nvram, size_t addr, size_t window, u8 *val) {
    size_t ram_size   = ram->content ? ram->qty : 0;
    size_t nvram_size = nvram->content ? nvram->qty : 0;
    size_t total      = ram_size + nvram_size;

    if (!total || !window) {
      return;
    }

    addr %= window;
    addr %= total;

    if (addr < ram_size) {
      *val = ram->content[addr];
    } else {
      *val = nvram->content[addr - ram_size];
    }
  }

  static void
  write_memory(Memory *ram, Memory *nvram, size_t addr, size_t window, u8 val) {
    size_t ram_size   = ram->content ? ram->qty : 0;
    size_t nvram_size = nvram->content ? nvram->qty : 0;
    size_t total      = ram_size + nvram_size;

    if (!total || !window) {
      return;
    }

    addr %= window;
    addr %= total;

    if (addr < ram_size) {
      ram->content[addr] = val;
    } else {
      nvram->content[addr - ram_size] = val;
    }
  }

  void serialize(Serial &s) {
    u64 saved_prg_bank_count = prg_bank_count;
    u8  saved_bank_select    = bank_select;
    u8  saved_bus_conflicts  = bus_conflicts;

    serial_uint(&s, saved_prg_bank_count, 8);
    serial_uint(&s, saved_bank_select, 1);
    serial_uint(&s, saved_bus_conflicts, 1);

    serial_require(&s, saved_prg_bank_count == prg_bank_count);
    serial_require(&s, saved_bus_conflicts == (u8)bus_conflicts);

    if (serial_commit(&s)) {
      bank_select = saved_bank_select;
    }
  }

  void get_save_data(u8 **data, size *qty) override {
    if (!data || !qty)
      return;

    *data = nullptr;
    *qty  = 0;

    Serial counter = serial_counter();
    serialize(counter);

    if (!counter.ok)
      return;

    u8 *buffer = (u8 *)malloc(counter.pos);

    if (!buffer)
      return;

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
    if (!data)
      return false;

    Serial check = serial_reader(SERIAL_CHECK, data, qty);
    serialize(check);

    if (!serial_finish(&check))
      return false;

    Serial loader = serial_reader(SERIAL_LOAD, data, qty);
    serialize(loader);

    return serial_finish(&loader);
  }
};

#endif
