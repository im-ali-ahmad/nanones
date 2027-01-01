#include "emulator.h"

#include "private/mmu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline bool validate_emulator(NesEmulator *emu) {
  return emu && emu->memory && emu->memory->cpu && emu->memory->ppu &&
         emu->memory->emulator && emu->memory->on_audio_ready &&
         emu->memory->on_frame_ready && emu->memory->cpu->memory &&
         emu->memory->cpu->read && emu->memory->cpu->write &&
         emu->memory->cpu->clock && emu->memory->ppu->memory &&
         emu->memory->ppu->read && emu->memory->ppu->write &&
         emu->on_audio_ready && emu->on_frame_ready && emu->memory->apu &&
         emu->memory->apu->memory;
}

static inline bool validate_emulator_full(NesEmulator *emu) {
  return validate_emulator(emu) && emu->memory->cartridge;
}

static inline void set_error(const char **error, const char *message) {
  if (error) {
    *error = message;
  }
}

static inline void audioready(NesEmulator *emu, f64 sample) {
  emu->on_audio_ready(sample);
}

static inline void frameready(NesEmulator *emu, framebuffer buffer) {
  emu->on_frame_ready(buffer);
}

NesEmulator *NesEmulator_new(
  uint32_t      audio_sample_rate,
  OnAudioReady *on_audio_ready,
  OnFrameReady *on_frame_ready
) {
  if (!audio_sample_rate || !on_audio_ready || !on_frame_ready) {
    return NULL;
  }

  NesEmulator *emu = (NesEmulator *)calloc(1, sizeof(NesEmulator));

  if (emu) {
    emu->on_audio_ready = on_audio_ready;
    emu->on_frame_ready = on_frame_ready;

    emu->FRAME_RATE = 60.0;

    emu->memory =
      GlobalMemory_new(emu, audio_sample_rate, audioready, frameready);
    if (!validate_emulator(emu)) {
      goto fail;
    }
  }

  return emu;

fail:
  NesEmulator_dump(emu);
  return NULL;
}

void NesEmulator_set_button_state(
  NesEmulator *emu, bool player_2, NesButton button, bool state
) {
  if (validate_emulator_full(emu)) {
    if (state) {
      if (button == BTN_LEFT)
        NesEmulator_set_button_state(emu, player_2, BTN_RIGHT, false);

      if (button == BTN_RIGHT)
        NesEmulator_set_button_state(emu, player_2, BTN_LEFT, false);

      if (button == BTN_UP)
        NesEmulator_set_button_state(emu, player_2, BTN_DOWN, false);

      if (button == BTN_DOWN)
        NesEmulator_set_button_state(emu, player_2, BTN_UP, false);
    }

    uint8_t old = emu->memory->controllers[player_2 ? 1 : 0].buttons;
    emu->memory->controllers[player_2 ? 1 : 0].buttons =
      state ? old | button : old & ~button;
  }
}

bool NesEmulator_get_button_state(
  NesEmulator *emu, bool player_2, NesButton button
) {
  if (validate_emulator_full(emu)) {
    return (emu->memory->controllers[player_2 ? 1 : 0].buttons & button) != 0;
  }

  return false;
}

void NesEmulator_load_game_file(
  NesEmulator *emu, char *filename, const char **error
) {
  set_error(error, NULL);

  if (!validate_emulator(emu) || !filename) {
    set_error(error, "Invalid emulator or game file path.");
    return;
  }

  FILE *file = fopen(filename, "rb");

  if (!file) {
    set_error(error, "Failed to open game file.");
    return;
  }

  if (fseek(file, 0, SEEK_END) != 0) {
    set_error(error, "Failed to seek game file.");
    fclose(file);
    return;
  }

  long file_size = ftell(file);

  if (file_size < 0) {
    set_error(error, "Failed to determine game file size.");
    fclose(file);
    return;
  }

  if ((uintmax_t)file_size > SIZE_MAX) {
    set_error(error, "Game file is too large.");
    fclose(file);
    return;
  }

  if (fseek(file, 0, SEEK_SET) != 0) {
    set_error(error, "Failed to seek game file.");
    fclose(file);
    return;
  }

  uint8_t *data = malloc(file_size ? (size_t)file_size : 1);

  if (!data) {
    set_error(error, "Failed to allocate game file buffer.");
    fclose(file);
    return;
  }

  if (fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
    set_error(error, "Failed to read game file.");
    free(data);
    fclose(file);
    return;
  }

  fclose(file);
  NesEmulator_load_game_data(emu, (NesROM){data, (size_t)file_size}, error);
}

