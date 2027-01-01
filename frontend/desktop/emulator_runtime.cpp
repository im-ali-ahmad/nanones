#include "emulator_runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <openssl/sha.h>

void sha256_hex(const std::uint8_t *data, size_t qty, char sha[65]) {
  std::uint8_t hash[SHA256_DIGEST_LENGTH];
  SHA256(data, qty, hash);

  for (size_t i = 0; i < SHA256_DIGEST_LENGTH; i++) {
    std::snprintf(sha + (i * 2), 3, "%02x", hash[i]);
  }
  sha[64] = '\0';
}

EmulatorRuntime *EmulatorRuntime::active_ = nullptr;

EmulatorRuntime::EmulatorRuntime()
    : frame_(PixelCount, 0xff000000u) {
  active_ = this;
  std::memset(sha_of_rom_, '0', 64);
  sha_of_rom_[64] = '\0';
}

EmulatorRuntime::~EmulatorRuntime() {
  stop();
  if (emulator_) {
    NesEmulator_unload(emulator_);
    emulator_ = nullptr;
  }
  if (active_ == this) {
    active_ = nullptr;
  }
}

bool EmulatorRuntime::initialize() {
  if (emulator_) {
    return true;
  }
  emulator_ = NesEmulator_new(48000, audio_callback, frame_callback);
  if (!emulator_) {
    return false;
  }
  start_worker();
  return true;
}

bool EmulatorRuntime::load_rom(const char *path, std::string &error) {
  if (!path || !*path || !initialize()) {
    error = "Could not initialize the emulator.";
    return false;
  }

  std::ifstream rom_file(path, std::ios::binary | std::ios::ate);
  if (!rom_file) {
    error = "Could not open the ROM file.";
    return false;
  }
  const auto rom_size = rom_file.tellg();
  if (rom_size <= 0) {
    error = "The ROM file is empty.";
    return false;
  }
  std::vector<std::uint8_t> rom_bytes(static_cast<size_t>(rom_size));
  rom_file.seekg(0);
  rom_file.read(reinterpret_cast<char *>(rom_bytes.data()), rom_size);
  if (!rom_file) {
    error = "Failed to read the ROM file.";
    return false;
  }

  NesROM rom_data{rom_bytes.data(), rom_bytes.size()};
  char   sha[65]{};
  sha256_hex(rom_bytes.data(), rom_bytes.size(), sha);
  sha[64] = '\0';

  stop();

  if (loaded_.load(std::memory_order_acquire)) {
    NesEmulator_unload(emulator_);
    loaded_.store(false, std::memory_order_release);
  }

  const char *core_error = nullptr;
  {
    std::lock_guard<std::mutex> lock(core_mutex_);
    if (region_override_ == 0) {
      NesEmulator_force_region(emulator_, REGION_NTSC);
    } else if (region_override_ == 1) {
      NesEmulator_force_region(emulator_, REGION_PAL);
    } else if (region_override_ == 2) {
      NesEmulator_force_region(emulator_, REGION_DENDY);
    } else {
      emulator_->forced_region_given = false;
    }

    NesEmulator_load_game_data(emulator_, rom_data, &core_error);
    if (!core_error) {
      NesEmulator_change_audio_rate(emulator_, 48000.0 * speed_.load());
    }
  }

  if (core_error) {
    error = core_error;
    start_worker();
    return false;
  }

  if (!std::isfinite(emulator_->FRAME_RATE) || emulator_->FRAME_RATE <= 0.0) {
    error = "The ROM reported an invalid frame rate.";
    NesEmulator_unload(emulator_);
    start_worker();
    return false;
  }

  std::memcpy(sha_of_rom_, sha, 65);
  frame_count_.store(0, std::memory_order_relaxed);
  reset_frame_deadline();
  update_period();
  loaded_.store(true, std::memory_order_release);
  start_worker();
  return true;
}

void EmulatorRuntime::start_worker() {
  update_period();
  paused_.store(false, std::memory_order_release);
  running_.store(true, std::memory_order_release);
  worker_ = std::thread(&EmulatorRuntime::worker, this);
}

void EmulatorRuntime::stop() {
  running_.store(false, std::memory_order_release);
  if (worker_.joinable()) {
    worker_.join();
  }
}

void EmulatorRuntime::set_paused(bool value) {
  paused_.store(value, std::memory_order_release);
  if (!value) {
    reset_frame_deadline();
  }
}

bool EmulatorRuntime::paused() const {
  return paused_.load(std::memory_order_acquire);
}

bool EmulatorRuntime::loaded() const {
  return loaded_.load(std::memory_order_acquire);
}

