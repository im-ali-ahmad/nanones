#ifndef MMC3_CPP
#define MMC3_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class MMC3 : public Mapper {
  static constexpr size_t PRG_BANK_SIZE = 0x2000;
  static constexpr size_t CHR_BANK_SIZE = 0x0400;

  static constexpr size_t MMC6_RAM_SIZE  = 0x0400;
  static constexpr u8     IRQ_A12_FILTER = 3;

  u8 bank_select       = 0;
  u8 bank_registers[8] = {};

  u8 mirroring   = 0;
  u8 ram_protect = 0;

  u8 irq_latch   = 0;
  u8 irq_counter = 0;

  bool irq_reload  = false;
  bool irq_enabled = false;
  bool irq_pending = false;

  bool a12_high       = false;
  u8   a12_low_cycles = 0;

  size prg_bank_count;
  size chr_bank_count;
  size chr_memory_size;

  bool chr_is_ram;
  bool mmc6;
  u8   mmc6_ram[MMC6_RAM_SIZE] = {};

  size_t prg_offset(u16 addr) const {
    size_t bank = 0;
    size_t slot = (addr - 0x8000) / PRG_BANK_SIZE;

    size_t last        = prg_bank_count - 1;
    size_t second_last = prg_bank_count > 1 ? prg_bank_count - 2 : 0;

    if (!(bank_select & 0x40)) {
      switch (slot) {
        case 0:
          bank = bank_registers[6] & 0x3F;
          break;
        case 1:
          bank = bank_registers[7] & 0x3F;
          break;
        case 2:
          bank = second_last;
          break;
        default:
          bank = last;
          break;
      }
    } else {
      switch (slot) {
        case 0:
          bank = second_last;
          break;
        case 1:
          bank = bank_registers[7] & 0x3F;
          break;
        case 2:
          bank = bank_registers[6] & 0x3F;
          break;
        default:
          bank = last;
          break;
      }
    }

    return (bank % prg_bank_count) * PRG_BANK_SIZE +
           (addr & (PRG_BANK_SIZE - 1));
  }

  size_t chr_offset(u16 addr) const {
    size_t slot = (addr & 0x1FFF) / CHR_BANK_SIZE;

    if (bank_select & 0x80)
      slot ^= 4;

    size_t bank;

    if (slot < 2) {
      bank = (bank_registers[0] & 0xFE) + slot;
    } else if (slot < 4) {
      bank = (bank_registers[1] & 0xFE) + (slot - 2);
    } else {
      bank = bank_registers[slot - 2];
    }

    return (bank % chr_bank_count) * CHR_BANK_SIZE +
           (addr & (CHR_BANK_SIZE - 1));
  }

  void update_mirroring() {
    change_mirror(
      (mirroring & 1) ? NesMirroring::HORIZONTAL : NesMirroring::VERTICAL
    );
  }

  void clock_irq() {
    if (!irq_counter || irq_reload) {
      irq_counter = irq_latch;
    } else {
      --irq_counter;
    }

    irq_reload = false;

    if (!irq_counter && irq_enabled)
      irq_pending = true;
  }

  bool ram_read_enabled() const { return (ram_protect & 0x80) != 0; }

  bool ram_write_enabled() const {
    return ram_read_enabled() && !(ram_protect & 0x40);
  }

  void read_mmc6(u16 addr, u8 *val) {
    size_t offset = (addr - 0x7000) & (MMC6_RAM_SIZE - 1);
    bool   upper  = (offset & 0x0200) != 0;
    u8     enable = upper ? 0x80 : 0x20;

    if (!(bank_select & 0x20))
      return;

    if (!(ram_protect & enable)) {
      u8 other_enable = upper ? 0x20 : 0x80;
      if (ram_protect & other_enable)
        *val = 0x00;
      return;
    }

    read_memory(cart->prg.ram, cart->prg.nvram, offset, MMC6_RAM_SIZE, val);

    if (!cart->prg.ram.content && !cart->prg.nvram.content)
      *val = mmc6_ram[offset];
  }

  void write_mmc6(u16 addr, u8 val) {
    size_t offset = (addr - 0x7000) & (MMC6_RAM_SIZE - 1);
    bool   upper  = (offset & 0x0200) != 0;
    u8     enable = upper ? 0x40 : 0x10;

    if (!(bank_select & 0x20) || !(ram_protect & enable))
      return;

    if (cart->prg.ram.content || cart->prg.nvram.content) {
      write_memory(cart->prg.ram, cart->prg.nvram, offset, MMC6_RAM_SIZE, val);
    } else {
      mmc6_ram[offset] = val;
    }
  }

