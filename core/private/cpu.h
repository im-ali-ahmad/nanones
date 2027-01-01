#ifndef CPU_H
#define CPU_H

#include "types.h"

typedef void (*ClockMemory)(GlobalMemory *memory);

typedef struct NesCPU {
  u64 steps;
  u64 bus_cycles;

  GlobalMemory *memory;
  ReadMemory    read;
  WriteMemory   write;
  ClockMemory   clock;

  u16 pc;
  u8  sp;
  u8  a;
  u8  x;
  u8  y;
  u8  p;

  u8  last_bus;
  u16 pending_read_addr;

  bool jammed;
  bool halted;
  bool rdy_line;
  bool pending_read;
  bool last_read_stalled;

  bool nmi_line;
  bool nmi_previous;
  bool nmi_edge_detected;
  bool nmi_edge_deferred;
  bool nmi_pending;
  bool irq_line_sampled;
  bool irq_detector_pending;
  bool irq_sampled;
  bool irq_line;
  bool interrupt_pending;
  bool reset_pending;
} NesCPU;

NesCPU *NesCPU_new(
  GlobalMemory *memory, ReadMemory read, WriteMemory write, ClockMemory clock
);
void NesCPU_power_on(NesCPU *cpu);
void NesCPU_reset(NesCPU *cpu);
void NesCPU_clock_cycle(NesCPU *cpu);
void NesCPU_execute(NesCPU *cpu);

#endif
