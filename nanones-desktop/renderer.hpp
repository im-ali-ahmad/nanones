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
  unsigned int output_texture() const;

private:
  void ensure_output_size(int width, int height);

  unsigned int program_             = 0;
  unsigned int vao_                 = 0;
  unsigned int vbo_                 = 0;
  unsigned int input_texture_       = 0;
  unsigned int output_texture_      = 0;
  unsigned int framebuffer_         = 0;
  int          texture_uniform_     = -1;
  int          crt_uniform_         = -1;
  int          input_size_uniform_  = -1;
  int          output_size_uniform_ = -1;
  int          output_width_        = 0;
  int          output_height_       = 0;
  int          target_width_        = 0;
  int          target_height_       = 0;
  bool         smooth_filter_       = false;
  bool         crt_filter_          = false;
  bool         filter_initialized_  = false;
  bool         initialized_         = false;
};

#endif