public:
  MMC3(NesCartridge *cartridge, u8 submapper)
      : Mapper(cartridge)
      , prg_bank_count(
          (cartridge->prg.rom.qty + PRG_BANK_SIZE - 1) / PRG_BANK_SIZE
        )
      , chr_memory_size(
          (cartridge->chr.rom.content && cartridge->chr.rom.qty)
            ? cartridge->chr.rom.qty
            : cartridge->chr.ram.qty + cartridge->chr.nvram.qty
        )
      , chr_is_ram(!(cartridge->chr.rom.content && cartridge->chr.rom.qty))
      , mmc6(submapper == 1) {
    if (!prg_bank_count)
      prg_bank_count = 1;

    chr_bank_count = (chr_memory_size + CHR_BANK_SIZE - 1) / CHR_BANK_SIZE;

    if (!chr_bank_count)
      chr_bank_count = 1;
  }

  ~MMC3() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      if (cart->prg.rom.content && cart->prg.rom.qty)
        *val = cart->prg.rom.content[prg_offset(addr) % cart->prg.rom.qty];

      return;
    }

    if (mmc6) {
      if (addr >= 0x7000)
        read_mmc6(addr, val);

      return;
    }

    if (addr >= 0x6000) {
      if (!ram_read_enabled())
        return;

      read_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x8000) {
      switch (addr & 0xE001) {
        case 0x8000:
          bank_select = val;
          break;

        case 0x8001:
          bank_registers[bank_select & 7] = val;
          break;

        case 0xA000:
          mirroring = val & 1;
          update_mirroring();
          break;

        case 0xA001:
          if (!mmc6 || (bank_select & 0x20))
            ram_protect = val;
          break;

        case 0xC000:
          irq_latch = val;
          break;

        case 0xC001:
          irq_counter = 0;
          irq_reload  = true;
          break;

        case 0xE000:
          irq_enabled = false;
          irq_pending = false;
          break;

        case 0xE001:
          irq_enabled = true;
          break;

        default:
          break;
      }

      return;
    }

    if (mmc6) {
      if (addr >= 0x7000)
        write_mmc6(addr, val);

      return;
    }

    if (addr >= 0x6000) {
      if (!ram_write_enabled())
        return;

      write_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (!chr_memory_size)
      return true;

    size_t offset = chr_offset(addr) % chr_memory_size;

    if (!chr_is_ram) {
      *val = cart->chr.rom.content[offset];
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
      cart->chr.ram,
      cart->chr.nvram,
      chr_offset(addr) % chr_memory_size,
      chr_memory_size,
      val
    );

    return true;
  }

  bool irqLine() override { return irq_pending; }

  void ppu_bus_tick(u16 addr) override {
    bool next_a12 = (addr & 0x1000) != 0;

    if (next_a12) {
      if (!a12_high && a12_low_cycles >= IRQ_A12_FILTER)
        clock_irq();

      a12_low_cycles = 0;
    }

    a12_high = next_a12;
  }

  void notifyScanline() override {}
  void latch(u8 val) override {}

  void cpu_step() override {
    if (!a12_high && a12_low_cycles < IRQ_A12_FILTER)
      ++a12_low_cycles;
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
    serial_uint(&s, bank_select, 1);

    for (size i = 0; i < 8; ++i)
      serial_uint(&s, bank_registers[i], 1);

    serial_uint(&s, mirroring, 1);
    serial_uint(&s, ram_protect, 1);

    serial_uint(&s, irq_latch, 1);
    serial_uint(&s, irq_counter, 1);

    u8 reload  = serial_uint(&s, irq_reload, 1);
    u8 enabled = serial_uint(&s, irq_enabled, 1);
    u8 pending = serial_uint(&s, irq_pending, 1);

    u8 high       = serial_uint(&s, a12_high, 1);
    u8 low_cycles = serial_uint(&s, a12_low_cycles, 1);

    u64 prg_count = serial_uint(&s, prg_bank_count, 8);
    u64 chr_count = serial_uint(&s, chr_bank_count, 8);
    u64 chr_size  = serial_uint(&s, chr_memory_size, 8);

    u8 chr_ram = serial_uint(&s, chr_is_ram, 1);
    u8 is_mmc6 = serial_uint(&s, mmc6, 1);

    for (size i = 0; i < MMC6_RAM_SIZE; ++i)
      serial_uint(&s, mmc6_ram[i], 1);

    size expected_prg_count =
      (cart->prg.rom.qty + PRG_BANK_SIZE - 1) / PRG_BANK_SIZE;

    size expected_chr_size = (cart->chr.rom.content && cart->chr.rom.qty)
                               ? cart->chr.rom.qty
                               : cart->chr.ram.qty + cart->chr.nvram.qty;

    size expected_chr_count =
      (expected_chr_size + CHR_BANK_SIZE - 1) / CHR_BANK_SIZE;

    if (!expected_prg_count)
      expected_prg_count = 1;

    if (!expected_chr_count)
      expected_chr_count = 1;

    serial_require(&s, prg_count == expected_prg_count);
    serial_require(&s, chr_count == expected_chr_count);
    serial_require(&s, chr_size == expected_chr_size);

    serial_require(
      &s, chr_ram == !(cart->chr.rom.content && cart->chr.rom.qty)
    );

    serial_require(&s, is_mmc6 == mmc6);
    serial_require(&s, mirroring <= 1);
    serial_require(&s, low_cycles <= IRQ_A12_FILTER);

    if (serial_commit(&s)) {
      irq_reload  = reload != 0;
      irq_enabled = enabled != 0;
      irq_pending = pending != 0;

      a12_high       = high != 0;
      a12_low_cycles = low_cycles;

      prg_bank_count  = prg_count;
      chr_bank_count  = chr_count;
      chr_memory_size = chr_size;

      chr_is_ram = chr_ram != 0;
      mmc6       = is_mmc6 != 0;
    }
  }
};

#endif
