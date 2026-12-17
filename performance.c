#include <nanones/emulator.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static u64 frames;

static inline void on_audio(f64 s) {}
static inline void on_frame(framebuffer f) {
  frames++;
}

int main(void) {
  u8 *rom_data = calloc(0x4010, sizeof(u8));
  if (!rom_data) {
    printf("Cannot create ROM data for test.\n");
    return 1;
  }

  rom_data[0] = 'N';
  rom_data[1] = 'E';
  rom_data[2] = 'S';
  rom_data[3] = 0x1A;
  rom_data[4] = 0x01;
  rom_data[5] = 0x00;
  rom_data[6] = 0x00;
  rom_data[7] = 0x00;

  rom_data[0x0010] = 0x4C;
  rom_data[0x0011] = 0x00;
  rom_data[0x0012] = 0x80;

  rom_data[0x400C] = 0x00;
  rom_data[0x400D] = 0x80;

  NesEmulator *emu = NesEmulator_new(44100, on_audio, on_frame);

  if (emu) {
    const char *error = NULL;
    NesEmulator_load_game_data(emu, (NesROM){rom_data, 0x4010}, &error);

    if (error) {
      printf("Cannot load test ROM: %s\n", error);
      NesEmulator_dump(emu);
      return 0;
    }

    for (u8 duration = 0; duration < 50; duration += 10) {
      time_t start = time(NULL);
      if (duration == 0)
        duration++;

      printf("Running performance test (%u second)...\n", duration);
      while (difftime(time(NULL), start) < duration) {
        NesEmulator_clock(emu);
      }

      printf(
        "FRAMES: %lu    FPS: %f\n", frames, (float)frames / (float)duration
      );

      NesEmulator_hard_reset(emu);

      if (duration == 1)
        duration--;

      frames = 0;
    }

    NesEmulator_dump(emu);
    return 0;
  }

  free(rom_data);
  printf("Cannot create emulator.\n");
  return 1;
}
