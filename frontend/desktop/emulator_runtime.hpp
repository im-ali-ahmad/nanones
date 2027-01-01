#ifndef EMULATOR_RUNTIME_H
#define EMULATOR_RUNTIME_H

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <nanones>
#include <string>
#include <thread>
#include <vector>

enum ColorFilter : std::uint8_t {
  NORMAL_COLOR,
  RED_ONLY_COLOR,
  GREEN_ONLY_COLOR,
  BLUE_ONLY_COLOR,
};

class EmulatorRuntime {
public:
  static constexpr int Width      = 256;
  static constexpr int Height     = 240;
  static constexpr int PixelCount = Width * Height;

  EmulatorRuntime();
  ~EmulatorRuntime();

  bool          initialize();
  bool          load_rom(const char *path, std::string &error);
  void          stop();
  void          set_paused(bool value);
  bool          paused() const;
  bool          loaded() const;
  void          set_max_mode(bool value);
  bool          max_mode() const;
  void          set_speed(float speed);
  double        speed() const;
  void          set_audio_enabled(bool enabled);
  void          set_button(bool player_two, NesButton button, bool pressed);
  void          reset(bool hard);
  void          force_region(int region);
  bool          save_state(const char *path);
  bool          load_state(const char *path);
  void          copy_frame(uint32_t *destination);
  std::uint64_t frame_count() const;
  double        frame_rate() const;
  std::uint16_t mapper() const;
  bool          jammed() const;
  NesEmulator  *instance() const;

  static void audio_callback(double sample);
  static void
  frame_callback(std::uint32_t buffer[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]);

  void on_audio(double sample);
  void on_frame(std::uint32_t buffer[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]);
  void worker();
  void          start_worker();
  void pace_frame();
  void update_period();
  void reset_frame_deadline();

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
  std::atomic<int64_t>    next_deadline_ns_{0};
  std::mutex              pacing_mutex_;
  std::int8_t             region_override_  = -1;
  char                    sha_of_rom_[65]{};

  ColorFilter color_filter_ = NORMAL_COLOR;
};

#endif
