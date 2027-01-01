#include "mmu.h"

#include "apu.h"
#include "serializer.h"

#include <time.h>

static const u8 powerup_palette[32] = {
  0x09, 0x01, 0x00, 0x01, 0x00, 0x02, 0x02, 0x0D, 0x08, 0x10, 0x08,
  0x24, 0x00, 0x00, 0x04, 0x2C, 0x09, 0x01, 0x34, 0x03, 0x00, 0x04,
  0x00, 0x14, 0x08, 0x3A, 0x00, 0x02, 0x00, 0x20, 0x2C, 0x08,
};

static void read_cpu_bus(GlobalMemory *m, u16 addr, u8 *val) {
  const u8 open_bus = *val;

  if (addr <= 0x1FFF) {
    *val = m->cpu_ram[addr & 0x7FF];
  } else if (addr <= 0x3FFF) {
    NesPPU_read_register(
      m->ppu, (addr - 0x2000) & 7, val, m->cartridge->region
    );
    Cartridge_read_cpu(m->cartridge, 0x2000 | (addr & 7), val);
  } else if (addr == 0x4015) {
    *val = (NesAPU_read_status(m->apu) & 0xDF) | (open_bus & 0x20);
  } else if (addr == 0x4016 || addr == 0x4017) {
    NesController_read(&m->controllers[addr - 0x4016], m->cpu->steps, val);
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
    NesController_write(&m->controllers[0], val);
    NesController_write(&m->controllers[1], val);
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
    m->cpu->halted   = false;
    m->cpu->rdy_line = true;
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
  m->cpu->halted   = m->oamdma_active || m->apu->dmc.dma_active;
  m->cpu->rdy_line = !m->cpu->halted;
}

static inline void execute_dmc_read_cycle(GlobalMemory *m) {
  u16 dma_addr = m->apu->dmc.dma_addr;
  read_cpu_bus(m, dma_addr, &m->cpu->last_bus);

  u16 conflict_addr = 0x4000 | (dma_addr & 0x1F);
  if (conflict_addr == 0x4016 || conflict_addr == 0x4017) {
    u8 dummy = m->cpu->last_bus;
    NesController_read(
      &m->controllers[conflict_addr - 0x4016], m->cpu->steps, &dummy
    );
  }

  m->apu->dmc.dma_val   = m->cpu->last_bus;
  m->apu->dmc.dma_ready = true;
  NesCPU_clock_cycle(m->cpu);
  m->apu->dmc.dma_active = false;
  update_dma_halted(m);
}

static void finish_dmc_dma(GlobalMemory *m, u16 halt_addr) {
  m->apu->dmc.dma_pending = false;
  m->apu->dmc.dma_ready   = false;
  m->apu->dmc.dma_active  = true;
  update_dma_halted(m);

  dma_read_cycle(m, halt_addr);
  dma_read_cycle(m, halt_addr);

  if (m->cpu->bus_cycles & 1) {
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
    bool is_get = (m->cpu->bus_cycles & 1) == 0;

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
    m->on_frame_ready(m->emulator, m->ppu->frame);
  }
}

static void clock_mem(GlobalMemory *m) {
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
    bool greyscale = m->ppu->mask & 0x01;
    *val           = m->ppu_pal[mirror_pal(addr)] & (greyscale ? 0x30 : 0x3F);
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
    mem->cpu       = NesCPU_new(mem, read_cpu, write_cpu, clock_mem);
    mem->ppu       = NesPPU_new(mem, read_ppu, write_ppu);
    mem->apu       = NesAPU_new(mem);
    mem->emulator  = emu;
    mem->cartridge = NULL;

    mem->audio_rate     = audio_rate;
    mem->on_audio_ready = on_audio_ready;
    mem->on_frame_ready = on_frame_ready;

    memcpy(mem->ppu_pal, powerup_palette, sizeof(powerup_palette));

    for (u8 i = 0; i < 2; i++)
      NesController_init(&mem->controllers[i]);

    const u8 ram_state[4][2] = {
      {0x00, 0xFF},
      {0x00, 0x00},
      {0xFF, 0xFF},
      {0xF0, 0x0F},
    };

    u32 t = (u32)time(NULL) + 0x9E3779B9u;
    t     = (t ^ (t >> 13)) * 0x85EBCA6Bu;
    t     = (t ^ (t << 17)) * 0xC2B2AE35u;
    t     = t ^ (t >> 5);

    u8 pattern = t & 3;

    for (u16 x = 0; x < 0x800; x++) {
      u8 val = ram_state[pattern][x & 1];

      t ^= t << 13;
      t ^= t >> 17;
      t ^= t << 5;

      if ((t & 0x1F) == 0) {
        val ^= (1 << ((t >> 5) & 7));
      }

      mem->cpu_ram[x]         = val;
      mem->ppu_ram[x]         = val;
      mem->ppu_ram[x + 0x800] = val;
    }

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

#define SAVE_VERSION 4

static void serialize_header(Serial *s) {
  static const u8 magic[8] = {'n', 'a', 'n', 'o', 'N', 'E', 'S', 0x1A};

  for (size i = 0; i < sizeof(magic); i++) {
    serial_expect_u8(s, magic[i]);
  }

  serial_expect_u8(s, SAVE_VERSION);
}

static void serialize_mmu(Serial *s, GlobalMemory *m) {
  serial_bytes(s, m->cpu_ram, sizeof(m->cpu_ram));
  serial_bytes(s, m->ppu_ram, sizeof(m->ppu_ram));
  serial_bytes(s, m->ppu_pal, sizeof(m->ppu_pal));
  serial_bytes(s, m->controllers, sizeof(m->controllers));

  serial_f64(s, &m->audio_accum);
  serial_f64(s, &m->audio_previous_sample);

  serial_u16(s, &m->oamdma_addr);
  serial_u16_max(s, &m->oamdma_index, 256);
  serial_u8(s, &m->oamdma_latch);
  serial_u8_max(s, &m->ppu_bursts, 4);

  serial_bool(s, &m->oamdma_pending);
  serial_bool(s, &m->oamdma_active);

  for (u8 i = 0; i < 2; i++) {
    serial_u64(s, &m->controllers[i].last_read_cycle);
    serial_u8(s, &m->controllers[i].buttons);
    serial_u8(s, &m->controllers[i].shift_register);
    serial_u8(s, &m->controllers[i].last_read_value);
    serial_bool(s, &m->controllers[i].strobe);
    serial_bool(s, &m->controllers[i].last_read_valid);
  }
}

static void serialize_cpu(Serial *s, NesCPU *c) {
  serial_u64(s, &c->steps);
  serial_u64(s, &c->bus_cycles);

  serial_u16(s, &c->pc);
  serial_u8(s, &c->sp);
  serial_u8(s, &c->a);
  serial_u8(s, &c->x);
  serial_u8(s, &c->y);
  serial_u8(s, &c->p);
  serial_u8(s, &c->last_bus);
  serial_u16(s, &c->pending_read_addr);

  serial_bool(s, &c->jammed);
  serial_bool(s, &c->halted);
  serial_bool(s, &c->rdy_line);
  serial_bool(s, &c->pending_read);
  serial_bool(s, &c->last_read_stalled);
  serial_bool(s, &c->nmi_line);
  serial_bool(s, &c->nmi_previous);
  serial_bool(s, &c->nmi_edge_detected);
  serial_bool(s, &c->nmi_edge_deferred);
  serial_bool(s, &c->nmi_pending);
  serial_bool(s, &c->irq_line_sampled);
  serial_bool(s, &c->irq_detector_pending);
  serial_bool(s, &c->irq_sampled);
  serial_bool(s, &c->irq_line);
  serial_bool(s, &c->interrupt_pending);
  serial_bool(s, &c->reset_pending);
}

static void serialize_ppu(Serial *s, NesPPU *p) {
  serial_bytes(s, p->primary_oam, sizeof(p->primary_oam));
  serial_bytes(s, p->secondary_oam, sizeof(p->secondary_oam));

  serial_u64(s, &p->steps);
  serial_u64(s, &p->last_2007_read_step);
  serial_u64(s, &p->first_2007_bus_step);

  serial_bytes(s, p->frame, sizeof(p->frame));

  serial_u16_max(s, &p->dot, 340);
  serial_u16(s, &p->scanline);
  serial_u16(s, &p->address_bus);

  serial_u8(s, &p->last_bus);
  serial_u8(s, &p->last_bus_ppu);
  serial_u8(s, &p->control);
  serial_u8(s, &p->mask);
  serial_u8(s, &p->status);
  serial_u8(s, &p->oam_addr);
  serial_u8(s, &p->oam_data);
  serial_u8(s, &p->fine_x);
  serial_u8(s, &p->write_toggle);
  serial_u8(s, &p->read_buffer);

  serial_u16(s, &p->v);
  serial_u16(s, &p->t);
  serial_u16(s, &p->bg_pattern_shift_low);
  serial_u16(s, &p->bg_pattern_shift_high);
  serial_u16(s, &p->bg_attribute_shift_low);
  serial_u16(s, &p->bg_attribute_shift_high);

  serial_u8(s, &p->next_tile_id);
  serial_u8(s, &p->next_tile_attribute);
  serial_u8(s, &p->next_tile_pattern_low);
  serial_u8(s, &p->next_tile_pattern_high);
  serial_u8_max(s, &p->sprite_count, 8);

  serial_bytes(s, p->sprite_indices, sizeof(p->sprite_indices));
  serial_bytes(s, p->next_sprite_indices, sizeof(p->next_sprite_indices));
  serial_bytes(s, p->sprite_pattern_low, sizeof(p->sprite_pattern_low));
  serial_bytes(s, p->sprite_pattern_high, sizeof(p->sprite_pattern_high));
  serial_bytes(s, p->sprite_x_counter, sizeof(p->sprite_x_counter));
  serial_bytes(s, p->sprite_attributes, sizeof(p->sprite_attributes));

  serial_u8(s, &p->eval_n);
  serial_u8(s, &p->eval_m);
  serial_u8(s, &p->eval_latch);
  serial_u8(s, &p->eval_sec_addr);
  serial_u8(s, &p->eval_sprite_count);
  serial_u8(s, &p->oam_bus);
  serial_u8(s, &p->oam_bus_decay);

  serial_u8(s, &p->sprite_fetch_y);
  serial_u8(s, &p->sprite_fetch_tile);
  serial_u8(s, &p->sprite_fetch_attributes);
  serial_u8(s, &p->sprite_fetch_x);
  serial_u8(s, &p->sprite_fetch_low);
  serial_u8(s, &p->sprite_fetch_high);
  serial_u16(s, &p->sprite_fetch_address);

  serial_u8(s, &p->bg_pixel);
  serial_u8(s, &p->bg_palette);
  serial_u8(s, &p->sprite_pixel);
  serial_u8(s, &p->sprite_palette);
  serial_u8(s, &p->sprite_priority);
  serial_u8(s, &p->nmi_delay);

  for (size i = 0; i < 8; i++) {
    serial_u32(s, &p->io_bus_decay[i]);
  }

  serial_u8(s, &p->last_2007_read_val);

  serial_bool(s, &p->eval_copying);
  serial_bool(s, &p->eval_overflow_mode);
  serial_bool(s, &p->eval_done);
  serial_bool(s, &p->eval_sprite_zero);
  serial_bool(s, &p->sprite_zero_next);
  serial_bool(s, &p->suppress_vblank);
  serial_bool(s, &p->vblank);
  serial_bool(s, &p->sprite_zero_hit);
  serial_bool(s, &p->sprite_overflow);
  serial_bool(s, &p->odd_frame);
  serial_bool(s, &p->rendering_enabled);
  serial_bool(s, &p->nmi_output);
  serial_bool(s, &p->nmi_occurred);
  serial_bool(s, &p->frame_ready);
  serial_bool(s, &p->odd_skip_pipe1);
  serial_bool(s, &p->odd_skip_pipe2);
}

static void serialize_machine(Serial *s, GlobalMemory *m) {
  serialize_header(s);
  serialize_mmu(s, m);
  serialize_cpu(s, m->cpu);
  serialize_ppu(s, m->ppu);
  NesAPU_serialize(m->apu, s);
}

void GLobalMemory_get_save_data(GlobalMemory *mem, u8 **data, size *qty) {
  if (!data || !qty) {
    return;
  }

  *data = NULL;
  *qty  = 0;

  if (!validate_memory(mem) || !mem->cartridge) {
    return;
  }

  u8  *cart_data = NULL;
  size cart_qty  = 0;

  Cartridge_get_save_data(mem->cartridge, &cart_data, &cart_qty);

  if (!cart_data) {
    return;
  }

  Serial counter = serial_counter();
  serialize_machine(&counter, mem);

  if (!counter.ok || cart_qty > SIZE_MAX - counter.pos) {
    free(cart_data);
    return;
  }

  size total  = counter.pos + cart_qty;
  u8  *buffer = malloc(total);

  if (buffer) {
    Serial writer = serial_writer(buffer, total);

    serialize_machine(&writer, mem);
    serial_bytes(&writer, cart_data, cart_qty);

    if (serial_finish(&writer)) {
      *data = buffer;
      *qty  = total;
    } else {
      free(buffer);
    }
  }

  free(cart_data);
}

bool GLobalMemory_load_save_data(GlobalMemory *mem, u8 *data, size qty) {
  if (!validate_memory(mem) || !mem->cartridge || !data) {
    return false;
  }

  Serial check = serial_reader(SERIAL_CHECK, data, qty);

  serialize_machine(&check, mem);

  if (!check.ok || check.pos > qty) {
    return false;
  }

  if (!Cartridge_load_save_data(
        mem->cartridge, data + check.pos, qty - check.pos
      )) {
    return false;
  }

  Serial loader = serial_reader(SERIAL_LOAD, data, check.pos);

  serialize_machine(&loader, mem);

  if (!serial_finish(&loader)) {
    return false;
  }

  if (!(mem->audio_accum >= 0.0 && mem->audio_accum < mem->steps_per_sample)) {
    mem->audio_accum = 0.0;
  }

  return true;
}
