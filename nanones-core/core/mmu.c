#include "mmu.h"

#include "core/apu.h"

static const u8 powerup_palette[32] = {
  0x09, 0x01, 0x00, 0x01, 0x00, 0x02, 0x02, 0x0D, 0x08, 0x10, 0x08,
  0x24, 0x00, 0x00, 0x04, 0x2C, 0x09, 0x01, 0x34, 0x03, 0x00, 0x04,
  0x00, 0x14, 0x08, 0x3A, 0x00, 0x02, 0x00, 0x20, 0x2C, 0x08,
};

static void read_cpu_bus(GlobalMemory *m, u16 addr, u8 *val) {
  if (addr <= 0x1FFF) {
    *val = m->cpu_ram[addr & 0x7FF];
  } else if (addr <= 0x3FFF) {
    NesPPU_read_register(
      m->ppu, (addr - 0x2000) & 7, val, m->cartridge->region
    );
    Cartridge_read_cpu(m->cartridge, 0x2000 | (addr & 7), val);
  } else if (addr == 0x4015) {
    *val = (NesAPU_read_status(m->apu) & ~0x20) | (m->cpu->last_bus & 0x20);
  } else if (addr == 0x4016 || addr == 0x4017) {
    u8 i = addr - 0x4016;
    *val = (m->cpu->last_bus & 0xE0) | (m->controllers[i][1] & 1);
    if (m->controllers[i][2]) {
      *val = (m->cpu->last_bus & 0xE0) | (m->controllers[i][0] & 1);
    } else if (m->cpu->steps - m->last_joy_read_step[i] > 1) {
      m->controllers[i][1] = (m->controllers[i][1] >> 1) | 0x80;
    }
    m->last_joy_read_step[i] = m->cpu->steps;
  } else if (addr >= 0x4020) {
    Cartridge_read_cpu(m->cartridge, addr, val);
  }
}

static void write_cpu(GlobalMemory *m, u16 addr, const u8 val) {
  if (addr <= 0x1FFF) {
    m->cpu_ram[addr & 0x7FF] = val;
  } else if (addr <= 0x3FFF) {
    bool nmi_output = m->ppu->nmi_output;
    NesPPU_write_register(
      m->ppu, (addr - 0x2000) & 7, val, m->cartridge->region
    );
    Cartridge_write_cpu(m->cartridge, 0x2000 | (addr & 7), val);
    if (!nmi_output && m->ppu->nmi_output) {
      m->cpu->nmi_edge_deferred = true;
    }
  } else if (addr <= 0x4013) {
    NesAPU_write_register(m->apu, addr - 0x4000, val);
  } else if (addr == 0x4014) {
    m->oamdma_pending = true;
    m->oamdma_addr    = val << 8;
  } else if (addr == 0x4015) {
    NesAPU_write_status(m->apu, val);
  } else if (addr == 0x4016) {
    for (u8 i = 0; i < 2; i++) {
      u8 strobe = val & 1;
      if (m->controllers[i][2] && !strobe) {
        m->controllers[i][1] = m->controllers[i][0];
      }
      m->controllers[i][2] = strobe;
    }
  } else if (addr == 0x4017) {
    NesAPU_write_frame_counter(m->apu, val);
  } else if (addr >= 0x4020) {
    Cartridge_write_cpu(m->cartridge, addr, val);
  }
}

typedef enum DmcDmaState {
  DMC_DMA_IDLE = 0,
  DMC_DMA_DUMMY,
  DMC_DMA_READ,
} DmcDmaState;

void reset_dma(GlobalMemory *m) {
  if (!m) {
    return;
  }

  m->oamdma_pending = false;
  m->oamdma_active  = false;
  m->oamdma_addr    = 0;
  m->oamdma_index   = 0;
  m->oamdma_latch   = 0;

  if (m->apu) {
    m->apu->dmc.dma_pending = false;
    m->apu->dmc.dma_active  = false;
    m->apu->dmc.dma_ready   = false;
    m->apu->dmc.dma_delay   = 0;
  }

  if (m->cpu) {
    m->cpu->halted = false;
  }
}

static inline u8 dma_read_cycle(GlobalMemory *m, u16 addr) {
  read_cpu_bus(m, addr, &m->cpu->last_bus);
  NesCPU_clock_cycle(m->cpu);
  return m->cpu->last_bus;
}

static inline void dma_write_cycle(GlobalMemory *m, u16 addr, u8 val) {
  write_cpu(m, addr, val);
  NesCPU_clock_cycle(m->cpu);
}

