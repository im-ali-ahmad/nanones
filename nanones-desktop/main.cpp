#include "application.hpp"

#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

using Clock = std::chrono::steady_clock;

static const auto start_time = Clock::now();

static void log_message(const char *level, const std::string &message) {
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
    Clock::now() - start_time
  );

  const auto seconds = elapsed.count() / 1000;
  const auto millis  = elapsed.count() % 1000;

  std::fprintf(
    stderr,
    "[%02lld.%03lld] [%s] %s\n",
    static_cast<long long>(seconds),
    static_cast<long long>(millis),
    level,
    message.c_str()
  );

  std::fflush(stderr);
}

static void log_error(const char *message) {
  log_message("ERROR", message);

  const char *error = SDL_GetError();

  if (error && error[0] != '\0') {
    log_message("SDL", error);
  }
}

static std::string format_arguments(int argc, char **argv) {
  std::ostringstream stream;

  for (int i = 0; i < argc; ++i) {
    if (i > 0) {
      stream << ' ';
    }

    stream << '"' << argv[i] << '"';
  }

  return stream.str();
}

static void print_help() {
  std::puts(
    "nanoNES - Nintendo Entertainment System Emulator\n"
    "\n"
    "Usage:\n"
    "  nanones [OPTIONS] <rom>\n"
    "\n"
    "Region options (mutually exclusive):\n"
    "  --ntsc          Force NTSC region\n"
    "  --pal           Force PAL region\n"
    "  --dendy         Force Dendy region\n"
    "\n"
    "Emulation options:\n"
    "  --max           Uncapped emulation speed\n"
    "  --paused        Start emulation paused\n"
    "\n"
    "Video options:\n"
    "  --crt           Enable CRT shader\n"
    "  --smooth        Enable smooth filtering\n"
    "  --fullscreen    Start in fullscreen mode\n"
    "\n"
    "General options:\n"
    "  -h, --help      Display this help message\n"
    "  --              End option parsing\n"
    "\n"
    "Examples:\n"
    "  nanones game.nes\n"
    "  nanones --ntsc game.nes\n"
    "  nanones --pal --max game.nes\n"
    "  nanones --dendy --crt game.nes\n"
    "  nanones --fullscreen --smooth game.nes\n"
    "  nanones --ntsc --max --paused game.nes\n"
  );
}

struct CommandLineOptions {
  std::string rom;
  int         region               = -1;
  bool        region_specified : 1 = false;

  bool max_mode : 1    = false;
  bool paused : 1      = false;
  bool crt : 1         = false;
  bool smooth : 1      = false;
  bool fullscreen : 1  = false;
  bool help : 1        = false;
  bool end_options : 1 = false;
  bool verion : 1      = false;

  bool visual_option_specified : 1 = false;
};

static bool
parse_arguments(int argc, char **argv, CommandLineOptions &options) {
  for (int i = 1; i < argc; ++i) {
    const char *arg = argv[i];

    if (!options.end_options && std::strcmp(arg, "--") == 0) {
      options.end_options = true;
      continue;
    }

    if (
      !options.end_options &&
      (std::strcmp(arg, "--version") == 0 || std::strcmp(arg, "-v") == 0)
    ) {
      options.verion = true;
      return true;
    }

    if (
      !options.end_options &&
      (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0)
    ) {
      options.help = true;
      return true;
    }

    if (
      !options.end_options &&
      (std::strcmp(arg, "--ntsc") == 0 || std::strcmp(arg, "--pal") == 0 ||
       std::strcmp(arg, "--dendy") == 0)
    ) {

      if (options.region_specified) {
        std::fprintf(stderr, "Error: Region options are mutually exclusive.\n");
        return false;
      }

      options.region_specified = true;

      if (std::strcmp(arg, "--ntsc") == 0) {
        options.region = 0;
      } else if (std::strcmp(arg, "--pal") == 0) {
        options.region = 1;
      } else {
        options.region = 2;
      }

      continue;
    }

    if (!options.end_options && std::strcmp(arg, "--max") == 0) {
      options.max_mode = true;
      continue;
    }

    if (!options.end_options && std::strcmp(arg, "--paused") == 0) {
      options.paused = true;
      continue;
    }

    if (!options.end_options && std::strcmp(arg, "--fullscreen") == 0) {
      options.fullscreen = true;
      continue;
    }

    if (
      !options.end_options &&
      (std::strcmp(arg, "--crt") == 0 || std::strcmp(arg, "--smooth") == 0)
    ) {

      if (options.visual_option_specified) {
        std::fprintf(stderr, "Error: Choose either --crt or --smooth.\n");
        return false;
      }

      options.visual_option_specified = true;

      if (std::strcmp(arg, "--crt") == 0) {
        options.crt = true;
      } else {
        options.smooth = true;
      }

      continue;
    }

    if (!options.end_options && arg[0] == '-') {
      std::fprintf(stderr, "Error: Unknown option: %s\n", arg);
      std::fprintf(stderr, "Use --help to see available options.\n");
      return false;
    }

    if (!options.rom.empty()) {
      std::fprintf(stderr, "Error: Only one ROM file can be specified.\n");
      return false;
    }

    options.rom = arg;
  }

  return true;
}

