#include "../core/emulator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t frames;

static inline void on_audio(double s) {}
static inline void on_frame(uint32_t f[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]) {
  frames++;
}

int main(void) {
  uint8_t *rom_data = calloc(0x4010, sizeof(uint8_t));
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

  NesEmulator *emu    = NesEmulator_new(44100, on_audio, on_frame);
  double       fps[5] = {0.0, 0.0, 0.0, 0.0, 0.0};

  if (emu) {
    const char *error = NULL;
    NesEmulator_load_game_data(emu, (NesROM){rom_data, 0x4010}, &error);

    if (error) {
      printf("Cannot load test ROM: %s\n", error);
      NesEmulator_dump(emu);
      return 0;
    }

    printf("Warming up (5 seconds)...\n");
    time_t start = time(NULL);
    double diff  = 0.0;
    while (diff < 5.0) {
      NesEmulator_clock(emu);
      diff = difftime(time(NULL), start);
    }

    NesEmulator_soft_reset(emu);
    frames = 0;

    for (uint8_t times = 0; times < 5; times++) {
      start           = time(NULL);
      double duration = times == 4 ? 20.0 : 10.0;

      printf("Running performance test (%f seconds)...\n", duration);
      double diff = 0.0;
      while (diff < duration) {
        NesEmulator_clock(emu);
        diff = difftime(time(NULL), start);
      }

      double perf = (float)frames / diff;
      fps[times]  = perf;

      printf(
        "FRAMES: %lu    TIME: %f seconds    FPS: %f\n", frames, diff, perf
      );

      NesEmulator_soft_reset(emu);
      frames = 0;
    }

    double avg = (fps[0] + fps[1] + fps[2] + fps[3] + fps[4]) / 5.0;
    double sorted[5];

    memcpy(sorted, fps, sizeof(sorted));

    for (int i = 0; i < 5 - 1; i++) {
      for (int j = 0; j < 5 - i - 1; j++) {
        if (sorted[j] > sorted[j + 1]) {
          double temp   = sorted[j];
          sorted[j]     = sorted[j + 1];
          sorted[j + 1] = temp;
        }
      }
    }

    double median = sorted[2];

    printf("Average FPS: %f    Median: %f\n", avg, median);

    NesEmulator_dump(emu);
    return 0;
  }

  free(rom_data);
  printf("Cannot create emulator.\n");
  return 1;
}