static inline void update_dma_halted(GlobalMemory *m) {
  m->cpu->halted = m->oamdma_active || m->apu->dmc.dma_active;
}

static inline void execute_dmc_read_cycle(GlobalMemory *m) {
  read_cpu_bus(m, m->apu->dmc.dma_addr, &m->cpu->last_bus);
  m->apu->dmc.dma_val    = m->cpu->last_bus;
  m->apu->dmc.dma_ready  = true;
  m->apu->dmc.dma_active = false;
  update_dma_halted(m);
  NesCPU_clock_cycle(m->cpu);
}

static void finish_dmc_dma(GlobalMemory *m, u16 halt_addr) {
  m->apu->dmc.dma_pending = false;
  m->apu->dmc.dma_ready   = false;
  m->apu->dmc.dma_active  = true;
  update_dma_halted(m);

  dma_read_cycle(m, halt_addr);
  dma_read_cycle(m, halt_addr);

  if (!(m->cpu->bus_cycles & 1)) {
    dma_read_cycle(m, halt_addr);
  }

  execute_dmc_read_cycle(m);
}

static void finish_oam_dma(GlobalMemory *m, u16 halt_addr) {
  m->oamdma_pending = false;
  m->oamdma_active  = true;
  m->oamdma_index   = 0;
  update_dma_halted(m);

  DmcDmaState dmc_state       = DMC_DMA_IDLE;
  bool        oamdma_has_byte = false;

  if (m->apu->dmc.dma_pending) {
    m->apu->dmc.dma_pending = false;
    m->apu->dmc.dma_ready   = false;
    m->apu->dmc.dma_active  = true;
    dmc_state               = DMC_DMA_DUMMY;
    update_dma_halted(m);
  }

  dma_read_cycle(m, halt_addr);

  while (m->oamdma_index < 256 || m->apu->dmc.dma_pending ||
         dmc_state != DMC_DMA_IDLE) {
    bool is_get = (m->cpu->bus_cycles & 1) != 0;

    if (dmc_state == DMC_DMA_READ && is_get) {
      dmc_state = DMC_DMA_IDLE;
      execute_dmc_read_cycle(m);
      continue;
    }

    if (dmc_state == DMC_DMA_DUMMY) {
      dmc_state = DMC_DMA_READ;
    } else if (m->apu->dmc.dma_pending) {
      m->apu->dmc.dma_pending = false;
      m->apu->dmc.dma_ready   = false;
      m->apu->dmc.dma_active  = true;
      dmc_state               = DMC_DMA_DUMMY;
      update_dma_halted(m);
    }

    if (m->oamdma_index < 256) {
      if (is_get && !oamdma_has_byte) {
        m->oamdma_latch = dma_read_cycle(m, m->oamdma_addr);
        oamdma_has_byte = true;
      } else if (!is_get && oamdma_has_byte) {
        dma_write_cycle(m, 0x2004, m->oamdma_latch);
        m->oamdma_addr++;
        m->oamdma_index++;
        oamdma_has_byte = false;
      } else {
        dma_read_cycle(m, halt_addr);
      }
    } else {
      dma_read_cycle(m, halt_addr);
    }
  }

  m->oamdma_active = false;
  update_dma_halted(m);
}

static void service_dma(GlobalMemory *m, u16 halt_addr) {
  if (m->oamdma_pending) {
    finish_oam_dma(m, halt_addr);
  }

  while (m->apu->dmc.dma_pending) {
    finish_dmc_dma(m, halt_addr);
  }
}

static void read_cpu(GlobalMemory *m, u16 addr, u8 *val) {
  service_dma(m, addr);
  read_cpu_bus(m, addr, val);
}

static inline void tick_ppu(GlobalMemory *m) {
  bool nmi_output = m->ppu->nmi_output;
  NesPPU_tick(m->ppu, m->cartridge->region);

  if (!nmi_output && m->ppu->nmi_output) {
    m->cpu->nmi_edge_deferred = true;
  }
  m->cpu->nmi_line = m->ppu->nmi_output;

  if (m->ppu->frame_ready) {
    m->ppu->frame_ready = false;
    m->on_frame_ready(m->emulator, m->ppu->framebuffer);
  }
}

