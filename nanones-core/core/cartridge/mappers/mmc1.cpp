#ifndef MMC1_CPP
#define MMC1_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class MMC1 : public Mapper {
  u8 shift_register = 0x10;
  u8 control        = 0x0C;
  u8 chr_bank_0     = 0;
  u8 chr_bank_1     = 0;
  u8 prg_bank       = 0;

  u8 write_inhibit = 0;

  size prg_bank_count;
  size chr_bank_count;
  size prg_ram_bank_count;
  size chr_memory_size;
  size prg_ram_size;

  bool chr_is_ram;
  bool extended_prg;
  bool extended_ram;

  static constexpr size_t PRG_BANK_SIZE = 0x4000;
  static constexpr size_t CHR_BANK_SIZE = 0x1000;
  static constexpr size_t RAM_BANK_SIZE = 0x2000;

  size_t prg_outer_bank() const {
    return extended_prg ? ((chr_bank_0 >> 4) & 1) * 16 : 0;
  }

  size_t selected_prg_bank() const {
    return (prg_outer_bank() | (prg_bank & 0x0F)) % prg_bank_count;
  }

  size_t selected_ram_bank() const {
    if (!extended_ram || prg_ram_bank_count <= 1)
      return 0;

    return ((chr_bank_0 >> 2) & 3) % prg_ram_bank_count;
  }

  size_t selected_chr_bank(u16 addr) const {
    size_t bank;

    if (control & 0x10) {
      bank = addr < 0x1000 ? chr_bank_0 : chr_bank_1;
    } else {
      bank = (chr_bank_0 & 0x1E) + (addr >= 0x1000 ? 1 : 0);
    }

    if (extended_prg)
      bank &= 0x0F;

    return bank % chr_bank_count;
  }

  size_t chr_offset(u16 addr) const {
    return selected_chr_bank(addr) * CHR_BANK_SIZE + (addr & 0x0FFF);
  }

  size_t prg_offset(u16 addr) const {
    size_t bank = selected_prg_bank();

    switch ((control >> 2) & 3) {
      case 0:
      case 1:
        bank &= ~size_t(1);
        bank = (bank + (addr >= 0xC000 ? 1 : 0)) % prg_bank_count;
        break;

      case 2:
        bank = addr < 0xC000 ? prg_outer_bank() % prg_bank_count : bank;
        break;

      case 3:
        bank = addr < 0xC000
                 ? bank
                 : (prg_outer_bank() + prg_bank_count - 1) % prg_bank_count;
        break;
    }

    return bank * PRG_BANK_SIZE + (addr & 0x3FFF);
  }

  void update_mirroring() {
    switch (control & 3) {
      case 0:
        change_mirror(NesMirroring::SINGLE0);
        break;
      case 1:
        change_mirror(NesMirroring::SINGLE1);
        break;
      case 2:
        change_mirror(NesMirroring::VERTICAL);
        break;
      case 3:
        change_mirror(NesMirroring::HORIZONTAL);
        break;
    }
  }

  void write_register(u16 addr, u8 value) {
    if (value & 0x80) {
      shift_register = 0x10;
      control |= 0x0C;
      update_mirroring();
      return;
    }

    bool complete = shift_register & 1;

    shift_register >>= 1;
    shift_register |= (value & 1) << 4;

    if (!complete)
      return;

    u8 result = shift_register & 0x1F;

    switch ((addr >> 13) & 3) {
      case 0:
        control = result;
        update_mirroring();
        break;

      case 1:
        chr_bank_0 = result;
        break;

      case 2:
        chr_bank_1 = result;
        break;

      case 3:
        prg_bank = result;
        break;
    }

    shift_register = 0x10;
  }

  void read_prg_ram(u16 addr, u8 *val) {
    if (prg_bank & 0x10)
      return;

    if (!prg_ram_size)
      return;

    size_t offset = selected_ram_bank() * RAM_BANK_SIZE + (addr & 0x1FFF);

    offset %= prg_ram_size;

    read_memory(cart->prg.ram, cart->prg.nvram, offset, prg_ram_size, val);
  }

  void write_prg_ram(u16 addr, u8 val) {
    if (prg_bank & 0x10)
      return;

    if (!prg_ram_size)
      return;

    size_t offset = selected_ram_bank() * RAM_BANK_SIZE + (addr & 0x1FFF);

    offset %= prg_ram_size;

    write_memory(cart->prg.ram, cart->prg.nvram, offset, prg_ram_size, val);
  }

