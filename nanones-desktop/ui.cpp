#include "application.hpp"
#include "emulator_runtime.hpp"

#include <algorithm>
#include <imgui.h>
#include <nanones/emulator.h>
#include <string>

namespace {

void apply_ui_style() {
  ImGuiStyle &style = ImGui::GetStyle();

  style.WindowPadding    = ImVec2(12.0f, 12.0f);
  style.FramePadding     = ImVec2(9.0f, 6.0f);
  style.ItemSpacing      = ImVec2(9.0f, 8.0f);
  style.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
  style.IndentSpacing    = 20.0f;
  style.ScrollbarSize    = 13.0f;
  style.GrabMinSize      = 10.0f;

  style.WindowRounding    = 6.0f;
  style.ChildRounding     = 5.0f;
  style.FrameRounding     = 4.0f;
  style.PopupRounding     = 5.0f;
  style.ScrollbarRounding = 5.0f;
  style.GrabRounding      = 4.0f;
  style.TabRounding       = 4.0f;

  style.WindowBorderSize = 1.0f;
  style.FrameBorderSize  = 0.0f;
  style.PopupBorderSize  = 1.0f;

  ImVec4 *colors = style.Colors;

  colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.060f, 0.075f, 1.00f);
  colors[ImGuiCol_ChildBg]  = ImVec4(0.070f, 0.075f, 0.090f, 1.00f);
  colors[ImGuiCol_PopupBg]  = ImVec4(0.075f, 0.080f, 0.100f, 0.98f);
  colors[ImGuiCol_Border]   = ImVec4(0.17f, 0.19f, 0.23f, 0.80f);

  colors[ImGuiCol_FrameBg]        = ImVec4(0.12f, 0.13f, 0.16f, 1.00f);
  colors[ImGuiCol_FrameBgHovered] = ImVec4(0.17f, 0.20f, 0.26f, 1.00f);
  colors[ImGuiCol_FrameBgActive]  = ImVec4(0.20f, 0.24f, 0.31f, 1.00f);

  colors[ImGuiCol_TitleBg]       = ImVec4(0.045f, 0.050f, 0.065f, 1.00f);
  colors[ImGuiCol_TitleBgActive] = ImVec4(0.075f, 0.085f, 0.110f, 1.00f);
  colors[ImGuiCol_MenuBarBg]     = ImVec4(0.065f, 0.070f, 0.085f, 1.00f);

  colors[ImGuiCol_Button]        = ImVec4(0.15f, 0.19f, 0.25f, 1.00f);
  colors[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.29f, 0.39f, 1.00f);
  colors[ImGuiCol_ButtonActive]  = ImVec4(0.27f, 0.36f, 0.48f, 1.00f);

  colors[ImGuiCol_Header]        = ImVec4(0.15f, 0.20f, 0.28f, 1.00f);
  colors[ImGuiCol_HeaderHovered] = ImVec4(0.20f, 0.27f, 0.37f, 1.00f);
  colors[ImGuiCol_HeaderActive]  = ImVec4(0.24f, 0.32f, 0.44f, 1.00f);

  colors[ImGuiCol_Tab]          = ImVec4(0.10f, 0.12f, 0.16f, 1.00f);
  colors[ImGuiCol_TabHovered]   = ImVec4(0.20f, 0.27f, 0.37f, 1.00f);
  colors[ImGuiCol_HeaderActive] = ImVec4(0.15f, 0.19f, 0.26f, 1.00f);

  colors[ImGuiCol_CheckMark]        = ImVec4(0.35f, 0.72f, 1.00f, 1.00f);
  colors[ImGuiCol_SliderGrab]       = ImVec4(0.30f, 0.62f, 0.90f, 1.00f);
  colors[ImGuiCol_SliderGrabActive] = ImVec4(0.42f, 0.75f, 1.00f, 1.00f);

  colors[ImGuiCol_Separator]        = ImVec4(0.20f, 0.22f, 0.27f, 1.00f);
  colors[ImGuiCol_SeparatorHovered] = ImVec4(0.30f, 0.50f, 0.70f, 1.00f);
  colors[ImGuiCol_SeparatorActive]  = ImVec4(0.35f, 0.65f, 0.90f, 1.00f);