static void clock(GlobalMemory *m) {
  Cartridge_cpu_step(m->cartridge);
  NesAPU_tick(m->apu);

  f64 current_sample = NesAPU_generate_sample(m->apu);
  f64 remaining      = 1.0;
  f64 phase          = m->audio_accum;

  while (phase + remaining >= m->steps_per_sample) {
    remaining -= m->steps_per_sample - phase;
    f64 fraction = 1.0 - remaining;
    f64 sample   = m->audio_previous_sample +
                   (current_sample - m->audio_previous_sample) * fraction;
    m->on_audio_ready(m->emulator, sample);
    phase = 0.0;
  }

  m->audio_accum           = phase + remaining;
  m->audio_previous_sample = current_sample;

  tick_ppu(m);
  tick_ppu(m);
  tick_ppu(m);

  if (m->cartridge->region == PAL) {
    if (++m->ppu_bursts == 5) {
      tick_ppu(m);
      m->ppu_bursts = 0;
    }
  }

  m->cpu->irq_line = Cartridge_irqLine(m->cartridge) ||
                     m->apu->frame_counter.irq_pending ||
                     m->apu->dmc.irq_pending;
}

static u16 mirror_nt(u16 addr, NesMirroring mirror) {
  addr = (addr - 0x2000) & 0xFFF;

  switch (mirror) {
    case HORIZONTAL:
      return (addr & 0x800) ? (addr & 0x3FF) + 0x400 : addr & 0x3FF;
    case VERTICAL:
      return addr & 0x7FF;
    case FOURSCREEN:
      return addr;
    case SINGLE0:
      return addr & 0x3FF;
    case SINGLE1:
      return (addr & 0x3FF) + 0x400;
  }
}

static inline u8 mirror_pal(u16 addr) {
  addr = (addr - 0x3F00) & 0x1F;

  switch (addr) {
    case 0x10:
    case 0x14:
    case 0x18:
    case 0x1C:
      return addr - 0x10;

    default:
      return addr;
  }
}

static void read_ppu(GlobalMemory *m, u16 addr, u8 *val) {
  addr &= 0x3FFF;

  if (Cartridge_read_ppu(m->cartridge, addr, val))
    return;

  if (addr < 0x2000) {
    Cartridge_read_ppu(m->cartridge, addr, val);
  } else if (addr < 0x3F00) {
    *val = m->ppu_ram[mirror_nt(addr, m->cartridge->mirror)];
  } else {
    *val = m->ppu_pal[mirror_pal(addr)];
  }
}

static void write_ppu(GlobalMemory *m, u16 addr, const u8 val) {
  addr &= 0x3FFF;

  if (Cartridge_write_ppu(m->cartridge, addr, val))
    return;

  if (addr < 0x2000) {
    Cartridge_write_ppu(m->cartridge, addr, val);
  } else if (addr < 0x3F00) {
    m->ppu_ram[mirror_nt(addr, m->cartridge->mirror)] = val;
  } else {
    m->ppu_pal[mirror_pal(addr)] = val & 0x3F;
  }
}

GlobalMemory *GlobalMemory_new(
  struct MainEmulator *emu,
  u32                  audio_rate,
  AudioCallback        on_audio_ready,
  FrameCallback        on_frame_ready
) {
  if (!(emu && audio_rate && on_audio_ready && on_frame_ready)) {
    return NULL;
  }

  GlobalMemory *mem = (GlobalMemory *)calloc(1, sizeof(GlobalMemory));

  if (mem) {
    mem->cpu       = NesCPU_new(mem, read_cpu, write_cpu, clock);
    mem->ppu       = NesPPU_new(mem, read_ppu, write_ppu);
    mem->apu       = NesAPU_new(mem);
    mem->emulator  = emu;
    mem->cartridge = NULL;

    mem->audio_rate     = audio_rate;
    mem->on_audio_ready = on_audio_ready;
    mem->on_frame_ready = on_frame_ready;

    memcpy(mem->ppu_pal, powerup_palette, sizeof(powerup_palette));

    if (!(mem->cpu && mem->ppu && mem->apu)) {
      goto fail;
    }

    return mem;
  }

  goto fail;

fail:
  GlobalMemory_dump(mem);
  return NULL;
}

static inline bool validate_memory(GlobalMemory *m) {
  return m && m->cpu && m->ppu && m->apu && m->emulator;
}

