#ifndef EMULATOR_RUNTIME_H
#define EMULATOR_RUNTIME_H

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <nanones/emulator.h>
#include <string>
#include <thread>
#include <vector>

enum ColorFilter : u8 {
  NORMAL_COLOR,
  RED_ONLY_COLOR,
  GREEN_ONLY_COLOR,
  BLUE_ONLY_COLOR,
};

class EmulatorRuntime {
public:
  static constexpr int Width      = 256;
  static constexpr int  Height     = 240;
  static constexpr int PixelCount = Width * Height;

  EmulatorRuntime();
  ~EmulatorRuntime();

  bool         initialize();
  bool         load_rom(const char *path, std::string &error);
  void         stop();
  void         set_paused(bool value);
  bool         paused() const;
  bool         loaded() const;
  void         set_max_mode(bool value);
  bool         max_mode() const;
  void         set_speed(float speed);
  f32          speed() const;
  void         set_audio_enabled(bool enabled);
  void         set_button(bool player_two, NesButton button, bool pressed);
  void         reset(bool hard);
  void         force_region(int region);
  bool         save_state(const char *path);
  bool         load_state(const char *path);
  void         copy_frame(uint32_t *destination);
  u64          frame_count() const;
  f64          frame_rate() const;
  u16          mapper() const;
  bool         jammed() const;
  NesEmulator *instance() const;

  static void audio_callback(f64 sample);
  static void frame_callback(framebuffer buffer);
  void        on_audio(f64 sample);
  void        on_frame(framebuffer buffer);
  void        worker();
  void        pace_frame();
  void        update_period();

  static EmulatorRuntime *active_;
  NesEmulator            *emulator_ = nullptr;
  std::thread             worker_;
  mutable std::mutex      core_mutex_;
  mutable std::mutex      frame_mutex_;
  std::vector<uint32_t>   frame_;
  std::atomic<bool>       running_{false};
  std::atomic<bool>       paused_{true};
  std::atomic<bool>       jammed_{false};
  std::atomic<bool>       loaded_{false};
  std::atomic<bool>       max_mode_{false};
  std::atomic<bool>       audio_enabled_{true};
  std::atomic<float>      speed_{1.0f};
  std::atomic<uint64_t>   frame_count_{0};
  std::atomic<int64_t>    frame_period_ns_{0};
  u64                     next_deadline_ns_ = 0;
  i8                      region_override_  = -1;
  char                    sha_of_rom_[65]{};

  ColorFilter color_filter_ = NORMAL_COLOR;
};

#endif