int main(int argc, char **argv) {
  std::setvbuf(stderr, nullptr, _IONBF, 0);

  log_message("INFO", "nanoNES starting");
  log_message("INFO", "Command: " + format_arguments(argc, argv));

  CommandLineOptions options;
  log_message("INFO", "Parsing command-line arguments");

  if (!parse_arguments(argc, argv, options)) {
    return 2;
  }

  if (options.help) {
    print_help();
    return 0;
  }

  if (options.verion) {
    std::fprintf(
      stdout,
      "nanoNES CORE version: %s\nnanoNES APP version:  %s\n",
      NANONES_CORE_VERSION,
      NANONES_DESKTOP_VERSION
    );
    return 0;
  }

  const char *region_name = "Automatic";

  switch (options.region) {
    case 0:
      region_name = "NTSC";
      break;

    case 1:
      region_name = "PAL";
      break;

    case 2:
      region_name = "Dendy";
      break;

    default:
      break;
  }

  log_message("INFO", "Region: " + std::string(region_name));

  log_message(
    "INFO",
    std::string("Max mode: ") + (options.max_mode ? "Enabled" : "Disabled")
  );

  log_message(
    "INFO", std::string("Paused: ") + (options.paused ? "Yes" : "No")
  );

  log_message(
    "INFO", std::string("CRT shader: ") + (options.crt ? "Enabled" : "Disabled")
  );

  log_message(
    "INFO",
    std::string("Smooth filtering: ") +
      (options.smooth ? "Enabled" : "Disabled")
  );

  log_message(
    "INFO",
    std::string("Fullscreen: ") + (options.fullscreen ? "Enabled" : "Disabled")
  );

  if (!options.rom.empty()) {
    log_message("INFO", "ROM: " + options.rom);
  }

  log_message("INFO", "Creating application");
  Application app;

  log_message("INFO", "Initializing application");
  const auto initialization_start = Clock::now();

  if (!app.initialize()) {
    const auto elapsed =
      std::chrono::duration<double>(Clock::now() - initialization_start)
        .count();

    log_message(
      "ERROR",
      "Application initialization failed after " + std::to_string(elapsed) +
        " seconds"
    );

    log_error(app.status_.c_str());
    app.shutdown();
    return 1;
  }

  const auto initialization_time =
    std::chrono::duration<double>(Clock::now() - initialization_start).count();

  log_message(
    "INFO",
    "Application initialized successfully in " +
      std::to_string(initialization_time) + " seconds"
  );

  app.runtime_.force_region(options.region);

  log_message(
    "INFO", "Region override configured: " + std::string(region_name)
  );

  app.crt_enabled_   = options.crt;
  app.smooth_filter_ = options.smooth;

  if (options.fullscreen) {
    app.fullscreen_ = true;

    SDL_SetWindowFullscreen(app.window_, true);

    log_message("INFO", "Fullscreen enabled");
  }

  if (options.max_mode) {
    log_message("INFO", "Enabling maximum-speed mode");
    app.set_max_mode(true);
  }

  if (app.window_) {
    int width  = 0;
    int height = 0;

    SDL_GetWindowSize(app.window_, &width, &height);

    log_message(
      "INFO",
      "Window initialized: " + std::to_string(width) + "x" +
        std::to_string(height)
    );
  }

  if (!options.rom.empty()) {
    log_message("INFO", "Loading ROM: " + options.rom);

    const auto rom_start = Clock::now();

    if (!app.load_rom(options.rom.c_str())) {
      const auto elapsed =
        std::chrono::duration<double>(Clock::now() - rom_start).count();

      log_message(
        "ERROR",
        "ROM loading failed after " + std::to_string(elapsed) + " seconds"
      );

      log_error(app.status_.c_str());

      log_message("INFO", "Shutting down application");
      app.shutdown();
      log_message("INFO", "Application shutdown complete");

      return 1;
    }

    const auto rom_time =
      std::chrono::duration<double>(Clock::now() - rom_start).count();

    log_message(
      "INFO",
      "ROM loaded successfully in " + std::to_string(rom_time) + " seconds"
    );

    log_message("INFO", "Mapper: " + std::to_string(app.mapper_));

    log_message(
      "INFO",
      "Emulation region frame rate: " + std::to_string(app.core_fps_) + " FPS"
    );
  } else {
    log_message("INFO", "Starting without a ROM");
  }

  if (options.paused && !options.rom.empty()) {
    log_message("INFO", "Pausing emulation");
    app.set_paused(true);
  }

  log_message("INFO", "Application configuration complete");
  log_message("INFO", "Entering main event loop");

  const auto runtime_start = Clock::now();
  app.run();

  const auto runtime_elapsed =
    std::chrono::duration<double>(Clock::now() - runtime_start).count();

  log_message(
    "INFO",
    "Main event loop exited after " + std::to_string(runtime_elapsed) +
      " seconds"
  );

  log_message("INFO", "Stopping application");
  app.shutdown();

  log_message("INFO", "Application shutdown complete");
  log_message("INFO", "nanoNES exited successfully");

  return 0;
}