void GlobalMemory_load_NesCartridge(GlobalMemory *mem, NesCartridge *cart) {
  if (validate_memory(mem) && cart && mem->audio_rate) {
    if (mem->cartridge && mem->cartridge != cart) {
      NesCartridge_dump(mem->cartridge);
    }

    mem->cartridge = cart;
    NesAPU_change_region(mem->apu, cart->region);
    reset_dma(mem);
    memset(mem->cpu_ram, 0, sizeof(mem->cpu_ram));
    memset(mem->ppu_ram, 0, sizeof(mem->ppu_ram));
    memcpy(mem->ppu_pal, powerup_palette, sizeof(powerup_palette));
    memset(mem->controllers, 0, sizeof(mem->controllers));
    memset(mem->last_joy_read_step, 0, sizeof(mem->last_joy_read_step));

    NesPPU_reset(mem->ppu);
    NesAPU_reset(mem->apu);

    NesCPU_power_on(mem->cpu);

    mem->audio_accum           = 0.0;
    mem->audio_previous_sample = 0.0;
    mem->ppu_bursts            = 0;

    f64 cpu_speed;
    switch (cart->region) {
      case NTSC:
        cpu_speed = 236250000.0 / 132.0;
        break;

      case PAL:
        cpu_speed = 26601712.5 / 16.0;
        break;

      case DENDY:
        cpu_speed = 26601712.5 / 15.0;
        break;
    }

    mem->steps_per_sample = cpu_speed / (f64)mem->audio_rate;
  }
}

bool GlobalMemory_soft_reset(GlobalMemory *mem) {
  if (!validate_memory(mem) || !mem->cartridge) {
    return false;
  }

  reset_dma(mem);
  NesCPU_reset(mem->cpu);
  NesAPU_soft_reset(mem->apu);
  return true;
}

bool GlobalMemory_hard_reset(GlobalMemory *mem) {
  if (
    !validate_memory(mem) || !mem->cartridge ||
    !NesCartridge_reset_mapper(mem->cartridge)
  ) {
    return false;
  }

  memset(mem->cpu_ram, 0, sizeof(mem->cpu_ram));
  memset(mem->ppu_ram, 0, sizeof(mem->ppu_ram));
  memcpy(mem->ppu_pal, powerup_palette, sizeof(powerup_palette));
  memset(mem->controllers, 0, sizeof(mem->controllers));
  memset(mem->last_joy_read_step, 0, sizeof(mem->last_joy_read_step));
  reset_dma(mem);
  if (mem->cartridge->prg.ram.content) {
    memset(mem->cartridge->prg.ram.content, 0, mem->cartridge->prg.ram.qty);
  }
  if (mem->cartridge->chr.ram.content) {
    memset(mem->cartridge->chr.ram.content, 0, mem->cartridge->chr.ram.qty);
  }

  NesCPU_power_on(mem->cpu);
  NesPPU_reset(mem->ppu);
  NesAPU_reset(mem->apu);

  mem->audio_accum           = 0.0;
  mem->audio_previous_sample = 0.0;
  mem->ppu_bursts            = 0;
  return true;
}

bool GlobalMemory_unload_NesCartridge(GlobalMemory *mem) {
  if (!validate_memory(mem)) {
    return false;
  }

  if (mem->cartridge) {
    NesCartridge_dump(mem->cartridge);
    mem->cartridge = NULL;
  }

  memset(mem->cpu_ram, 0, sizeof(mem->cpu_ram));
  memset(mem->ppu_ram, 0, sizeof(mem->ppu_ram));
  memcpy(mem->ppu_pal, powerup_palette, sizeof(powerup_palette));
  memset(mem->controllers, 0, sizeof(mem->controllers));
  memset(mem->last_joy_read_step, 0, sizeof(mem->last_joy_read_step));
  reset_dma(mem);

  NesCPU_power_on(mem->cpu);
  NesPPU_reset(mem->ppu);
  NesAPU_reset(mem->apu);

  mem->audio_accum           = 0.0;
  mem->audio_previous_sample = 0.0;
  mem->steps_per_sample      = 0.0;
  mem->ppu_bursts            = 0;
  return true;
}

void GlobalMemory_dump(GlobalMemory *mem) {
  if (mem) {
    if (mem->cartridge) {
      NesCartridge_dump(mem->cartridge);
      mem->cartridge = NULL;
    }

    if (mem->cpu) {
      free(mem->cpu);
      mem->cpu = NULL;
    }

    if (mem->ppu) {
      free(mem->ppu);
      mem->ppu = NULL;
    }

    if (mem->apu) {
      free(mem->apu);
      mem->apu = NULL;
    }

    mem->emulator       = NULL;
    mem->on_audio_ready = NULL;
    mem->on_frame_ready = NULL;
    mem->audio_rate     = 0;
    free(mem);
  }
}

void GlobalMemory_run(GlobalMemory *mem) {
  if (validate_memory(mem) && mem->cartridge) {
    NesCPU_execute(mem->cpu);
  }
}

