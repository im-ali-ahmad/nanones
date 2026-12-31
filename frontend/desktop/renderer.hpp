#ifndef RENDERER_H
#define RENDERER_H

#include <cstdint>

class Renderer {
public:
  bool initialize();
  void shutdown();
  void upload(const uint32_t *pixels);
  void render(bool crt, bool smooth);
  void draw_imgui_image(
    float available_width, float available_height, bool integer_scale
  );
  std::uint32_t output_texture() const;

private:
  void ensure_output_size(int width, std::int32_t height);

  std::uint32_t program_        = 0;
  std::uint32_t vao_            = 0;
  std::uint32_t vbo_            = 0;
  std::uint32_t input_texture_  = 0;
  std::uint32_t output_texture_ = 0;
  std::uint32_t framebuffer_    = 0;

  std::int32_t texture_uniform_     = -1;
  std::int32_t crt_uniform_         = -1;
  std::int32_t input_size_uniform_  = -1;
  std::int32_t output_size_uniform_ = -1;
  std::int32_t output_width_        = 0;
  std::int32_t output_height_       = 0;
  std::int32_t target_width_        = 0;
  std::int32_t target_height_       = 0;

  bool smooth_filter_      = false;
  bool crt_filter_         = false;
  bool filter_initialized_ = false;
  bool initialized_        = false;
};

#endif