  colors[ImGuiCol_Text]         = ImVec4(0.90f, 0.92f, 0.96f, 1.00f);
  colors[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.51f, 0.58f, 1.00f);
}

void section_title(const char *title) {
  ImGui::Spacing();
  ImGui::TextDisabled("%s", title);
  ImGui::Separator();
  ImGui::Spacing();
}

void status_dot(bool active) {
  const ImVec4 color = active ? ImVec4(0.25f, 0.85f, 0.48f, 1.0f)
                              : ImVec4(0.55f, 0.57f, 0.62f, 1.0f);

  ImGui::TextColored(color, "%s", "●");
}
}

void Application::render_ui() {
  apply_ui_style();

  ImGuiViewport *viewport = ImGui::GetMainViewport();
  ImGui::DockSpaceOverViewport(0, viewport);

  const bool loaded   = runtime_.loaded();
  const bool paused   = runtime_.paused();
  const bool max_mode = runtime_.max_mode();

  if (ImGui::BeginMainMenuBar()) {
    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("Open ROM", "Ctrl+O"))
        open_rom_dialog();

      ImGui::Separator();

      if (ImGui::MenuItem("Save State", "Ctrl+S", false, loaded))
        save_state_dialog();

      if (ImGui::MenuItem("Load State", "Ctrl+Shift+O", false, loaded))
        load_state_dialog();

      ImGui::Separator();

      if (ImGui::MenuItem("Quit"))
        running_ = false;

      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Emulation")) {
      if (ImGui::MenuItem(paused ? "Resume" : "Pause", "Space", false, loaded))
        set_paused(!paused);

      ImGui::Separator();

      if (ImGui::MenuItem("Soft Reset", nullptr, false, loaded))
        runtime_.reset(false);

      if (ImGui::MenuItem("Hard Reset", nullptr, false, loaded))
        runtime_.reset(true);

      ImGui::Separator();

      if (ImGui::MenuItem("Maximum Speed", nullptr, max_mode, loaded))
        set_max_mode(!max_mode);

      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Save Slots")) {
      for (int i = 0; i < 10; ++i) {
        ImGui::PushID(i);

        const bool        exists    = loaded && slot_exists(i);
        const std::string slot_name = "Slot " + std::to_string(i + 1);

        if (ImGui::BeginMenu(slot_name.c_str(), loaded)) {
          if (ImGui::MenuItem("Save", nullptr, false, loaded))
            save_to_slot(i);

          if (ImGui::MenuItem("Load", nullptr, false, exists))
            load_from_slot(i);

          ImGui::EndMenu();
        }

        ImGui::PopID();
      }

      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
      if (ImGui::MenuItem("Fullscreen", "F11", fullscreen_)) {
        fullscreen_ = !fullscreen_;
        SDL_SetWindowFullscreen(window_, fullscreen_);
      }

      ImGui::Separator();

      ImGui::MenuItem("CRT Shader", nullptr, &crt_enabled_);
      ImGui::MenuItem("Smooth Filtering", nullptr, &smooth_filter_);
      ImGui::MenuItem("Integer Scaling", nullptr, &integer_scale_);

      if (ImGui::BeginCombo("Color Filter", color_filter_name_)) {
        const auto select_filter =
          [this](const char *name, ColorFilter filter) {
            const bool selected = runtime_.color_filter_ == filter;
            if (ImGui::Selectable(name, selected)) {
              runtime_.color_filter_ = filter;
              color_filter_name_     = name;
            }
            if (selected)
              ImGui::SetItemDefaultFocus();
          };

        select_filter("Normal", NORMAL_COLOR);
        select_filter("Red Only", RED_ONLY_COLOR);
        select_filter("Green Only", GREEN_ONLY_COLOR);
        select_filter("Blue Only", BLUE_ONLY_COLOR);
        ImGui::EndCombo();
      }

      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Settings")) {
      ImGui::MenuItem("Preferences", nullptr, &show_settings_);
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
      if (ImGui::MenuItem("About nanoNES"))
        show_about_ = true;

      ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
  }

  ImGui::SetNextWindowSize(ImVec2(760.0f, 520.0f), ImGuiCond_FirstUseEver);
  ImGui::Begin("Emulator");

  ImGui::BeginGroup();

  ImGui::TextUnformatted("nanoNES");
  ImGui::SameLine();

  if (loaded) {
    ImGui::TextDisabled(" / %s", rom_path_.c_str());
  } else {
    ImGui::TextDisabled(" / No ROM loaded");
  }

  ImGui::EndGroup();

  ImGui::SameLine();

  const float button_width = 82.0f;

  ImGui::SetCursorPosX(
    std::max(
      ImGui::GetCursorPosX(),
      ImGui::GetWindowWidth() - button_width * 3.0f - 48.0f
    )
  );

  if (ImGui::Button("Open ROM", ImVec2(button_width, 0.0f)))
    open_rom_dialog();

  ImGui::SameLine();

  ImGui::BeginDisabled(!loaded);
  if (ImGui::Button(paused ? "Resume" : "Pause", ImVec2(button_width, 0.0f))) {
    set_paused(!paused);
  }

  ImGui::SameLine();

  if (ImGui::Button(max_mode ? "Normal" : "Max", ImVec2(button_width, 0.0f))) {
    set_max_mode(!max_mode);
  }
  ImGui::EndDisabled();

  ImGui::Separator();

  ImGui::BeginChild("EmulatorViewport", ImVec2(0.0f, 0.0f), true);

  if (!loaded) {
    const ImVec2 size    = ImGui::GetContentRegionAvail();
    const char  *message = "No ROM loaded";
    const char  *hint    = "Open a Nintendo Entertainment System ROM to begin.";

    const float message_width = ImGui::CalcTextSize(message).x;
    const float hint_width    = ImGui::CalcTextSize(hint).x;

    ImGui::SetCursorPos(ImVec2(
      std::max(0.0f, (size.x - message_width) * 0.5f),
      std::max(0.0f, (size.y - 30.0f) * 0.5f)
    ));

    ImGui::TextDisabled("%s", message);

    ImGui::SetCursorPosX(std::max(0.0f, (size.x - hint_width) * 0.5f));

    ImGui::TextDisabled("%s", hint);

    ImGui::SetCursorPosX(std::max(0.0f, (size.x - 120.0f) * 0.5f));

    if (ImGui::Button("Browse ROMs", ImVec2(120.0f, 32.0f)))
      open_rom_dialog();
  } else {
    const ImVec2 available = ImGui::GetContentRegionAvail();

    if (available.x > 0.0f && available.y > 0.0f) {
      renderer_.draw_imgui_image(available.x, available.y, integer_scale_);
    }
  }

  ImGui::EndChild();
  ImGui::End();

  ImGui::SetNextWindowSize(ImVec2(270.0f, 400.0f), ImGuiCond_FirstUseEver);
  ImGui::Begin("Performance");

  section_title("EMULATION");

  ImGui::TextDisabled("Status");
  ImGui::SameLine(105.0f);
  status_dot(loaded && !paused);
  ImGui::SameLine();
  ImGui::TextUnformatted(
    !loaded             ? "No ROM"
    : runtime_.jammed() ? "Jammed"
    : paused            ? "Paused"
                        : "Running"
  );

  ImGui::TextDisabled("Speed");
  ImGui::SameLine(105.0f);
  ImGui::Text("%.1fx", runtime_.speed());

  ImGui::TextDisabled("Mode");
  ImGui::SameLine(105.0f);
  ImGui::TextUnformatted(max_mode ? "Uncapped" : "Paced");

  section_title("PERFORMANCE");

  ImGui::TextDisabled("Frontend FPS");
  ImGui::SameLine(125.0f);
  ImGui::Text("%.1f", fps_);

  ImGui::TextDisabled("Core rate");
  ImGui::SameLine(125.0f);
  ImGui::Text("%.5f Hz", core_fps_);

  ImGui::TextDisabled("Mapper");
  ImGui::SameLine(125.0f);

  if (mapper_ >= 0) {
    ImGui::Text("%d", mapper_);
  } else {
    ImGui::TextDisabled("N/A");
  }

  section_title("VIDEO");

  ImGui::TextDisabled("CRT shader");
  ImGui::SameLine(125.0f);
  ImGui::TextUnformatted(crt_enabled_ ? "Enabled" : "Disabled");

  ImGui::TextDisabled("Filtering");
  ImGui::SameLine(125.0f);
  ImGui::TextUnformatted(smooth_filter_ ? "Smooth" : "Nearest");

  ImGui::TextDisabled("Scaling");
  ImGui::SameLine(125.0f);
  ImGui::TextUnformatted(integer_scale_ ? "Integer" : "Flexible");

  section_title("AUDIO");

  ImGui::TextDisabled("Output");
  ImGui::SameLine(125.0f);
  ImGui::TextUnformatted(muted_ ? "Muted" : "Enabled");

  ImGui::TextDisabled("Volume");
  ImGui::SameLine(125.0f);
  ImGui::Text("%.0f%%", volume_ * 100.0f);

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  ImGui::BeginDisabled(!loaded);
  if (ImGui::Button("Soft Reset", ImVec2(-1.0f, 0.0f)))
    runtime_.reset(false);

  if (ImGui::Button("Hard Reset", ImVec2(-1.0f, 0.0f)))
    runtime_.reset(true);
  ImGui::EndDisabled();

  ImGui::End();

  ImGui::SetNextWindowSize(ImVec2(330.0f, 430.0f), ImGuiCond_FirstUseEver);

  if (show_settings_) {
    ImGui::Begin("Settings", &show_settings_);

    if (ImGui::BeginTabBar("SettingsTabs")) {
      if (ImGui::BeginTabItem("Video")) {
        section_title("DISPLAY");

        ImGui::Checkbox("CRT shader", &crt_enabled_);
        ImGui::Checkbox("Smooth filtering", &smooth_filter_);
        ImGui::Checkbox("Integer scaling", &integer_scale_);

        ImGui::Spacing();
        ImGui::TextDisabled("Integer scaling preserves whole-number");
        ImGui::TextDisabled("pixel dimensions when fitting the game image.");

        ImGui::EndTabItem();
      }

      if (ImGui::BeginTabItem("Audio")) {
        section_title("OUTPUT");

        ImGui::Checkbox("Mute audio", &muted_);

        ImGui::Spacing();
        ImGui::Text("Volume");

        float volume_percent = volume_ * 100.0f;
        if (
          ImGui::SliderFloat(
            "##Volume", &volume_percent, 0.0f, 150.0f, "%.0f%%"
          )
        ) {
          volume_ = volume_percent / 100.0f;
        }

        ImGui::TextDisabled("Volume can be adjusted up to 150%%.");

        audio_.set_muted(muted_);
        audio_.set_volume(volume_);

        ImGui::EndTabItem();
      }

      if (ImGui::BeginTabItem("Emulation")) {
        section_title("PLAYBACK");

        const char *speed_names[] = {"0.5x", "1x", "2x", "3x", "4x"};

        const float speed_values[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f};

        int selected_speed = 1;

        for (int i = 0; i < 5; ++i) {
          if (runtime_.speed() == speed_values[i]) {
            selected_speed = i;
            break;
          }
        }

        if (ImGui::Combo("Emulation speed", &selected_speed, speed_names, 5)) {
          set_speed(speed_values[selected_speed]);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled("Playback controls");

        ImGui::BeginDisabled(!loaded);

        if (
          ImGui::Button(
            paused ? "Resume emulation" : "Pause emulation", ImVec2(-1.0f, 0.0f)
          )
        ) {
          set_paused(!paused);
        }

        if (
          ImGui::Button(
            max_mode ? "Disable maximum speed" : "Enable maximum speed",
            ImVec2(-1.0f, 0.0f)
          )
        ) {
          set_max_mode(!max_mode);
        }

        ImGui::EndDisabled();

        ImGui::EndTabItem();
      }

      if (ImGui::BeginTabItem("Controls")) {
        section_title("PLAYER 1");

        ImGui::Text("A / B");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("J / K");

        ImGui::Text("Select / Start");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("U / I");

        ImGui::Text("D-Pad");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("W / A / S / D");

        section_title("PLAYER 2");

        ImGui::Text("A / B");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("Numpad 1 / 2");

        ImGui::Text("Select / Start");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("Numpad 4 / 5");

        ImGui::Text("D-Pad");
        ImGui::SameLine(120.0f);
        ImGui::TextDisabled("Arrow keys");

        section_title("SHORTCUTS");

        ImGui::Text("Open ROM");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("Ctrl + O");

        ImGui::Text("Save state");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("Ctrl + S");

        ImGui::Text("Load state");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("Ctrl + Shift + O");

        ImGui::Text("Pause / Resume");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("Space");

        ImGui::Text("Fullscreen");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("F11");

        ImGui::Text("Save slot");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("Ctrl + F1 to F10");

        ImGui::Text("Load slot");
        ImGui::SameLine(150.0f);
        ImGui::TextDisabled("F1 to F10");

        ImGui::EndTabItem();
      }

      ImGui::EndTabBar();
    }

    ImGui::End();
  }

  ImGui::SetNextWindowSize(ImVec2(420.0f, 360.0f), ImGuiCond_FirstUseEver);

  if (show_about_) {
    if (
      ImGui::Begin("About nanoNES", &show_about_, ImGuiWindowFlags_NoCollapse)
    ) {
      ImGui::Spacing();

      const char *app_name   = "nanoNES";
      const float name_width = ImGui::CalcTextSize(app_name).x;

      ImGui::SetCursorPosX(
        std::max(0.0f, (ImGui::GetWindowWidth() - name_width) * 0.5f)
      );

      ImGui::TextUnformatted(app_name);

      const char *description =
        "Cycle-accurate NES Emulator & Desktop Frontend";

      const float description_width = ImGui::CalcTextSize(description).x;

      ImGui::SetCursorPosX(
        std::max(0.0f, (ImGui::GetWindowWidth() - description_width) * 0.5f)
      );

      ImGui::TextDisabled("%s", description);

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      if (
        ImGui::BeginTable(
          "AboutVersions",
          2,
          ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV
        )
      ) {
        ImGui::TableSetupColumn(
          "Property", ImGuiTableColumnFlags_WidthFixed, 130.0f
        );
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Desktop version");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(NANONES_DESKTOP_VERSION);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Core version");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(NANONES_CORE_VERSION);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("License");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("MIT License");

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Graphics");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("OpenGL 3.3");

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Windowing");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("SDL3");

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Interface");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Dear ImGui");

        ImGui::EndTable();
      }

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      ImGui::TextWrapped(
        "nanoNES is a cross-platform Nintendo Entertainment System "
        "emulator with a desktop frontend."
      );

      ImGui::Spacing();

      ImGui::TextDisabled("Built with C and C++.");
      ImGui::TextDisabled("Copyright belongs to the respective authors.");
    }

    ImGui::End();
  }

  ImGui::SetNextWindowPos(
    ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + viewport->WorkSize.y),
    ImGuiCond_Always,
    ImVec2(0.0f, 1.0f)
  );

  ImGui::SetNextWindowSize(
    ImVec2(viewport->WorkSize.x, 25.0f), ImGuiCond_Always
  );

  ImGui::Begin(
    "StatusBar",
    nullptr,
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBringToFrontOnFocus
  );

  ImGui::TextDisabled("%s", status_.empty() ? "Ready" : status_.c_str());

  ImGui::SameLine();

  const char *status_mode = max_mode ? "MAX" : "PACED";
  const float mode_width  = ImGui::CalcTextSize(status_mode).x;

  ImGui::SetCursorPosX(
    std::max(
      ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - mode_width - 20.0f
    )
  );

  ImGui::TextDisabled("%s", status_mode);

  ImGui::End();
}
