#include "application.hpp"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keycode.h>

#define GL_GLEXT_PROTOTYPES

#include <GL/gl.h>
#include <GL/glext.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_sdl3.h>
#include <filesystem>
#include <imgui.h>
#include <vector>

static constexpr SDL_Scancode keymap[2][8] = {
  {SDL_SCANCODE_K,
   SDL_SCANCODE_J,    SDL_SCANCODE_U,
   SDL_SCANCODE_I,    SDL_SCANCODE_W,
   SDL_SCANCODE_S,    SDL_SCANCODE_A,
   SDL_SCANCODE_D    },
  {SDL_SCANCODE_KP_2,
   SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_4,
   SDL_SCANCODE_KP_5, SDL_SCANCODE_UP,
   SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
   SDL_SCANCODE_RIGHT}
};

static constexpr NesButton buttons[8] = {
  BTN_A,
  BTN_B,
  BTN_SELECT,
  BTN_START,
  BTN_UP,
  BTN_DOWN,
  BTN_LEFT,
  BTN_RIGHT,
};

static constexpr SDL_Scancode SAVE_SHORTCUT[10] = {
  SDL_SCANCODE_F1,
  SDL_SCANCODE_F2,
  SDL_SCANCODE_F3,
  SDL_SCANCODE_F4,
  SDL_SCANCODE_F5,
  SDL_SCANCODE_F6,
  SDL_SCANCODE_F7,
  SDL_SCANCODE_F8,
  SDL_SCANCODE_F9,
  SDL_SCANCODE_F10
};

static constexpr const char *slots[10] = {
  "0.sav",
  "1.sav",
  "2.sav",
  "3.sav",
  "4.sav",
  "5.sav",
  "6.sav",
  "7.sav",
  "8.sav",
  "9.sav"
};

static std::string           g_imgui_ini_path;
static std::filesystem::path g_pref_dir;
static const char           *kDefaultImGuiIni = R"INI(
[Window][WindowOverViewport_11111111]
Pos=0,25
Size=1000,775
Collapsed=0
LastUsed=20261225

[Window][Debug##Default]
Pos=60,60
Size=400,400
Collapsed=0
LastUsed=20261225

[Window][Emulator]
Pos=0,25
Size=762,775
Collapsed=0
DockId=0x00000001,0
LastUsed=20261225

[Window][Performance]
Pos=764,25
Size=236,775
Collapsed=0
DockId=0x00000002,0
LastUsed=20261225

[Window][Settings]
Pos=60,60
Size=360,644
Collapsed=0
LastUsed=20261225

[Window][About nanoNES]
Pos=60,60
Size=390,379
Collapsed=0
LastUsed=20261225

[Docking][Data]
DockSpace       ID=0x08BD597D Window=0x1BBC0F80 Pos=0,25 Size=1000,775 Split=Y Selected=0x4B07C626
  DockNode      ID=0x00000005 Parent=0x08BD597D SizeRef=1000,718 Split=Y
    DockNode    ID=0x00000003 Parent=0x00000005 SizeRef=1000,712 Split=X
      DockNode  ID=0x00000001 Parent=0x00000003 SizeRef=762,781 CentralNode=1 Selected=0x4B07C626
      DockNode  ID=0x00000002 Parent=0x00000003 SizeRef=236,781 Selected=0x726D8899
    DockNode    ID=0x00000004 Parent=0x00000005 SizeRef=1000,67 Selected=0x96319633
  DockNode      ID=0x00000006 Parent=0x08BD597D SizeRef=1000,61 Selected=0x96319633
)INI";

static void
rom_dialog_callback(void *userdata, const char *const *filelist, int) {
  auto *app = static_cast<Application *>(userdata);
  if (filelist && filelist[0])
    app->load_rom(filelist[0]);
}

