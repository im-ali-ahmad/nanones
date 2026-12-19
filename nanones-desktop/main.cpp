
#include "application.hpp"

#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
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

int main(int argc, char **argv) {
  std::setvbuf(stderr, nullptr, _IONBF, 0);

  log_message("INFO", "nanoNES starting");
  log_message("INFO", "Command: " + format_arguments(argc, argv));

  const char *rom          = nullptr;
  bool        start_max    = false;
  bool        start_paused = false;

  log_message("INFO", "Parsing command-line arguments");

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--max") == 0) {
      start_max = true;
      log_message("INFO", "Maximum-speed mode requested");
    } else if (std::strcmp(argv[i], "--paused") == 0) {
      start_paused = true;
      log_message("INFO", "Paused startup requested");
    } else if (std::strcmp(argv[i], "--help") == 0) {
      log_message("INFO", "Displaying command-line help");
      std::puts("nanoNES [ROM.nes] [--max] [--paused]");
      return 0;
    } else if (argv[i][0] == '-') {
      log_message("ERROR", "Unknown option: " + std::string(argv[i]));
      std::fprintf(stderr, "Unknown option: %s\n", argv[i]);
      return 2;
    } else if (!rom) {
      rom = argv[i];
      log_message("INFO", "ROM selected: " + std::string(rom));
    } else {
      log_message("ERROR", "Multiple ROM files specified");
      std::fputs("Only one ROM can be specified.\n", stderr);
      return 2;
    }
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

    log_error("Application::initialize() returned false");
    log_error(app.status_.c_str());
    return 1;
  }

  const auto initialization_time =
    std::chrono::duration<double>(Clock::now() - initialization_start).count();

  log_message(
    "INFO",
    "Application initialized successfully in " +
      std::to_string(initialization_time) + " seconds"
  );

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

  if (start_max) {
    log_message("INFO", "Enabling maximum-speed mode");
    app.set_max_mode(true);
  }

  if (rom) {
    log_message("INFO", "Loading ROM: " + std::string(rom));

    const auto rom_start = Clock::now();

    if (!app.load_rom(rom)) {
      const auto elapsed =
        std::chrono::duration<double>(Clock::now() - rom_start).count();

      log_message(
        "ERROR",
        "ROM loading failed after " + std::to_string(elapsed) + " seconds"
      );

      log_error("Application::load_rom() returned false");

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

  if (start_paused) {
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