public:
  MMC1(NesCartridge *cartridge)
      : Mapper(cartridge)
      , prg_bank_count(cartridge->prg.rom.qty / PRG_BANK_SIZE)
      , chr_bank_count(
          ((cartridge->chr.rom.content && cartridge->chr.rom.qty)
             ? cartridge->chr.rom.qty
             : cartridge->chr.ram.qty + cartridge->chr.nvram.qty) /
          CHR_BANK_SIZE
        )
      , prg_ram_bank_count(
          (cartridge->prg.ram.content ? cartridge->prg.ram.qty : 0) +
          (cartridge->prg.nvram.content ? cartridge->prg.nvram.qty : 0)
        )
      , chr_memory_size(
          (cartridge->chr.rom.content && cartridge->chr.rom.qty)
            ? cartridge->chr.rom.qty
            : cartridge->chr.ram.qty + cartridge->chr.nvram.qty
        )
      , prg_ram_size(
          (cartridge->prg.ram.content ? cartridge->prg.ram.qty : 0) +
          (cartridge->prg.nvram.content ? cartridge->prg.nvram.qty : 0)
        )
      , chr_is_ram(!(cartridge->chr.rom.content && cartridge->chr.rom.qty))
      , extended_prg(cartridge->prg.rom.qty > 0x40000)
      , extended_ram(
          cartridge->prg.ram.qty + cartridge->prg.nvram.qty > 0x2000
        ) {
    if (!prg_bank_count)
      prg_bank_count = 1;

    if (!chr_bank_count)
      chr_bank_count = 1;

    prg_ram_bank_count = (prg_ram_size + RAM_BANK_SIZE - 1) / RAM_BANK_SIZE;

    if (!prg_ram_bank_count)
      prg_ram_bank_count = 1;

    update_mirroring();
  }

  ~MMC1() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      *val = cart->prg.rom.content[prg_offset(addr)];
      return;
    }

    if (addr >= 0x6000)
      read_prg_ram(addr, val);
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x8000) {
      if (write_inhibit) {
        write_inhibit = 0;
        return;
      }

      write_inhibit = 2;
      write_register(addr, val);
      return;
    }

    if (addr >= 0x6000)
      write_prg_ram(addr, val);
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (!chr_memory_size)
      return true;

    size_t offset = chr_offset(addr);

    if (!chr_is_ram) {
      *val = cart->chr.rom.content[offset % cart->chr.rom.qty];
      return true;
    }

    read_memory(cart->chr.ram, cart->chr.nvram, offset, chr_memory_size, val);
    return true;
  }

  bool write_ppu(u16 addr, u8 val) override {
    if (addr >= 0x2000)
      return false;

    if (!chr_is_ram || !chr_memory_size)
      return true;

    write_memory(
      cart->chr.ram, cart->chr.nvram, chr_offset(addr), chr_memory_size, val
    );
    return true;
  }

  bool irqLine() override { return false; }

  void notifyScanline() override {}

  void latch(u8 val) override {}

  void cpu_step() override {
    if (write_inhibit)
      write_inhibit--;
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

    if (!serial_finish(&loader))
      return false;

    update_mirroring();
    return true;
  }

private:
  void serialize(Serial &s) {
    u8 shift = serial_uint(&s, shift_register, 1);
    u8 ctrl  = serial_uint(&s, control, 1);
    u8 chr0  = serial_uint(&s, chr_bank_0, 1);
    u8 chr1  = serial_uint(&s, chr_bank_1, 1);
    u8 prg   = serial_uint(&s, prg_bank, 1);

    u8 inhibit = serial_uint(&s, write_inhibit, 1);

    u64 prg_count = serial_uint(&s, prg_bank_count, 8);
    u64 chr_count = serial_uint(&s, chr_bank_count, 8);
    u64 ram_count = serial_uint(&s, prg_ram_bank_count, 8);
    u64 chr_size  = serial_uint(&s, chr_memory_size, 8);
    u64 ram_size  = serial_uint(&s, prg_ram_size, 8);

    u8 chr_ram = serial_uint(&s, chr_is_ram, 1);
    u8 ext_prg = serial_uint(&s, extended_prg, 1);
    u8 ext_ram = serial_uint(&s, extended_ram, 1);

    serial_require(&s, shift & 0xE0);
    serial_require(&s, inhibit <= 2);

    serial_require(&s, prg_count == cart->prg.rom.qty / PRG_BANK_SIZE);

    size expected_chr_size = (cart->chr.rom.content && cart->chr.rom.qty)
                               ? cart->chr.rom.qty
                               : cart->chr.ram.qty + cart->chr.nvram.qty;

    size expected_ram_size =
      (cart->prg.ram.content ? cart->prg.ram.qty : 0) +
      (cart->prg.nvram.content ? cart->prg.nvram.qty : 0);

    size expected_chr_count = expected_chr_size / CHR_BANK_SIZE;
    size expected_ram_count =
      (expected_ram_size + RAM_BANK_SIZE - 1) / RAM_BANK_SIZE;

    if (!expected_chr_count)
      expected_chr_count = 1;

    if (!expected_ram_count)
      expected_ram_count = 1;

    serial_require(&s, chr_count == expected_chr_count);
    serial_require(&s, ram_count == expected_ram_count);
    serial_require(&s, chr_size == expected_chr_size);
    serial_require(&s, ram_size == expected_ram_size);

    serial_require(
      &s, chr_ram == !(cart->chr.rom.content && cart->chr.rom.qty)
    );
    serial_require(&s, ext_prg == (cart->prg.rom.qty > 0x40000));
    serial_require(&s, ext_ram == (expected_ram_size > RAM_BANK_SIZE));

    if (serial_commit(&s)) {
      shift_register = shift;
      control        = ctrl;
      chr_bank_0     = chr0;
      chr_bank_1     = chr1;
      prg_bank       = prg;
      write_inhibit  = inhibit;

      prg_bank_count     = prg_count;
      chr_bank_count     = chr_count;
      prg_ram_bank_count = ram_count;
      chr_memory_size    = chr_size;
      prg_ram_size       = ram_size;

      chr_is_ram   = chr_ram != 0;
      extended_prg = ext_prg != 0;
      extended_ram = ext_ram != 0;
    }
  }
};

#endif
