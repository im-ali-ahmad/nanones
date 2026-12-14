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

  u8 last_bus;

  bool jammed : 1;
  bool halted : 1;

  bool nmi_line : 1;
  bool nmi_previous : 1;
  bool nmi_edge_detected : 1;
  bool nmi_edge_deferred : 1;
  bool nmi_pending : 1;
  bool irq_line_sampled : 1;
  bool irq_detector_pending : 1;
  bool irq_sampled : 1;
  bool irq_line : 1;
  bool interrupt_pending : 1;
  bool reset_pending : 1;
} NesCPU;

NesCPU *NesCPU_new(
  GlobalMemory *memory, ReadMemory read, WriteMemory write, ClockMemory clock
);
void NesCPU_power_on(NesCPU *cpu);
void NesCPU_reset(NesCPU *cpu);
void NesCPU_clock_cycle(NesCPU *cpu);
void NesCPU_execute(NesCPU *cpu);

#endif
