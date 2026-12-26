#ifndef APPLICATION_H
#define APPLICATION_H

#include "audio.hpp"
#include "emulator_runtime.hpp"
#include "renderer.hpp"

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdint>
#include <string>

#define NANONES_DESKTOP_VERSION "26.12.26-3"

class Application {
public:
  bool initialize();
  void run();
  void shutdown();
  bool load_rom(const char *path);
  void set_paused(bool value);
  void set_max_mode(bool value);
  void set_speed(float value);

  void process_event(const SDL_Event &event);
  void render_ui();
  void update_audio();
  void open_rom_dialog();
  void save_state_dialog();
  void load_state_dialog();
  void update_input(const SDL_Event &event);
  void update_title();

  bool slot_exists(int idx) const;
  bool save_to_slot(int idx);
  bool load_from_slot(int idx);

  SDL_Window       *window_       = nullptr;
  SDL_GLContext     gl_context_   = nullptr;
  SDL_AudioStream  *audio_stream_ = nullptr;
  Renderer          renderer_;
  EmulatorRuntime   runtime_;
  AudioOutput       audio_;
  bool              initialized_   = false;
  bool              running_       = true;
  bool              fullscreen_    = false;
  bool              show_settings_ = false;
  bool              show_about_    = false;
  bool              crt_enabled_   = false;
  bool              smooth_filter_ = false;
  bool              integer_scale_ = false;
  bool              muted_         = false;
  float             volume_        = 1.0f;
  float             speed_         = 1.0f;
  std::string       rom_path_;
  std::string       status_;
  uint64_t          fps_frames_      = 0;
  uint64_t          fps_last_frames_ = 0;
  double            fps_             = 0.0;
  uint64_t          fps_last_ticks_  = 0;
  int               mapper_          = -1;
  float             core_fps_        = 60.0988f;
  std::atomic<bool> audio_enabled_{true};
  bool              was_paused_before_dialog_ = false;
  SDL_Gamepad      *gamepads_[2]              = {nullptr, nullptr};
  int               gamepad_count_            = 0;
  const char       *color_filter_name_        = "Normal";

  void refresh_gamepads();
  void update_gamepads();
};

#endif
