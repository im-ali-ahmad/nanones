#include "controller.h"

void NesController_init(NesController *controller) {
  controller->buttons         = 0;
  controller->shift_register  = 0;
  controller->last_read_value = 0;
  controller->last_read_cycle = 0;
  controller->strobe          = false;
  controller->last_read_valid = false;
}

void NesController_set_buttons(NesController *controller, u8 buttons) {
  controller->buttons = buttons;
}

void NesController_read(NesController *controller, u64 cpu_cycle, u8 *val) {
  const u8 open_bus = *val;

  if (
    controller->last_read_valid &&
    (controller->last_read_cycle + 1 == cpu_cycle)
  ) {
    controller->last_read_cycle = cpu_cycle;
    *val = (open_bus & 0xA0) | 0x40 | controller->last_read_value;
    return;
  }

  u8 bit;

  if (controller->strobe) {
    bit = controller->buttons & 1;
  } else {
    bit                        = controller->shift_register & 1;
    controller->shift_register = (controller->shift_register >> 1) | 0x80;
  }

  controller->last_read_cycle = cpu_cycle;
  controller->last_read_value = bit;
  controller->last_read_valid = true;

  *val = (open_bus & 0xA0) | 0x40 | bit;
}

void NesController_write(NesController *controller, u8 val) {
  const bool strobe = val & 1;

  if (strobe || controller->strobe)
    controller->shift_register = controller->buttons;

  controller->strobe          = strobe;
  controller->last_read_valid = false;
}