bool Application::initialize() {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
    status_ = SDL_GetError();
    return false;
  }

  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
  window_ = SDL_CreateWindow(
    "nanoNES",
    1100,
    760,
    SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
  );
  if (!window_) {
    status_ = SDL_GetError();
    return false;
  }

  gl_context_ = SDL_GL_CreateContext(window_);
  if (!gl_context_) {
    status_ = SDL_GetError();
    return false;
  }

  SDL_GL_MakeCurrent(window_, gl_context_);
  SDL_GL_SetSwapInterval(1);
  if (!renderer_.initialize()) {
    status_ = "Could not initialize the OpenGL renderer or compile shaders.";
    return false;
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  char *pref_path = SDL_GetPrefPath("nanoNES", "nanoNES");
  if (pref_path) {
    g_pref_dir = std::filesystem::path(pref_path);
    SDL_free(pref_path);
    std::filesystem::path ini_file = g_pref_dir / "imgui.ini";
    g_imgui_ini_path               = ini_file.string();
    io.IniFilename                 = g_imgui_ini_path.c_str();
    std::error_code ec;
    if (std::filesystem::exists(ini_file, ec))
      ImGui::LoadIniSettingsFromDisk(g_imgui_ini_path.c_str());
    else {
      ImGui::LoadIniSettingsFromMemory(kDefaultImGuiIni);
      ImGui::SaveIniSettingsToDisk(g_imgui_ini_path.c_str());
    }

  } else {
    g_pref_dir.clear();
    io.IniFilename = nullptr;
    ImGui::LoadIniSettingsFromMemory(kDefaultImGuiIni);
  }

  ImGui::StyleColorsDark();
  ImGuiStyle &style       = ImGui::GetStyle();
  style.WindowRounding    = 3.0f;
  style.FrameRounding     = 3.0f;
  style.PopupRounding     = 3.0f;
  style.ScrollbarRounding = 3.0f;
  style.GrabRounding      = 3.0f;
  style.WindowPadding     = ImVec2(10.0f, 10.0f);
  if (!ImGui_ImplSDL3_InitForOpenGL(window_, gl_context_)) {
    status_ = "Could not initialize the Dear ImGui SDL3 backend.";
    return false;
  }

  if (!ImGui_ImplOpenGL3_Init("#version 330")) {
    status_ = "Could not initialize the Dear ImGui OpenGL backend.";
    return false;
  }

  nanones_audio_bind(&audio_);
  if (!audio_.initialize()) {
    status_ = SDL_GetError();
    return false;
  }

  if (!runtime_.initialize()) {
    status_ = "Could not create the nanoNES core instance.";
    return false;
  }

  refresh_gamepads();
  fps_last_ticks_ = SDL_GetTicks();
  initialized_    = true;
  return true;
}

void Application::run() {
  std::vector<std::uint32_t> pixels(EmulatorRuntime::PixelCount);
  while (running_) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      process_event(event);
    }

    update_gamepads();
    update_audio();
    runtime_.copy_frame(pixels.data());
    renderer_.upload(pixels.data());
    renderer_.render(crt_enabled_, smooth_filter_);
    int drawable_width  = 0;
    int drawable_height = 0;
    SDL_GetWindowSizeInPixels(window_, &drawable_width, &drawable_height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, drawable_width, drawable_height);
    glClearColor(0.035f, 0.035f, 0.045f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    render_ui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window_);
    const uint64_t now = SDL_GetTicks();
    if (now - fps_last_ticks_ >= 500) {
      const uint64_t frames = runtime_.frame_count();
      fps_ = static_cast<double>(frames - fps_last_frames_) * 1000.0 /
             static_cast<double>(now - fps_last_ticks_);
      fps_last_frames_ = frames;
      fps_last_ticks_  = now;
      core_fps_        = static_cast<float>(runtime_.frame_rate());
      mapper_          = runtime_.mapper();
      update_title();
    }
  }
}

void Application::shutdown() {
  if (!initialized_ && !window_ && !gl_context_) {
    SDL_Quit();
    return;
  }

  runtime_.stop();
  audio_.shutdown();
  nanones_audio_bind(nullptr);
  for (auto *gamepad : gamepads_) {
    if (gamepad)
      SDL_CloseGamepad(gamepad);
  }

  gamepads_[0]   = nullptr;
  gamepads_[1]   = nullptr;
  gamepad_count_ = 0;
  if (ImGui::GetCurrentContext()) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
  }

  if (gl_context_) {
    SDL_GL_MakeCurrent(window_, gl_context_);
    renderer_.shutdown();
    SDL_GL_DestroyContext(gl_context_);
    gl_context_ = nullptr;
  }

  if (window_) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }

  SDL_Quit();
  initialized_ = false;
}

bool Application::load_rom(const char *path) {
  std::string error;
  if (!runtime_.load_rom(path, error)) {
    status_ = error;
    return false;
  }

  rom_path_           = path;
  status_             = "Loaded " + rom_path_;
  mapper_             = runtime_.mapper();
  core_fps_           = runtime_.frame_rate();
  const bool audio_on = !runtime_.max_mode();
  audio_.set_enabled(audio_on);
  runtime_.set_audio_enabled(audio_on);
  update_title();
  return true;
}

