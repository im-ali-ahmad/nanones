#ifndef EMULATOR_H
#define EMULATOR_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

const uint16_t NES_FRAME_HEIGHT = 240;
const uint16_t NES_FRAME_WIDTH  = 256;

#define NANONES_CORE_VERSION "27.1.1-4"

typedef void OnFrameReady(uint32_t buffer[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]);
typedef void OnAudioReady(double sample);

typedef struct GlobalMemory GlobalMemory;

typedef struct NesROM {
  uint8_t *data;
  size_t   qty;
} NesROM;

typedef enum NesRegionType : uint8_t {
  REGION_NTSC,
  REGION_PAL,
  REGION_DENDY,
} NesRegionType;

typedef enum NesButton : uint8_t {
  BTN_A      = 0x01,
  BTN_B      = 0x02,
  BTN_SELECT = 0x04,
  BTN_START  = 0x08,
  BTN_UP     = 0x10,
  BTN_DOWN   = 0x20,
  BTN_LEFT   = 0x40,
  BTN_RIGHT  = 0x80,
} NesButton;

typedef struct MainEmulator {
  GlobalMemory *memory;
  OnAudioReady *on_audio_ready;
  OnFrameReady *on_frame_ready;
  double        FRAME_RATE;

  NesRegionType forced_region;
  bool          forced_region_given;

  double   extra_sample;
  uint64_t random_frame_count;
} NesEmulator;

NesEmulator *NesEmulator_new(
  uint32_t      audio_sample_rate,
  OnAudioReady *on_audio_ready,
  OnFrameReady *on_frame_ready
);

void NesEmulator_change_audio_rate(NesEmulator *emulator, uint32_t rate);

void NesEmulator_load_game_file(
  NesEmulator *emulator, char *filename, const char **error
);

void NesEmulator_load_game_data(
  NesEmulator *emulator, NesROM rom, const char **error
);

bool NesEmulator_soft_reset(NesEmulator *emulator);
bool NesEmulator_hard_reset(NesEmulator *emulator);
bool NesEmulator_unload(NesEmulator *emulator);
void NesEmulator_dump(NesEmulator *emulator);

double NesEmulator_get_frame_rate(NesEmulator *emulator);

void NesEmulator_get_save_data(
  NesEmulator *emulator, uint8_t **data, size_t *qty
);
bool NesEmulator_load_save_data(
  NesEmulator *emulator, uint8_t *data, size_t qty
);

void NesEmulator_set_button_state(
  NesEmulator *emulator, bool player_2, NesButton button, bool state
);

bool NesEmulator_get_button_state(
  NesEmulator *emulator, bool player_2, NesButton button
);

bool     NesEmulator_is_jammed(NesEmulator *emulator);
void     NesEmulator_clock(NesEmulator *emulator);
uint16_t NesEmulator_get_current_mapper(NesEmulator *emulator);

void NesEmulator_force_region(NesEmulator *emulator, NesRegionType region);

#ifdef __cplusplus
}
#endif

#endif
