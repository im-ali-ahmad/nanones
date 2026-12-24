#include "audio.hpp"

#include <algorithm>
#include <cmath>

static AudioOutput *audio_instance = nullptr;

void nanones_audio_bind(AudioOutput *output) {
  audio_instance = output;
}

void nanones_audio_push(float sample) {
  if (audio_instance) {
    audio_instance->push(sample);
  }
}

bool AudioOutput::initialize() {
  ring_.assign(Capacity, 0.0f);
  SDL_AudioSpec spec{};
  spec.format   = SDL_AUDIO_F32;
  spec.channels = 1;
  spec.freq     = 48000;
  stream_       = SDL_OpenAudioDeviceStream(
    SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr
  );
  if (!stream_) {
    return false;
  }
  SDL_ResumeAudioStreamDevice(stream_);
  return true;
}

void AudioOutput::shutdown() {
  if (stream_) {
    SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
  }
}

void AudioOutput::push(float sample) {
  if (!enabled_.load(std::memory_order_relaxed) || !std::isfinite(sample)) {
    return;
  }
  const uint32_t     write = write_.load(std::memory_order_relaxed);
  const uint32_t     read  = read_.load(std::memory_order_acquire);
  constexpr uint32_t MaxBufferedSamples = 4096;
  if (write - read >= std::min<uint32_t>(Capacity, MaxBufferedSamples)) {
    return;
  }
  ring_[write & (Capacity - 1)] = sample;
  write_.store(write + 1, std::memory_order_release);
}

void AudioOutput::pump() {
  if (!stream_ || !enabled()) {
    return;
  }

  const int    queued_bytes = SDL_GetAudioStreamQueued(stream_);
  const int    target_bytes = 8192;
  const size_t room =
    queued_bytes >= target_bytes
      ? 0
      : static_cast<size_t>(
          (target_bytes - queued_bytes) / static_cast<int>(sizeof(float))
        );
  if (!room)
    return;

  float          output[1024];
  uint32_t       read  = read_.load(std::memory_order_relaxed);
  const uint32_t write = write_.load(std::memory_order_acquire);
  size_t         count =
    std::min<size_t>({1024, static_cast<size_t>(write - read), room});
  if (!count) {
    return;
  }

  const float gain = muted_.load(std::memory_order_relaxed)
                       ? 0.0f
                       : volume_.load(std::memory_order_relaxed);

  for (size_t i = 0; i < count; ++i) {
    output[i] = std::clamp(
      ring_[(read + static_cast<uint32_t>(i)) & (Capacity - 1)] * gain,
      -1.0f,
      1.0f
    );
  }

  if (
    SDL_PutAudioStreamData(
      stream_, output, static_cast<int>(count * sizeof(float))
    )
  ) {
    read += static_cast<uint32_t>(count);
    read_.store(read, std::memory_order_release);
  }
}

void AudioOutput::set_enabled(bool enabled) {
  enabled_.store(enabled, std::memory_order_release);
  if (!stream_) {
    return;
  }
  if (enabled) {
    SDL_ClearAudioStream(stream_);
    read_.store(
      write_.load(std::memory_order_acquire), std::memory_order_release
    );
    SDL_ResumeAudioStreamDevice(stream_);
  } else {
    SDL_PauseAudioStreamDevice(stream_);
    SDL_ClearAudioStream(stream_);
    read_.store(
      write_.load(std::memory_order_acquire), std::memory_order_release
    );
  }
}

void AudioOutput::set_muted(bool muted) {
  muted_.store(muted, std::memory_order_release);
}

void AudioOutput::set_volume(float volume) {
  volume_.store(std::clamp(volume, 0.0f, 1.5f), std::memory_order_release);
}

bool AudioOutput::enabled() const {
  return enabled_.load(std::memory_order_acquire);
}

void AudioOutput::flush() {
  if (stream_) {
    SDL_ClearAudioStream(stream_);
  }
  read_.store(
    write_.load(std::memory_order_acquire), std::memory_order_release
  );
}