void Application::set_paused(bool value) {
  runtime_.set_paused(value);
  status_ = value ? "Emulation paused" : "Emulation resumed";
}

void Application::set_max_mode(bool value) {
  runtime_.set_max_mode(value);
  audio_.set_enabled(!value);
  runtime_.set_audio_enabled(!value);
  status_ = value ? "Max mode: uncapped emulation, audio output disabled"
                  : "Normal emulation speed";
}

void Application::set_speed(float value) {
  speed_ = value;
  runtime_.set_speed(value);
  status_ = "Speed changed";
}

void Application::refresh_gamepads() {
  for (int player = 0; player < 2; ++player) {
    for (int i = 0; i < 8; ++i)
      runtime_.set_button(player == 1, buttons[i], false);
    if (gamepads_[player]) {
      SDL_CloseGamepad(gamepads_[player]);
      gamepads_[player] = nullptr;
    }
  }

  gamepad_count_        = 0;
  int             count = 0;
  SDL_JoystickID *ids   = SDL_GetGamepads(&count);
  if (!ids)
    return;
  for (int i = 0; i < count && gamepad_count_ < 2; ++i) {
    SDL_Gamepad *gamepad = SDL_OpenGamepad(ids[i]);
    if (gamepad)
      gamepads_[gamepad_count_++] = gamepad;
  }

  SDL_free(ids);
  status_ = std::to_string(gamepad_count_) + " controller(s) connected";
}

void Application::update_gamepads() {
  if (!runtime_.loaded())
    return;

  constexpr Sint16 DEADZONE          = 8000;
  constexpr Sint16 TRIGGER_THRESHOLD = 8000;

  for (int player = 0; player < gamepad_count_; ++player) {
    SDL_Gamepad *gamepad = gamepads_[player];

    if (!gamepad || !SDL_GamepadConnected(gamepad))
      continue;

    const Sint16 x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    const Sint16 y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY);

    const bool directions[4] = {
      y<-DEADZONE, y> DEADZONE, x<-DEADZONE, x> DEADZONE
    };

    const bool dpad[4] = {
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP),
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN),
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT),
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
    };

    const Sint16 left_trigger =
      SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);

    const Sint16 right_trigger =
      SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);

    const bool pressed[8] = {
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH) ||
        left_trigger > TRIGGER_THRESHOLD,

      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_EAST) ||
        right_trigger > TRIGGER_THRESHOLD,

      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_NORTH),
      SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_WEST),

      directions[0] || dpad[0],
      directions[1] || dpad[1],
      directions[2] || dpad[2],
      directions[3] || dpad[3]
    };

    for (int i = 0; i < 8; ++i)
      runtime_.set_button(player == 1, buttons[i], pressed[i]);
  }
}

void Application::process_event(const SDL_Event &event) {
  if (event.type == SDL_EVENT_QUIT) {
    running_ = false;
    return;
  }

  if (
    event.type == SDL_EVENT_GAMEPAD_ADDED ||
    event.type == SDL_EVENT_GAMEPAD_REMOVED
  ) {
    refresh_gamepads();
    return;
  }

  if (event.type == SDL_EVENT_KEY_UP) {
    update_input(event);
    return;
  }

  if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
    return;
  const bool ctrl  = (event.key.mod & SDL_KMOD_CTRL) != 0;
  const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
  if (ctrl && event.key.key == SDLK_O) {
    if (shift)
      load_state_dialog();
    else
      open_rom_dialog();
    return;
  }

  if (ctrl && event.key.key == SDLK_S) {
    save_state_dialog();
    return;
  }

  if (event.key.key == SDLK_SPACE) {
    if (!runtime_.loaded())
      return;
    set_paused(!runtime_.paused());
    return;
  }

  if (event.key.key == SDLK_F11) {
    fullscreen_ = !fullscreen_;
    SDL_SetWindowFullscreen(window_, fullscreen_);
    return;
  }

  const SDL_Scancode sc = event.key.scancode;
  if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F10) {
    const int idx = static_cast<int>(sc - SDL_SCANCODE_F1);
    if (ctrl)
      save_to_slot(idx);
    else
      load_from_slot(idx);
    return;
  }

  update_input(event);
}

