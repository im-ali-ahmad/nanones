#ifndef VRC2A_CPP
#define VRC2A_CPP

#include "../../serializer.h"
#include "base_mapper.hpp"

class VRC2A : public Mapper {
  size prg_banks;
  size chr_banks;
  u8   submapper;
  u8   prg_bank[2] = {0, 1};
  u16  chr_bank[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  u8   latch_bit   = 0;

public:
  VRC2A(NesCartridge *cartridge, u8 submapper = 0)
      : Mapper(cartridge)
      , prg_banks(
          cartridge->prg.rom.qty > 0 ? cartridge->prg.rom.qty / 0x2000 : 1
        )
      , chr_banks(
          cartridge->chr.rom.qty > 0 ? cartridge->chr.rom.qty / 0x0400 : 1
        )
      , submapper(submapper) {}

  ~VRC2A() override = default;

  void read_cpu(u16 addr, u8 *val) override {
    if (addr >= 0x8000) {
      size_t bank;
      if (addr < 0xA000) {
        bank = prg_bank[0] % prg_banks;
      } else if (addr < 0xC000) {
        bank = prg_bank[1] % prg_banks;
      } else if (addr < 0xE000) {
        bank = (prg_banks >= 2) ? (prg_banks - 2) : 0;
      } else {
        bank = prg_banks - 1;
      }
      size_t offset = bank * 0x2000 + (addr & 0x1FFF);
      *val          = cart->prg.rom.content[offset % cart->prg.rom.qty];
      return;
    }

    if (addr >= 0x6000) {
      if (cart->prg.ram.content || cart->prg.nvram.content) {
        read_memory(cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val);
      } else if (submapper == 0 || submapper == 1) {
        *val = (*val & 0xFE) | (latch_bit & 1);
      }
    }
  }

  void write_cpu(u16 addr, u8 val) override {
    if (addr >= 0x6000 && addr < 0x8000) {
      if (cart->prg.ram.content || cart->prg.nvram.content) {
        write_memory(
          cart->prg.ram, cart->prg.nvram, addr - 0x6000, 0x2000, val
        );
      } else if (submapper == 0 || submapper == 1) {
        latch_bit = val & 1;
      }
      return;
    }

    if (addr < 0x8000) {
      return;
    }

    u16 a0 = (addr >> 1) & 1;
    u16 a1 = addr & 1;
    if (submapper == 2) {
      a0 = addr & 1;
      a1 = (addr >> 1) & 1;
    }
    u16 reg = (addr & 0xF000) | (a1 << 1) | a0;

    switch (reg) {
      case 0x8000:
      case 0x8001:
      case 0x8002:
      case 0x8003:
        prg_bank[0] = val & 0x1F;
        break;

      case 0x9000:
      case 0x9001:
      case 0x9002:
      case 0x9003:
        change_mirror((val & 1) ? HORIZONTAL : VERTICAL);
        break;

      case 0xA000:
      case 0xA001:
      case 0xA002:
      case 0xA003:
        prg_bank[1] = val & 0x1F;
        break;

      case 0xB000:
      case 0xB001:
      case 0xB002:
      case 0xB003:
      case 0xC000:
      case 0xC001:
      case 0xC002:
      case 0xC003:
      case 0xD000:
      case 0xD001:
      case 0xD002:
      case 0xD003:
      case 0xE000:
      case 0xE001:
      case 0xE002:
      case 0xE003: {
        u8 slot = (((reg >> 12) - 0xB) << 1) | ((reg >> 1) & 1);
        if (reg & 1) {
          chr_bank[slot] =
            (chr_bank[slot] & 0x000F) | (static_cast<u16>(val & 0x1F) << 4);
        } else {
          chr_bank[slot] = (chr_bank[slot] & 0x01F0) | (val & 0x0F);
        }
        break;
      }

      default:
        break;
    }
  }

  bool read_ppu(u16 addr, u8 *val) override {
    if (addr >= 0x2000)
      return false;

    if (cart->chr.rom.content) {
      u8     slot   = addr >> 10;
      u16    raw    = (submapper == 2) ? chr_bank[slot] : (chr_bank[slot] >> 1);
      size_t bank   = raw % chr_banks;
      size_t offset = bank * 0x0400 + (addr & 0x03FF);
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

private:
  void serialize(Serial &s) {
    u64 saved_prg_banks = prg_banks;
    u64 saved_chr_banks = chr_banks;
    u8  saved_submapper = submapper;

    serial_uint(&s, saved_prg_banks, 8);
    serial_uint(&s, saved_chr_banks, 8);
    serial_uint(&s, saved_submapper, 1);

    serial_require(&s, saved_prg_banks == prg_banks);
    serial_require(&s, saved_chr_banks == chr_banks);
    serial_require(&s, saved_submapper == submapper);

    for (u8 &bank : prg_bank) {
      serial_uint(&s, bank, 1);
      serial_require(&s, bank <= 0x1F);
    }

    for (u16 &bank : chr_bank) {
      serial_uint(&s, bank, 2);
      serial_require(&s, bank <= 0x01FF);
    }

    serial_uint(&s, latch_bit, 1);
    serial_require(&s, latch_bit <= 1);

    if (serial_commit(&s)) {
      change_mirror(cart->mirror);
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
