#ifndef CNROM_CPP
#define CNROM_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class CNROM : public Mapper {
  size prg_mask;
  size chr_banks;
  u8   chr_bank = 0;
  bool bus_conflicts;

public:
  CNROM(NesCartridge *cartridge, u8 submapper)
      : Mapper(cartridge)
      , prg_mask(cartridge->prg.rom.qty - 1)
      , chr_banks(
          cartridge->chr.rom.qty > 0 ? cartridge->chr.rom.qty / 0x2000 : 1
        )
      , bus_conflicts(submapper != 1) {}

  ~CNROM() override = default;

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
    if (addr >= 0x8000) {
      u8 effective =
        bus_conflicts ? (val & cart->prg.rom.content[addr & prg_mask]) : val;

      chr_bank = static_cast<u8>(effective % chr_banks);
      return;
    }

    if (addr >= 0x6000) {
      write_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (cart->chr.rom.content) {
      size_t offset = static_cast<size_t>(chr_bank) * 0x2000 + addr;
      *val          = cart->chr.rom.content[offset % cart->chr.rom.qty];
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

    u8 *buffer = (u8 *)malloc(counter.pos);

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
    u64 mask      = serial_uint(&s, prg_mask, 8);
    u64 banks     = serial_uint(&s, chr_banks, 8);
    u8  bank      = serial_uint(&s, chr_bank, 1);
    u8  conflicts = serial_uint(&s, bus_conflicts ? 1 : 0, 1);

    serial_require(&s, cart->prg.rom.qty != 0 && mask == cart->prg.rom.qty - 1);

    serial_require(
      &s,
      chr_banks != 0 &&
        banks == static_cast<u64>(
                   cart->chr.rom.qty > 0 ? cart->chr.rom.qty / 0x2000 : 1
                 )
    );

    serial_require(&s, bank < chr_banks);
    serial_require(&s, conflicts == (bus_conflicts ? 1 : 0));

    if (serial_commit(&s)) {
      prg_mask      = mask;
      chr_banks     = banks;
      chr_bank      = bank;
      bus_conflicts = conflicts != 0;
    }
  }
};

#endif