void Application::update_input(const SDL_Event &event) {
  if (!runtime_.loaded())
    return;

  const SDL_Scancode code    = event.key.scancode;
  const bool         pressed = event.type == SDL_EVENT_KEY_DOWN;
  if (gamepad_count_ == 0) {
    for (int player = 0; player < 2; ++player) {
      for (int index = 0; index < 8; ++index) {
        if (keymap[player][index] == code)
          runtime_.set_button(player == 1, buttons[index], pressed);
      }
    }

  } else if (gamepad_count_ == 1) {
    for (int index = 0; index < 8; ++index) {
      if (keymap[0][index] == code)
        runtime_.set_button(true, buttons[index], pressed);
    }
  }
}

void Application::update_audio() {
  if (runtime_.max_mode())
    return;
  audio_.pump();
}

void Application::open_rom_dialog() {
  static constexpr SDL_DialogFileFilter filters[] = {
    {"NES ROM",   "nes"},
    {"All files", "*"  }
  };

  SDL_ShowOpenFileDialog(
    rom_dialog_callback, this, window_, filters, 2, nullptr, false
  );
}

void Application::save_state_dialog() {
  if (!runtime_.loaded())
    return;
  was_paused_before_dialog_ = runtime_.paused();
  runtime_.set_paused(true);
  static constexpr SDL_DialogFileFilter filters[] = {
    {"nanoNES state", "sav"}
  };

  SDL_ShowSaveFileDialog(
    [](void *userdata, const char *const *files, int) {
      auto *app = static_cast<Application *>(userdata);
      if (files && files[0] && !app->runtime_.save_state(files[0]))
        app->status_ = "Could not save state";
      app->audio_.flush();
      app->runtime_.set_paused(app->was_paused_before_dialog_);
    },
    this,
    window_,
    filters,
    1,
    "game.nanones.sav"
  );
}

void Application::load_state_dialog() {
  if (!runtime_.loaded())
    return;
  was_paused_before_dialog_ = runtime_.paused();
  runtime_.set_paused(true);
  static constexpr SDL_DialogFileFilter filters[] = {
    {"nanoNES state", "sav"}
  };

  SDL_ShowOpenFileDialog(
    [](void *userdata, const char *const *files, int) {
      auto *app = static_cast<Application *>(userdata);
      if (files && files[0] && !app->runtime_.load_state(files[0]))
        app->status_ = "Could not load state";
      app->audio_.flush();
      app->runtime_.set_paused(app->was_paused_before_dialog_);
    },
    this,
    window_,
    filters,
    1,
    nullptr,
    false
  );
}

void Application::update_title() {
  std::string title = "nanoNES";
  if (!rom_path_.empty())
    title += " — " + rom_path_;
  if (runtime_.max_mode())
    title += " [MAX]";
  SDL_SetWindowTitle(window_, title.c_str());
}

bool Application::slot_exists(int idx) const {
  if (!runtime_.loaded() || g_pref_dir.empty() || idx < 0 || idx >= 10)
    return false;
  std::error_code ec;
  return std::filesystem::exists(
    g_pref_dir / runtime_.sha_of_rom_ / slots[idx], ec
  );
}

bool Application::save_to_slot(int idx) {
  if (!runtime_.loaded() || g_pref_dir.empty() || idx < 0 || idx >= 10)
    return false;
  const std::filesystem::path slot_dir  = g_pref_dir / runtime_.sha_of_rom_;
  const std::filesystem::path slot_file = slot_dir / slots[idx];
  std::error_code             ec;
  std::filesystem::create_directories(slot_dir, ec);
  if (runtime_.save_state(slot_file.string().c_str())) {
    status_ = "Saved state to slot " + std::to_string(idx + 1);
    return true;
  }

  status_ = "Failed to save slot " + std::to_string(idx + 1);
  return false;
}

bool Application::load_from_slot(int idx) {
  if (!slot_exists(idx)) {
    status_ = "Slot " + std::to_string(idx + 1) + " is empty";
    return false;
  }

  const std::filesystem::path slot_file =
    g_pref_dir / runtime_.sha_of_rom_ / slots[idx];
  if (runtime_.load_state(slot_file.string().c_str())) {
    audio_.flush();
    status_ = "Loaded state from slot " + std::to_string(idx + 1);
    return true;
  }

  status_ = "Failed to load slot " + std::to_string(idx + 1);
  return false;
}
