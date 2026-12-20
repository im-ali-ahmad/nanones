#include "application.hpp"

#include <imgui.h>
#include <nanones/emulator.h>

void Application::render_ui() {
  ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());

  if (ImGui::BeginMainMenuBar()) {
    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("Open ROM", "Ctrl+O"))
        open_rom_dialog();
      if (ImGui::MenuItem("Save State", nullptr, false, runtime_.loaded()))
        save_state_dialog();
      if (ImGui::MenuItem("Load State", nullptr, false, runtime_.loaded()))
        load_state_dialog();
      ImGui::Separator();
      if (ImGui::MenuItem("Quit"))
        running_ = false;
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Emulation")) {
      bool paused = runtime_.paused();
      if (ImGui::MenuItem(paused ? "Resume" : "Pause", "P", paused))
        set_paused(!paused);
      if (ImGui::MenuItem("Soft Reset", nullptr, false, runtime_.loaded()))
        runtime_.reset(false);
      if (ImGui::MenuItem("Hard Reset", nullptr, false, runtime_.loaded()))
        runtime_.reset(true);
      ImGui::Separator();
      bool max = runtime_.max_mode();
      if (ImGui::MenuItem("Max", nullptr, &max))
        set_max_mode(max);
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
      ImGui::MenuItem("Fullscreen", "F11", &fullscreen_);
      ImGui::MenuItem("CRT Shader", nullptr, &crt_enabled_);
      ImGui::MenuItem("Smooth Filtering", nullptr, &smooth_filter_);
      ImGui::MenuItem("Integer Scaling", nullptr, &integer_scale_);
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Settings")) {
      ImGui::MenuItem("Preferences", nullptr, &show_settings_);
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
      ImGui::MenuItem("About nanoNES", nullptr, &show_about_);
      ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
  }

  ImGui::Begin("Emulator");
  ImGui::Text("%s", rom_path_.empty() ? "No ROM loaded" : rom_path_.c_str());
  ImGui::SameLine();
  if (ImGui::Button("Open ROM"))
    open_rom_dialog();
  ImGui::SameLine();
  if (ImGui::Button(runtime_.paused() ? "Resume" : "Pause"))
    set_paused(!runtime_.paused());
  ImGui::SameLine();
  if (ImGui::Button(runtime_.max_mode() ? "Leave Max" : "Max"))
    set_max_mode(!runtime_.max_mode());

  ImGui::Separator();
  const ImVec2 available = ImGui::GetContentRegionAvail();
  renderer_.draw_imgui_image(available.x, available.y, integer_scale_);
  ImGui::End();

  ImGui::Begin("Performance");
  ImGui::Text("FPS: %.1f", fps_);
  ImGui::Text("Core rate: %.5f", core_fps_);
  ImGui::Text(
    "Mapper: %s", mapper_ < 0 ? "N/A" : std::to_string(mapper_).c_str()
  );
  ImGui::Text("Mode: %s", runtime_.max_mode() ? "Max / uncapped" : "Paced");
  ImGui::Text("Emulation: %s", runtime_.paused() ? "Paused" : "Running");
  ImGui::End();

  if (show_settings_) {
    ImGui::Begin("Settings", &show_settings_);
    ImGui::TextUnformatted("Video");
    ImGui::Checkbox("CRT shader", &crt_enabled_);
    ImGui::Checkbox("Smooth filtering", &smooth_filter_);
    ImGui::Checkbox("Integer scaling", &integer_scale_);
    ImGui::Separator();
    ImGui::TextUnformatted("Audio");
    ImGui::Checkbox("Mute", &muted_);
    ImGui::SliderFloat("Volume", &volume_, 0.0f, 1.5f, "%.2f");
    audio_.set_muted(muted_);
    audio_.set_volume(volume_);
    ImGui::Separator();
    ImGui::TextUnformatted("Emulation");
    const char *speeds[] = {"0.5x", "1x", "2x", "3x", "4x"};
    const float values[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f};
    int         selected = 1;
    for (int i = 0; i < 5; ++i) {
      if (runtime_.speed() == values[i])
        selected = i;
    }
    if (ImGui::Combo("Speed", &selected, speeds, 5))
      set_speed(values[selected]);
    ImGui::End();
  }

  if (show_about_) {
    if (
      ImGui::Begin("About nanoNES", &show_about_, ImGuiWindowFlags_NoResize)
    ) {
      ImGui::TextUnformatted("nanoNES");
      ImGui::TextDisabled("Cycle-accurate NES Emulator & Desktop Frontend");
      ImGui::Separator();
      ImGui::Spacing();

      if (
        ImGui::BeginTable("AboutVersions", 2, ImGuiTableFlags_SizingFixedFit)
      ) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Desktop Version:");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(NANONES_DESKTOP_VERSION);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Core Version:");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(NANONES_CORE_VERSION);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("License:");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("MIT License");

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Backends:");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("SDL3 + OpenGL 3.3 + Dear ImGui");
        ImGui::EndTable();
      }

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();
      ImGui::TextWrapped(
        "Cross-platform Nintendo Entertainment System emulator built in C/C++."
      );
    }

    ImGui::End();
  }
}
