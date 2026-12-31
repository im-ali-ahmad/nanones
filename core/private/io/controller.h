#ifndef CONTROLLER_H
#define CONTROLLER_H

#include "../types.h"

typedef struct NesController {
  u64 last_read_cycle;

  u8 buttons;
  u8 shift_register;
  u8 last_read_value;

  bool strobe;
  bool last_read_valid;
} NesController;

void NesController_init(NesController *controller);
void NesController_set_buttons(NesController *controller, u8 buttons);
void NesController_read(NesController *controller, u64 cpu_cycle, u8 *val);
void NesController_write(NesController *controller, u8 val);

#endif