void EmulatorRuntime::set_max_mode(bool value) {
  max_mode_.store(value, std::memory_order_release);
  update_period();
  reset_frame_deadline();
}

bool EmulatorRuntime::max_mode() const {
  return max_mode_.load(std::memory_order_acquire);
}

void EmulatorRuntime::set_speed(float speed) {
  speed_.store(std::clamp(speed, 0.5f, 4.0f), std::memory_order_release);
  update_period();
  reset_frame_deadline();
  if (emulator_ && loaded()) {
    std::lock_guard<std::mutex> lock(core_mutex_);
    NesEmulator_change_audio_rate(emulator_, 48000.0 * speed_.load());
  }
}

double EmulatorRuntime::speed() const {
  return speed_.load(std::memory_order_acquire);
}

void EmulatorRuntime::set_audio_enabled(bool enabled) {
  audio_enabled_.store(enabled, std::memory_order_release);
}

void EmulatorRuntime::set_button(
  bool player_two, NesButton button, bool pressed
) {
  if (!emulator_ || !loaded()) {
    return;
  }
  std::lock_guard<std::mutex> lock(core_mutex_);
  NesEmulator_set_button_state(emulator_, player_two, button, pressed);
}

void EmulatorRuntime::reset(bool hard) {
  if (!emulator_ || !loaded()) {
    return;
  }
  std::lock_guard<std::mutex> lock(core_mutex_);
  if (hard) {
    NesEmulator_hard_reset(emulator_);
  } else {
    NesEmulator_soft_reset(emulator_);
  }
}

void EmulatorRuntime::force_region(int region) {
  region_override_ = region;
  if (!emulator_ || !loaded()) {
    return;
  }
  std::lock_guard<std::mutex> lock(core_mutex_);
  if (region == 0) {
    NesEmulator_force_region(emulator_, REGION_NTSC);
  } else if (region == 1) {
    NesEmulator_force_region(emulator_, REGION_PAL);
  } else if (region == 2) {
    NesEmulator_force_region(emulator_, REGION_DENDY);
  } else {
    emulator_->forced_region_given = false;
  }
}

bool EmulatorRuntime::save_state(const char *path) {
  if (!path || !loaded()) {
    return false;
  }

  std::uint8_t *data   = nullptr;
  size_t        amount = 0;

  {
    std::lock_guard<std::mutex> lock(core_mutex_);
    NesEmulator_get_save_data(emulator_, &data, &amount);
  }

  if (!data || amount == 0) {
    std::free(data);
    return false;
  }

  std::ofstream file(path, std::ios::binary);
  if (!file) {
    std::free(data);
    return false;
  }

  file.write(
    reinterpret_cast<const char *>(data), static_cast<std::streamsize>(amount)
  );
  std::free(data);

  if (!file) {
    return false;
  }

  reset_frame_deadline();
  return true;
}

bool EmulatorRuntime::load_state(const char *path) {
  if (!path || !loaded()) {
    return false;
  }

  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) {
    return false;
  }
  const auto length = file.tellg();
  if (length <= 0) {
    return false;
  }

  std::vector<std::uint8_t> data(static_cast<size_t>(length));
  file.seekg(0);
  file.read(reinterpret_cast<char *>(data.data()), length);
  if (!file) {
    return false;
  }

  std::lock_guard<std::mutex> lock(core_mutex_);
  const bool                  success =
    NesEmulator_load_save_data(emulator_, data.data(), data.size());
  reset_frame_deadline();
  return success;
}

void EmulatorRuntime::copy_frame(std::uint32_t *destination) {
  if (!destination) {
    return;
  }
  std::lock_guard<std::mutex> lock(frame_mutex_);
  std::memcpy(destination, frame_.data(), PixelCount * sizeof(std::uint32_t));
}

std::uint64_t EmulatorRuntime::frame_count() const {
  return frame_count_.load(std::memory_order_relaxed);
}

double EmulatorRuntime::frame_rate() const {
  return emulator_ ? emulator_->FRAME_RATE : 0.0;
}

std::uint16_t EmulatorRuntime::mapper() const {
  if (!emulator_ || !loaded()) {
    return -1;
  }
  std::lock_guard<std::mutex> lock(core_mutex_);
  return NesEmulator_get_current_mapper(emulator_);
}