void GLobalMemory_get_save_data(GlobalMemory *mem, u8 **data, size *qty) {
  size base_size =
    8 + sizeof(NesCPU) + sizeof(NesPPU) + sizeof(NesAPU) + sizeof(GlobalMemory);
  u8 base_data[base_size];

  base_data[0] = 'n';
  base_data[1] = 'a';
  base_data[2] = 'n';
  base_data[3] = 'o';
  base_data[4] = 'N';
  base_data[5] = 'E';
  base_data[6] = 'S';
  base_data[7] = 0x1A;
  size i       = 8;

  {
    i += 56;

    for (u16 x = 0; x < 0x800; x++) {
      base_data[i++] = mem->cpu_ram[x];
    }

    for (u16 x = 0; x < 0x1000; x++) {
      base_data[i++] = mem->ppu_ram[x];
    }

    for (u8 x = 0; x < 0x20; x++) {
      base_data[i++] = mem->ppu_pal[x];
    }

    base_data[i++] = mem->last_joy_read_step[0];
    base_data[i++] = mem->last_joy_read_step[1];

    load_f64(base_data, &i, mem->audio_accum);
    load_f64(base_data, &i, mem->audio_previous_sample);
    load_f64(base_data, &i, mem->steps_per_sample);

    load_16_bit(base_data, &i, mem->oamdma_addr);
    load_16_bit(base_data, &i, mem->oamdma_index);

    load_32_bit(base_data, &i, mem->audio_rate);
    base_data[i++] = mem->oamdma_latch;
    base_data[i++] = mem->ppu_bursts;

    for (u8 x = 0; x < 2; x++) {
      for (u8 y = 0; y < 3; y++) {
        base_data[i++] = mem->controllers[x][y];
      }
    }

    base_data[i++] = byte(
      mem->oamdma_pending,
      mem->oamdma_active,
      false,
      false,
      false,
      false,
      false,
      false
    );

    i += 7;
  }

  {
    load_64_bit(base_data, &i, mem->cpu->steps);
    load_64_bit(base_data, &i, mem->cpu->bus_cycles);

    i += 32;

    load_16_bit(base_data, &i, mem->cpu->pc);

    base_data[i++] = mem->cpu->sp;
    base_data[i++] = mem->cpu->a;
    base_data[i++] = mem->cpu->x;
    base_data[i++] = mem->cpu->y;
    base_data[i++] = mem->cpu->p;

    base_data[i++] = 0;
    base_data[i++] = byte(
      mem->cpu->jammed,
      mem->cpu->halted,
      mem->cpu->nmi_line,
      mem->cpu->nmi_previous,
      mem->cpu->nmi_edge_detected,
      mem->cpu->nmi_edge_deferred,
      mem->cpu->nmi_pending,
      mem->cpu->irq_line_sampled
    );

    base_data[i++] = byte(
      mem->cpu->irq_detector_pending,
      mem->cpu->irq_sampled,
      mem->cpu->irq_line,
      mem->cpu->interrupt_pending,
      mem->cpu->reset_pending,
      false,
      false,
      false
    );

    i += 6;
  }

  {
    for (size x = 0; x < 256; x++) {
      base_data[i++] = mem->ppu->primary_oam[x];
    }

    for (size x = 0; x < 32; x++) {
      base_data[i++] = mem->ppu->secondary_oam[x];
    }

    load_64_bit(base_data, &i, mem->ppu->steps);
    load_64_bit(base_data, &i, mem->ppu->last_2007_read_step);
    load_64_bit(base_data, &i, mem->ppu->first_2007_bus_step);

    i += 24;

    for (size x = 0; x < 61440; x++) {
      base_data[i++] = mem->ppu->framebuffer[x];
    }

    load_16_bit(base_data, &i, mem->ppu->dot);
    load_16_bit(base_data, &i, mem->ppu->scanline);
    load_16_bit(base_data, &i, mem->ppu->address_bus);

    base_data[i++] = mem->ppu->last_bus;
    base_data[i++] = mem->ppu->last_bus_ppu;

    base_data[i++] = mem->ppu->control;
    base_data[i++] = mem->ppu->mask;
    base_data[i++] = mem->ppu->status;
    base_data[i++] = mem->ppu->oam_addr;
    base_data[i++] = mem->ppu->oam_data;

    base_data[i++] = mem->ppu->fine_x;
    base_data[i++] = mem->ppu->write_toggle;

    base_data[i++] = mem->ppu->read_buffer;

    load_16_bit(base_data, &i, mem->ppu->v);
    load_16_bit(base_data, &i, mem->ppu->t);

    load_16_bit(base_data, &i, mem->ppu->bg_pattern_shift_low);
    load_16_bit(base_data, &i, mem->ppu->bg_pattern_shift_high);
    load_16_bit(base_data, &i, mem->ppu->bg_attribute_shift_low);
    load_16_bit(base_data, &i, mem->ppu->bg_attribute_shift_high);

    base_data[i++] = mem->ppu->next_tile_id;
    base_data[i++] = mem->ppu->next_tile_attribute;
    base_data[i++] = mem->ppu->next_tile_pattern_low;
    base_data[i++] = mem->ppu->next_tile_pattern_high;

    base_data[i++] = mem->ppu->sprite_count;

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->sprite_indices[x];
    }

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->next_sprite_indices[x];
    }

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->sprite_pattern_low[x];
    }

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->sprite_pattern_high[x];
    }

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->sprite_x_counter[x];
    }

    for (size x = 0; x < 8; x++) {
      base_data[i++] = mem->ppu->sprite_attributes[x];
    }

    base_data[i++] = mem->ppu->eval_n;
    base_data[i++] = mem->ppu->eval_m;
    base_data[i++] = mem->ppu->eval_latch;
    base_data[i++] = mem->ppu->eval_sec_addr;
    base_data[i++] = mem->ppu->eval_sprite_count;

    base_data[i++] = mem->ppu->oam_bus;
    base_data[i++] = mem->ppu->oam_bus_decay;

    base_data[i++] = mem->ppu->sprite_fetch_y;
    base_data[i++] = mem->ppu->sprite_fetch_tile;
    base_data[i++] = mem->ppu->sprite_fetch_attributes;
    base_data[i++] = mem->ppu->sprite_fetch_x;
    base_data[i++] = mem->ppu->sprite_fetch_low;
    base_data[i++] = mem->ppu->sprite_fetch_high;

    load_16_bit(base_data, &i, mem->ppu->sprite_fetch_address);

    base_data[i++] = mem->ppu->bg_pixel;
    base_data[i++] = mem->ppu->bg_palette;

    base_data[i++] = mem->ppu->sprite_pixel;
    base_data[i++] = mem->ppu->sprite_palette;
    base_data[i++] = mem->ppu->sprite_priority;

    base_data[i++] = mem->ppu->nmi_delay;

    for (size x = 0; x < 8; x++) {
      load_32_bit(base_data, &i, mem->ppu->io_bus_decay[x]);
    }

    base_data[i++] = mem->ppu->last_2007_read_val;

    base_data[i++] = byte(
      mem->ppu->eval_copying,
      mem->ppu->eval_overflow_mode,
      mem->ppu->eval_done,
      mem->ppu->eval_sprite_zero,
      mem->ppu->sprite_zero_next,
      mem->ppu->suppress_vblank,
      mem->ppu->vblank,
      mem->ppu->sprite_zero_hit
    );

    base_data[i++] = byte(
      mem->ppu->sprite_overflow,
      mem->ppu->odd_frame,
      mem->ppu->rendering_enabled,
      mem->ppu->nmi_output,
      mem->ppu->nmi_occurred,
      mem->ppu->frame_ready,
      mem->ppu->odd_skip_pipe1,
      mem->ppu->odd_skip_pipe2
    );

    i += 5;
  }

  NesAPU_snapshot(mem->apu, base_data, &i);

  u8  *cart_data = NULL;
  size cart_size = 0;
  Cartridge_get_save_data(mem->cartridge, &cart_data, &cart_size);

  if (!cart_data)
    goto fail;

  *qty  = base_size + cart_size;
  *data = calloc(*qty, sizeof(u8));

  if (!*data)
    goto fail;

  i = 0;

  memcpy(*data + i, base_data, base_size);
  i += base_size;
  memcpy(*data + i, cart_data, cart_size);

  free(cart_data);
  return;

