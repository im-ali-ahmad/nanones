#ifndef AXROM_CPP
#define AXROM_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class AxROM : public Mapper {
  static constexpr size_t PRG_BANK_SIZE = 0x8000;
  static constexpr size_t CHR_BANK_SIZE = 0x2000;
  static constexpr size_t PRG_RAM_SIZE  = 0x2000;

  size prg_bank_count;
  size chr_memory_size;

  u8 submapper;
  u8 prg_bank = 0;

  bool chr_is_ram : 1;

  void update_mirroring() {
    change_mirror(
      (prg_bank & 0x10) ? NesMirroring::SINGLE1 : NesMirroring::SINGLE0
    );
  }

  size_t prg_offset(u16 addr) const {
    return (prg_bank & 0x07) * PRG_BANK_SIZE + (addr - 0x8000);
  }

public:
  AxROM(NesCartridge *cartridge, u8 submapper)
      : Mapper(cartridge)
      , submapper(submapper)
      , prg_bank_count(cartridge->prg.rom.qty / PRG_BANK_SIZE)
      , chr_memory_size(
          (cartridge->chr.rom.content && cartridge->chr.rom.qty)
            ? cartridge->chr.rom.qty
            : cartridge->chr.ram.qty + cartridge->chr.nvram.qty
        )
      , chr_is_ram(!(cartridge->chr.rom.content && cartridge->chr.rom.qty)) {
    if (!prg_bank_count)
      prg_bank_count = 1;

    update_mirroring();
  }

  ~AxROM() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      *val = cart->prg.rom.content[prg_offset(addr) % cart->prg.rom.qty];
      return;
    }

    if (addr >= 0x6000) {
      read_memory(
        cart->prg.ram, cart->prg.nvram, addr - 0x6000, PRG_RAM_SIZE, val
      );
    }
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x8000) {
      if (submapper == 2 && cart->prg.rom.content) {
        val &= cart->prg.rom.content[prg_offset(addr) % cart->prg.rom.qty];
      }

      prg_bank = val & 0x17;
      update_mirroring();
      return;
    }

    if (addr >= 0x6000) {
      write_memory(
        cart->prg.ram, cart->prg.nvram, addr - 0x6000, PRG_RAM_SIZE, val
      );
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (!chr_memory_size)
      return true;

    if (!chr_is_ram) {
      *val = cart->chr.rom.content[addr % cart->chr.rom.qty];
      return true;
    }

    read_memory(cart->chr.ram, cart->chr.nvram, addr, chr_memory_size, val);
    return true;
  }

  bool write_ppu(u16 addr, u8 val) override {
    if (addr >= 0x2000)
      return false;

    if (!chr_is_ram || !chr_memory_size)
      return true;

    write_memory(cart->chr.ram, cart->chr.nvram, addr, chr_memory_size, val);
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

    if (!counter.ok || counter.pos == 0) {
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

    update_mirroring();
    return true;
  }

private:
  void serialize(Serial &s) {
    u64 bank = serial_uint(&s, prg_bank, 1);

    serial_require(&s, (bank & ~u64{0x17}) == 0);

    if (serial_commit(&s)) {
      prg_bank = static_cast<u8>(bank);
    }
  }
};

#endif