bool EmulatorRuntime::jammed() const {
  if (!emulator_ || !loaded()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(core_mutex_);
  return NesEmulator_is_jammed(emulator_);
}

NesEmulator *EmulatorRuntime::instance() const {
  return emulator_;
}

void EmulatorRuntime::audio_callback(double sample) {
  if (active_) {
    active_->on_audio(sample);
  }
}

void EmulatorRuntime::frame_callback(
  std::uint32_t buffer[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]
) {
  if (active_) {
    if (active_->color_filter_ != NORMAL_COLOR) {
      if (active_->color_filter_ == RED_ONLY_COLOR) {
        for (std::uint16_t x = 0; x < 61440; x++)
          buffer[x] &= 0xFFFF0000;
      } else if (active_->color_filter_ == GREEN_ONLY_COLOR) {
        for (std::uint16_t x = 0; x < 61440; x++)
          buffer[x] &= 0xFF00FF00;
      } else if (active_->color_filter_ == BLUE_ONLY_COLOR) {
        for (std::uint16_t x = 0; x < 61440; x++)
          buffer[x] &= 0xFF0000FF;
      }
    }

    active_->on_frame(buffer);
  }
}

void EmulatorRuntime::on_audio(double sample) {
  if (!audio_enabled_.load(std::memory_order_relaxed)) {
    return;
  }
  extern void nanones_audio_push(float sample);
  nanones_audio_push(static_cast<float>(sample));
}

void EmulatorRuntime::on_frame(
  std::uint32_t buffer[NES_FRAME_HEIGHT * NES_FRAME_WIDTH]
) {
  if (buffer) {
    std::lock_guard<std::mutex> lock(frame_mutex_);
    std::memcpy(frame_.data(), buffer, PixelCount * sizeof(std::uint32_t));
  }
  frame_count_.fetch_add(1, std::memory_order_relaxed);
  pace_frame();
}

void EmulatorRuntime::worker() {
  while (running_.load(std::memory_order_acquire)) {
    if (paused_.load(std::memory_order_acquire)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      continue;
    }

    {
      std::lock_guard<std::mutex> lock(core_mutex_);
      NesEmulator_clock(emulator_);
      if (NesEmulator_is_jammed(emulator_)) {
        jammed_.store(true, std::memory_order_release);
      }
    }
  }
}

void EmulatorRuntime::pace_frame() {
  if (max_mode_.load(std::memory_order_relaxed)) {
    return;
  }

  using clock            = std::chrono::steady_clock;
  const std::int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             clock::now().time_since_epoch()
  )
                             .count();

  std::int64_t deadline;
  {
    std::lock_guard<std::mutex> lock(pacing_mutex_);
    if (max_mode_.load(std::memory_order_relaxed)) {
      return;
    }

    const std::int64_t period =
      frame_period_ns_.load(std::memory_order_relaxed);
    if (period <= 0) {
      return;
    }

    deadline = next_deadline_ns_.load(std::memory_order_relaxed);
    if (deadline == 0) {
      deadline = now + period;
    } else {
      deadline += period;
    }

    if (now > deadline + period * 2) {
      deadline = now + period;
    }
    next_deadline_ns_.store(deadline, std::memory_order_relaxed);
  }

  while (running_.load(std::memory_order_relaxed) &&
         !paused_.load(std::memory_order_relaxed) &&
         !max_mode_.load(std::memory_order_relaxed)) {
    if (next_deadline_ns_.load(std::memory_order_relaxed) != deadline) {
      return;
    }

    const std::int64_t current =
      std::chrono::duration_cast<std::chrono::nanoseconds>(
        clock::now().time_since_epoch()
      )
        .count();
    const std::int64_t remaining = deadline - current;
    if (remaining <= 0) {
      break;
    }
    if (remaining > 2000000) {
      std::this_thread::sleep_for(std::chrono::nanoseconds(remaining - 500000));
    } else {
      std::this_thread::yield();
    }
  }
}

void EmulatorRuntime::reset_frame_deadline() {
  std::lock_guard<std::mutex> lock(pacing_mutex_);
  next_deadline_ns_.store(0, std::memory_order_relaxed);
}

void EmulatorRuntime::update_period() {
  if (max_mode_.load(std::memory_order_relaxed)) {
    frame_period_ns_.store(0, std::memory_order_relaxed);
    return;
  }
  const double base_rate =
    emulator_ && emulator_->FRAME_RATE > 0.0 ? emulator_->FRAME_RATE : 60.0;
  const double rate = base_rate * speed_.load(std::memory_order_relaxed);
  if (!std::isfinite(rate) || rate <= 0.0) {
    frame_period_ns_.store(0, std::memory_order_relaxed);
    return;
  }
  frame_period_ns_.store(
    static_cast<std::int64_t>(1000000000.0 / rate), std::memory_order_relaxed
  );
}
