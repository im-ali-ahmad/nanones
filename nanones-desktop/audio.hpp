#ifndef AUDIO_H
#define AUDIO_H

#include <SDL3/SDL.h>
#include <atomic>
#include <cstddef>
#include <vector>

class AudioOutput {
public:
  static constexpr size_t Capacity = 1u << 16;
  bool                    initialize();
  void                    shutdown();
  void                    push(float sample);
  void                    pump();
  void                    set_enabled(bool enabled);
  void                    set_muted(bool muted);
  void                    set_volume(float volume);
  bool                    enabled() const;
  void                    flush();

private:
  SDL_AudioStream      *stream_ = nullptr;
  std::vector<float>    ring_;
  std::atomic<uint32_t> read_{0};
  std::atomic<uint32_t> write_{0};
  std::atomic<bool>     enabled_{true};
  std::atomic<bool>     muted_{false};
  std::atomic<float>    volume_{1.0f};
};

void nanones_audio_push(float sample);
void nanones_audio_bind(AudioOutput *output);

#endif
