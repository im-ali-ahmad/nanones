#include "renderer.hpp"

#include "emulator_runtime.hpp"
#include "shaders.hpp"

#define GL_GLEXT_PROTOTYPES

#include <GL/gl.h>
#include <GL/glext.h>
#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <string>

static unsigned int
compile_shader(unsigned int type, const std::string &source) {
  const char  *text   = source.c_str();
  unsigned int shader = glCreateShader(type);
  glShaderSource(shader, 1, &text, nullptr);
  glCompileShader(shader);
  int status = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
  if (!status) {
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

static unsigned int make_program() {
  const std::string vertex_source   = Shaders::Vertex;
  const std::string fragment_source = Shaders::Fragment;
  unsigned int      vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
  unsigned int fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
  if (!vertex || !fragment) {
    if (vertex)
      glDeleteShader(vertex);
    if (fragment)
      glDeleteShader(fragment);
    return 0;
  }

  unsigned int program = glCreateProgram();
  glAttachShader(program, vertex);
  glAttachShader(program, fragment);
  glLinkProgram(program);
  glDeleteShader(vertex);
  glDeleteShader(fragment);

  int status = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &status);
  if (!status) {
    glDeleteProgram(program);
    return 0;
  }
  return program;
}

bool Renderer::initialize() {
  program_ = make_program();
  if (!program_) {
    return false;
  }

  const float vertices[] = {
    -1.0f,
    -1.0f,
    0.0f,
    1.0f,
    1.0f,
    -1.0f,
    1.0f,
    1.0f,
    1.0f,
    1.0f,
    1.0f,
    0.0f,
    -1.0f,
    1.0f,
    0.0f,
    0.0f
  };
  const unsigned int indices[] = {0, 1, 2, 0, 2, 3};

  glGenVertexArrays(1, &vao_);
  glBindVertexArray(vao_);
  glGenBuffers(1, &vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
  unsigned int ebo = 0;
  glGenBuffers(1, &ebo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
  glBufferData(
    GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW
  );
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(
    1,
    2,
    GL_FLOAT,
    GL_FALSE,
    4 * sizeof(float),
    reinterpret_cast<void *>(2 * sizeof(float))
  );

  glGenTextures(1, &input_texture_);
  glBindTexture(GL_TEXTURE_2D, input_texture_);
  glTexImage2D(
    GL_TEXTURE_2D,
    0,
    GL_RGBA8,
    EmulatorRuntime::Width,
    EmulatorRuntime::Height,
    0,
    GL_BGRA,
    GL_UNSIGNED_BYTE,
    nullptr
  );
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenTextures(1, &output_texture_);
  glBindTexture(GL_TEXTURE_2D, output_texture_);
  glTexImage2D(
    GL_TEXTURE_2D,
    0,
    GL_RGBA8,
    EmulatorRuntime::Width,
    EmulatorRuntime::Height,
    0,
    GL_RGBA,
    GL_UNSIGNED_BYTE,
    nullptr
  );
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  output_width_  = EmulatorRuntime::Width;
  output_height_ = EmulatorRuntime::Height;
  target_width_  = EmulatorRuntime::Width;
  target_height_ = EmulatorRuntime::Height;

  glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(
    GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, output_texture_, 0
  );
  const bool complete =
    glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!complete) {
    shutdown();
    return false;
  }

  texture_uniform_     = glGetUniformLocation(program_, "u_texture");
  crt_uniform_         = glGetUniformLocation(program_, "u_crt");
  input_size_uniform_  = glGetUniformLocation(program_, "u_input_size");
  output_size_uniform_ = glGetUniformLocation(program_, "u_output_size");
  initialized_         = true;
  return true;
}

void Renderer::shutdown() {
  if (program_)
    glDeleteProgram(program_);
  if (vbo_)
    glDeleteBuffers(1, &vbo_);
  if (vao_)
    glDeleteVertexArrays(1, &vao_);
  if (framebuffer_)
    glDeleteFramebuffers(1, &framebuffer_);
  if (input_texture_)
    glDeleteTextures(1, &input_texture_);
  if (output_texture_)
    glDeleteTextures(1, &output_texture_);
  program_ = input_texture_ = output_texture_ = framebuffer_ = vao_ = vbo_ = 0;
  texture_uniform_ = crt_uniform_ = input_size_uniform_ = output_size_uniform_ =
    -1;
  output_width_ = output_height_ = target_width_ = target_height_ = 0;
  filter_initialized_                                             = false;
  initialized_                                                    = false;
}

void Renderer::ensure_output_size(int width, int height) {
  width  = std::max(1, width);
  height = std::max(1, height);
  if (width == output_width_ && height == output_height_) {
    return;
  }
  output_width_  = width;
  output_height_ = height;
  glBindTexture(GL_TEXTURE_2D, output_texture_);
  glTexImage2D(
    GL_TEXTURE_2D,
    0,
    GL_RGBA8,
    output_width_,
    output_height_,
    0,
    GL_RGBA,
    GL_UNSIGNED_BYTE,
    nullptr
  );
}

void Renderer::upload(const uint32_t *pixels) {
  if (!initialized_ || !pixels) {
    return;
  }
  glBindTexture(GL_TEXTURE_2D, input_texture_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexSubImage2D(
    GL_TEXTURE_2D,
    0,
    0,
    0,
    EmulatorRuntime::Width,
    EmulatorRuntime::Height,
    GL_BGRA,
    GL_UNSIGNED_BYTE,
    pixels
  );
}

void Renderer::render(bool crt, bool smooth) {
  if (!initialized_) {
    return;
  }

  const int desired_w = crt ? std::max(EmulatorRuntime::Width, target_width_)
                            : EmulatorRuntime::Width;
  const int desired_h = crt ? std::max(EmulatorRuntime::Height, target_height_)
                            : EmulatorRuntime::Height;
  ensure_output_size(desired_w, desired_h);

  if (!filter_initialized_ || smooth_filter_ != smooth || crt_filter_ != crt) {
    const GLint out_filter = (smooth || crt) ? GL_LINEAR : GL_NEAREST;
    glBindTexture(GL_TEXTURE_2D, input_texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glBindTexture(GL_TEXTURE_2D, output_texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, out_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, out_filter);

    smooth_filter_      = smooth;
    crt_filter_         = crt;
    filter_initialized_ = true;
  }

  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
  glViewport(0, 0, output_width_, output_height_);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glUseProgram(program_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, input_texture_);
  glUniform1i(texture_uniform_, 0);
  glUniform1i(crt_uniform_, crt ? 1 : 0);
  glUniform2f(
    input_size_uniform_,
    static_cast<float>(EmulatorRuntime::Width),
    static_cast<float>(EmulatorRuntime::Height)
  );
  glUniform2f(
    output_size_uniform_,
    static_cast<float>(output_width_),
    static_cast<float>(output_height_)
  );
  glBindVertexArray(vao_);
  glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
  glBindVertexArray(0);
  glUseProgram(0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::draw_imgui_image(
  float available_width, float available_height, bool integer_scale
) {
  constexpr float display_width = EmulatorRuntime::Height * (4.0f / 3.0f);
  float           scale         = std::min(
    available_width / display_width, available_height / EmulatorRuntime::Height
  );
  if (integer_scale && scale >= 1.0f)
    scale = std::floor(scale);
  if (scale <= 0.0f) {
    return;
  }
  const ImVec2 size(display_width * scale, EmulatorRuntime::Height * scale);
  const ImVec2 fb_scale = ImGui::GetIO().DisplayFramebufferScale;
  target_width_         = static_cast<int>(std::round(size.x * fb_scale.x));
  target_height_        = static_cast<int>(std::round(size.y * fb_scale.y));

  const ImVec2 cursor = ImGui::GetCursorPos();
  ImGui::SetCursorPos(ImVec2(
    cursor.x + (available_width - size.x) * 0.5f,
    cursor.y + (available_height - size.y) * 0.5f
  ));

  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  draw_list->AddCallback(
    [](const ImDrawList *, const ImDrawCmd *) { glBindSampler(0, 0); }, nullptr
  );
  ImGui::Image(
    (ImTextureID)(intptr_t)output_texture_, size, ImVec2(0, 1), ImVec2(1, 0)
  );
  draw_list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

unsigned int Renderer::output_texture() const {
  return output_texture_;
}