fail:
  *qty = 0;
  free(cart_data);
  *data = NULL;
}

bool GLobalMemory_load_save_data(GlobalMemory *mem, u8 *data, size qty) {
  if (!mem || !data)
    return false;

  size base_size =
    8 + sizeof(NesCPU) + sizeof(NesPPU) + sizeof(NesAPU) + sizeof(GlobalMemory);

  if (qty < base_size)
    return false;

  if (
    data[0] != 'n' || data[1] != 'a' || data[2] != 'n' || data[3] != 'o' ||
    data[4] != 'N' || data[5] != 'E' || data[6] != 'S' || data[7] != 0x1A
  ) {
    return false;
  }

  if (!Cartridge_load_save_data(
        mem->cartridge, data + base_size, qty - base_size
      )) {
    return false;
  }

  size i = 8;

  {
    i += 56;

    for (u16 x = 0; x < 0x800; x++) {
      mem->cpu_ram[x] = data[i++];
    }

    for (u16 x = 0; x < 0x1000; x++) {
      mem->ppu_ram[x] = data[i++];
    }

    for (u8 x = 0; x < 0x20; x++) {
      mem->ppu_pal[x] = data[i++];
    }

    mem->last_joy_read_step[0] = data[i++];
    mem->last_joy_read_step[1] = data[i++];

    mem->audio_accum           = unload_f64(data, &i);
    mem->audio_previous_sample = unload_f64(data, &i);
    mem->steps_per_sample      = unload_f64(data, &i);

    mem->oamdma_addr  = unload_16_bit(data, &i);
    mem->oamdma_index = unload_16_bit(data, &i);

    mem->audio_rate   = unload_32_bit(data, &i);
    mem->oamdma_latch = data[i++];
    mem->ppu_bursts   = data[i++];

    for (u8 x = 0; x < 2; x++) {
      for (u8 y = 0; y < 3; y++) {
        mem->controllers[x][y] = data[i++];
      }
    }

    u8 dma_flags        = data[i++];
    mem->oamdma_pending = get_bit(dma_flags, 0x80);
    mem->oamdma_active  = get_bit(dma_flags, 0x40);

    i += 7;
  }

  {
    mem->cpu->steps      = unload_64_bit(data, &i);
    mem->cpu->bus_cycles = unload_64_bit(data, &i);

    i += 32;

    mem->cpu->pc = unload_16_bit(data, &i);

    mem->cpu->sp = data[i++];
    mem->cpu->a  = data[i++];
    mem->cpu->x  = data[i++];
    mem->cpu->y  = data[i++];
    mem->cpu->p  = data[i++];

    i++;

    u8 cpu_flags1               = data[i++];
    mem->cpu->jammed            = get_bit(cpu_flags1, 0x80);
    mem->cpu->halted            = get_bit(cpu_flags1, 0x40);
    mem->cpu->nmi_line          = get_bit(cpu_flags1, 0x20);
    mem->cpu->nmi_previous      = get_bit(cpu_flags1, 0x10);
    mem->cpu->nmi_edge_detected = get_bit(cpu_flags1, 0x08);
    mem->cpu->nmi_edge_deferred = get_bit(cpu_flags1, 0x04);
    mem->cpu->nmi_pending       = get_bit(cpu_flags1, 0x02);
    mem->cpu->irq_line_sampled  = get_bit(cpu_flags1, 0x01);

    u8 cpu_flags2                  = data[i++];
    mem->cpu->irq_detector_pending = get_bit(cpu_flags2, 0x80);
    mem->cpu->irq_sampled          = get_bit(cpu_flags2, 0x40);
    mem->cpu->irq_line             = get_bit(cpu_flags2, 0x20);
    mem->cpu->interrupt_pending    = get_bit(cpu_flags2, 0x10);
    mem->cpu->reset_pending        = get_bit(cpu_flags2, 0x08);

    i += 6;
  }

  {
    for (size x = 0; x < 256; x++) {
      mem->ppu->primary_oam[x] = data[i++];
    }

    for (size x = 0; x < 32; x++) {
      mem->ppu->secondary_oam[x] = data[i++];
    }

    mem->ppu->steps               = unload_64_bit(data, &i);
    mem->ppu->last_2007_read_step = unload_64_bit(data, &i);
    mem->ppu->first_2007_bus_step = unload_64_bit(data, &i);

    i += 24;

    for (size x = 0; x < 61440; x++) {
      mem->ppu->framebuffer[x] = data[i++];
    }

    mem->ppu->dot         = unload_16_bit(data, &i);
    mem->ppu->scanline    = unload_16_bit(data, &i);
    mem->ppu->address_bus = unload_16_bit(data, &i);

    mem->ppu->last_bus     = data[i++];
    mem->ppu->last_bus_ppu = data[i++];

    mem->ppu->control  = data[i++];
    mem->ppu->mask     = data[i++];
    mem->ppu->status   = data[i++];
    mem->ppu->oam_addr = data[i++];
    mem->ppu->oam_data = data[i++];

    mem->ppu->fine_x       = data[i++];
    mem->ppu->write_toggle = data[i++];

    mem->ppu->read_buffer = data[i++];

    mem->ppu->v = unload_16_bit(data, &i);
    mem->ppu->t = unload_16_bit(data, &i);

    mem->ppu->bg_pattern_shift_low    = unload_16_bit(data, &i);
    mem->ppu->bg_pattern_shift_high   = unload_16_bit(data, &i);
    mem->ppu->bg_attribute_shift_low  = unload_16_bit(data, &i);
    mem->ppu->bg_attribute_shift_high = unload_16_bit(data, &i);

    mem->ppu->next_tile_id           = data[i++];
    mem->ppu->next_tile_attribute    = data[i++];
    mem->ppu->next_tile_pattern_low  = data[i++];
    mem->ppu->next_tile_pattern_high = data[i++];

    mem->ppu->sprite_count = data[i++];

    for (size x = 0; x < 8; x++) {
      mem->ppu->sprite_indices[x] = data[i++];
    }

    for (size x = 0; x < 8; x++) {
      mem->ppu->next_sprite_indices[x] = data[i++];
    }

    for (size x = 0; x < 8; x++) {
      mem->ppu->sprite_pattern_low[x] = data[i++];
    }

    for (size x = 0; x < 8; x++) {
      mem->ppu->sprite_pattern_high[x] = data[i++];
    }

    for (size x = 0; x < 8; x++) {
      mem->ppu->sprite_x_counter[x] = data[i++];
    }

    for (size x = 0; x < 8; x++) {
      mem->ppu->sprite_attributes[x] = data[i++];
    }

    mem->ppu->eval_n            = data[i++];
    mem->ppu->eval_m            = data[i++];
    mem->ppu->eval_latch        = data[i++];
    mem->ppu->eval_sec_addr     = data[i++];
    mem->ppu->eval_sprite_count = data[i++];

    mem->ppu->oam_bus       = data[i++];
    mem->ppu->oam_bus_decay = data[i++];

    mem->ppu->sprite_fetch_y          = data[i++];
    mem->ppu->sprite_fetch_tile       = data[i++];
    mem->ppu->sprite_fetch_attributes = data[i++];
    mem->ppu->sprite_fetch_x          = data[i++];
    mem->ppu->sprite_fetch_low        = data[i++];
    mem->ppu->sprite_fetch_high       = data[i++];

    mem->ppu->sprite_fetch_address = unload_16_bit(data, &i);

    mem->ppu->bg_pixel   = data[i++];
    mem->ppu->bg_palette = data[i++];

    mem->ppu->sprite_pixel    = data[i++];
    mem->ppu->sprite_palette  = data[i++];
    mem->ppu->sprite_priority = data[i++];

    mem->ppu->nmi_delay = data[i++];

    for (size x = 0; x < 8; x++) {
      mem->ppu->io_bus_decay[x] = unload_32_bit(data, &i);
    }

    mem->ppu->last_2007_read_val = data[i++];

    u8 ppu_flags1                = data[i++];
    mem->ppu->eval_copying       = get_bit(ppu_flags1, 0x80);
    mem->ppu->eval_overflow_mode = get_bit(ppu_flags1, 0x40);
    mem->ppu->eval_done          = get_bit(ppu_flags1, 0x20);
    mem->ppu->eval_sprite_zero   = get_bit(ppu_flags1, 0x10);
    mem->ppu->sprite_zero_next   = get_bit(ppu_flags1, 0x08);
    mem->ppu->suppress_vblank    = get_bit(ppu_flags1, 0x04);
    mem->ppu->vblank             = get_bit(ppu_flags1, 0x02);
    mem->ppu->sprite_zero_hit    = get_bit(ppu_flags1, 0x01);

    u8 ppu_flags2               = data[i++];
    mem->ppu->sprite_overflow   = get_bit(ppu_flags2, 0x80);
    mem->ppu->odd_frame         = get_bit(ppu_flags2, 0x40);
    mem->ppu->rendering_enabled = get_bit(ppu_flags2, 0x20);
    mem->ppu->nmi_output        = get_bit(ppu_flags2, 0x10);
    mem->ppu->nmi_occurred      = get_bit(ppu_flags2, 0x08);
    mem->ppu->frame_ready       = get_bit(ppu_flags2, 0x04);
    mem->ppu->odd_skip_pipe1    = get_bit(ppu_flags2, 0x02);
    mem->ppu->odd_skip_pipe2    = get_bit(ppu_flags2, 0x01);

    i += 5;
  }

  NesAPU_restore(mem->apu, data, &i);
  return true;
}