void NesEmulator_load_game_data(
  NesEmulator *emu, NesROM rom, const char **error
) {
  set_error(error, NULL);

  if (!validate_emulator(emu)) {
    set_error(error, "Invalid emulator.");
    free(rom.data);
    return;
  }

  NesCartridge *cartridge =
    NesCartridge_build((Memory){rom.data, rom.qty}, error);

  if (cartridge) {
    if (emu->forced_region_given) {
      switch (emu->forced_region) {
        case REGION_NTSC:
          cartridge->region = NTSC;
          break;

        case REGION_PAL:
          cartridge->region = PAL;
          break;

        case REGION_DENDY:
          cartridge->region = DENDY;
          break;
      }
    }

    GlobalMemory_load_NesCartridge(emu->memory, cartridge);

    switch (cartridge->region) {
      case NTSC:
        emu->FRAME_RATE = 60.0988138974;
        break;

      case PAL:
      case DENDY:
        emu->FRAME_RATE = 50.0069789082;
        break;
    }

  } else if (error && !*error) {
    set_error(error, "Failed to load game data.");
  }
}

bool NesEmulator_is_jammed(NesEmulator *emu) {
  return validate_emulator_full(emu) && emu->memory->cpu->jammed;
}

void NesEmulator_dump(NesEmulator *emu) {
  if (emu) {
    if (emu->memory) {
      GlobalMemory_dump(emu->memory);
      emu->memory = NULL;
    }

    emu->on_audio_ready = NULL;
    emu->on_frame_ready = NULL;
    free(emu);
  }
}

bool NesEmulator_soft_reset(NesEmulator *emu) {
  return validate_emulator_full(emu) && GlobalMemory_soft_reset(emu->memory);
}

bool NesEmulator_hard_reset(NesEmulator *emu) {
  return validate_emulator_full(emu) && GlobalMemory_hard_reset(emu->memory);
}

bool NesEmulator_unload(NesEmulator *emu) {
  if (!validate_emulator(emu)) {
    return false;
  }

  if (!GlobalMemory_unload_NesCartridge(emu->memory)) {
    return false;
  }

  emu->FRAME_RATE = 60.0;
  return true;
}

f64 NesEmulator_get_frame_rate(NesEmulator *emu) {
  return validate_emulator_full(emu) ? emu->FRAME_RATE : 0.0;
}

void NesEmulator_get_save_data(NesEmulator *emu, uint8_t **data, size_t *qty) {
  if (validate_emulator_full(emu))
    GLobalMemory_get_save_data(emu->memory, data, qty);
}

bool NesEmulator_load_save_data(NesEmulator *emu, uint8_t *data, size_t qty) {
  if (!validate_emulator_full(emu) || !data || qty < 8) {
    return false;
  }

  if (
    data[0] != 'n' || data[1] != 'a' || data[2] != 'n' || data[3] != 'o' ||
    data[4] != 'N' || data[5] != 'E' || data[6] != 'S' || data[7] != 0x1A
  )
    return false;

  return GLobalMemory_load_save_data(emu->memory, data, qty);
}

void NesEmulator_change_audio_rate(NesEmulator *emu, uint32_t rate) {
  if (validate_emulator(emu)) {
    emu->memory->audio_rate = rate;

    if (validate_emulator_full(emu)) {
      f64 cpu_speed;
      switch (emu->memory->cartridge->region) {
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

      emu->memory->steps_per_sample = cpu_speed / (f64)emu->memory->audio_rate;
    }
  }
}

void NesEmulator_clock(NesEmulator *emu) {
  if (validate_emulator_full(emu)) {
    GlobalMemory_run(emu->memory);
    return;
  }

  if (!validate_emulator(emu) || emu->FRAME_RATE <= 0.0) {
    return;
  }

  const double samples_per_frame =
    (double)emu->memory->audio_rate / emu->FRAME_RATE;
  const double   accumulated_samples = samples_per_frame + emu->extra_sample;
  const uint32_t sample_count        = (uint32_t)accumulated_samples;
  emu->extra_sample                  = accumulated_samples - sample_count;

  for (uint32_t i = 0; i < sample_count; i++) {
    emu->on_audio_ready(rand() / (f64)RAND_MAX * 2.0 - 1.0);
  }

  uint32_t frame[61440];
  for (size_t i = 0; i < 61440; i++) {
    frame[i] = COLOR_PALETTE_NTSC[rand() % 64];
  }

  emu->on_frame_ready(frame);
}

uint16_t NesEmulator_get_current_mapper(NesEmulator *emulator) {
  if (validate_emulator_full(emulator)) {
    return emulator->memory->cartridge->mapper_id;
  }

  return 0;
}

void NesEmulator_force_region(NesEmulator *emu, NesRegionType region) {
  if (
    validate_emulator(emu) &&
    (region == REGION_NTSC || region == REGION_PAL || region == REGION_DENDY)
  ) {
    emu->forced_region_given = true;
    emu->forced_region       = region;
  }
}
