#include <SDL2/SDL.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <math.h>
#include <nanones/emulator.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NES_EMULATOR_APP_VERSION "26.1.1"
#define NES_EMULATOR_APP_NAME "nanoNES-GTK"

#define NES_WIDTH 256
#define NES_HEIGHT 240
#define FRAME_PIXELS (NES_WIDTH * NES_HEIGHT)
#define AUDIO_RATE 48000
#define AUDIO_SAMPLES 512
#define AUDIO_CAPACITY 32768u
#define AUDIO_MASK (AUDIO_CAPACITY - 1u)

typedef enum { SCALE_MODE_4_3, SCALE_MODE_FIT, SCALE_MODE_INTEGER } ScaleMode;

typedef struct {
  GtkWidget          *window;
  GtkWidget          *drawing_area;
  GtkWidget          *status;
  GtkWidget          *pause_item;
  GtkWidget          *speed_items[6];
  GtkWidget          *fullscreen_item;
  GtkWidget          *scale_combo;
  GtkWidget          *blur_check;
  GtkWidget          *crt_check;
  GtkWidget          *region_combo;
  GtkWidget          *volume_scale;
  GtkWidget          *mute_check;
  GtkWidget          *rom_label;
  GtkWidget          *fps_label;
  GtkWidget          *mapper_label;
  GtkWidget          *region_label;
  NesEmulator        *emulator;
  SDL_AudioDeviceID   audio_device;
  GMutex              frame_mutex;
  GMutex              core_mutex;
  guint32             frame[FRAME_PIXELS];
  guint32             crt_frame[FRAME_PIXELS];
  float               audio[AUDIO_CAPACITY];
  atomic_uint         audio_read;
  atomic_uint         audio_write;
  atomic_bool         running;
  atomic_bool         paused;
  atomic_bool         loaded;
  atomic_bool         muted;
  atomic_int          volume_milli;
  GThread            *emulation_thread;
  guint               draw_timer;
  guint               status_timer;
  atomic_uint         frame_count;
  double              measured_fps;
  gint64              fps_started;
  gint64              frame_deadline;
  atomic_int_fast64_t frame_period_us;
  atomic_int          speed_tenths;
  ScaleMode           scale_mode;
  gboolean            smooth_filter;
  gboolean            crt_filter;
  gboolean            fullscreen;
  gboolean            closing;
  char               *rom_path;
  guint               keymap[2][8];
  int                 region_override;
  gint64              status_until;
} App;

static App app;

static const char *button_names[8] = {
  "A", "B", "Select", "Start", "Up", "Down", "Left", "Right"
};
static const NesButton button_values[8] = {
  BTN_A, BTN_B, BTN_SELECT, BTN_START, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT
};
static const guint default_keymap[2][8] = {
  {GDK_KEY_q,
   GDK_KEY_w, GDK_KEY_i,
   GDK_KEY_o, GDK_KEY_Up,
   GDK_KEY_Down, GDK_KEY_Left,
   GDK_KEY_Right},
  {GDK_KEY_a,
   GDK_KEY_s, GDK_KEY_j,
   GDK_KEY_k, GDK_KEY_f,
   GDK_KEY_v,    GDK_KEY_c,
   GDK_KEY_b    }
};

static const int   speed_values_tenths[5] = {5, 10, 20, 30, 40};
static const char *speed_labels[5]        = {"0.5×", "1×", "2×", "3×", "4×"};

static const char *key_name(guint key) {
  const char *name = gdk_keyval_name(key);
  return name ? name : "Unassigned";
}

static void save_keymap(void) {
  GKeyFile *file = g_key_file_new();
  for (guint p = 0; p < 2; p++) {
    for (guint b = 0; b < 8; b++) {
      char key[24];
      g_snprintf(key, sizeof(key), "P%u_%s", p + 1, button_names[b]);
      g_key_file_set_integer(file, "Controls", key, (gint)app.keymap[p][b]);
    }
  }
  gsize  length = 0;
  gchar *data   = g_key_file_to_data(file, &length, NULL);
  if (data) {
    gchar *directory =
      g_build_filename(g_get_user_config_dir(), "nes-gtk", NULL);
    if (g_mkdir_with_parents(directory, 0700) == 0) {
      gchar *path = g_build_filename(directory, "keymap.ini", NULL);
      g_file_set_contents(path, data, (gssize)length, NULL);
      g_free(path);
    }
    g_free(directory);
    g_free(data);
  }
  g_key_file_unref(file);
}

static void load_keymap(void) {
  memcpy(app.keymap, default_keymap, sizeof(app.keymap));
  gchar *path =
    g_build_filename(g_get_user_config_dir(), "nes-gtk", "keymap.ini", NULL);
  GKeyFile *file = g_key_file_new();
  if (g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, NULL)) {
    for (guint p = 0; p < 2; p++) {
      for (guint b = 0; b < 8; b++) {
        char key[24];
        g_snprintf(key, sizeof(key), "P%u_%s", p + 1, button_names[b]);
        gint value = g_key_file_get_integer(file, "Controls", key, NULL);
        if (value > 0 && gdk_keyval_name((guint)value))
          app.keymap[p][b] = (guint)value;
      }
    }
  }
  g_key_file_unref(file);
  g_free(path);
}

static void release_all_buttons(void) {
  if (!app.emulator || !atomic_load(&app.loaded))
    return;
  g_mutex_lock(&app.core_mutex);
  for (guint p = 0; p < 2; p++)
    for (guint b = 0; b < 8; b++)
      NesEmulator_set_button_state(
        app.emulator, p == 1, button_values[b], false
      );
  g_mutex_unlock(&app.core_mutex);
}

static void set_status(const char *message);

static gboolean show_jammed_status(gpointer data) {
  (void)data;
  set_status("CPU jammed · emulation paused");
  return G_SOURCE_REMOVE;
}

static void quit_app(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  gtk_main_quit();
}

static void set_status(const char *message) {
  if (app.status) {
    gtk_label_set_text(GTK_LABEL(app.status), message);
    app.status_until = g_get_monotonic_time() + 3 * G_USEC_PER_SEC;
  }
}

static void audio_push(f64 sample) {
  if (!isfinite(sample))
    return;

  unsigned write = atomic_load_explicit(&app.audio_write, memory_order_relaxed);
  unsigned read  = atomic_load_explicit(&app.audio_read, memory_order_acquire);

  if (write - read >= AUDIO_CAPACITY)
    return;

  app.audio[write & AUDIO_MASK] = (float)sample;
  atomic_store_explicit(&app.audio_write, write + 1, memory_order_release);
}

static void audio_callback(void *userdata, Uint8 *stream, int length) {
  (void)userdata;
  if (!stream || length <= 0)
    return;
  memset(stream, 0, (size_t)length);
  unsigned count  = (unsigned)length / sizeof(float);
  float   *output = (float *)stream;

  unsigned read  = atomic_load_explicit(&app.audio_read, memory_order_relaxed);
  unsigned write = atomic_load_explicit(&app.audio_write, memory_order_acquire);
  float    gain =
    (float)atomic_load_explicit(&app.volume_milli, memory_order_relaxed) /
    1000.0f;
  gboolean muted = atomic_load_explicit(&app.muted, memory_order_relaxed);

  for (unsigned i = 0; i < count; i++) {
    float sample = 0.0f;
    if (read != write) {
      sample = app.audio[read & AUDIO_MASK];
      read++;
    }
    if (muted)
      sample = 0.0f;
    else
      sample *= gain;
    if (sample > 1.0f)
      sample = 1.0f;
    if (sample < -1.0f)
      sample = -1.0f;
    output[i] = sample;
  }

  atomic_store_explicit(&app.audio_read, read, memory_order_release);
}

static void pace_frame(void) {
  gint64 period =
    atomic_load_explicit(&app.frame_period_us, memory_order_relaxed);
  if (period <= 0)
    return;

  gint64 now = g_get_monotonic_time();
  if (app.frame_deadline == 0)
    app.frame_deadline = now + period;
  else
    app.frame_deadline += period;

  if (now > app.frame_deadline + period * 2)
    app.frame_deadline = now + period;

  while (atomic_load_explicit(&app.running, memory_order_relaxed) &&
         !atomic_load_explicit(&app.paused, memory_order_relaxed)) {
    now              = g_get_monotonic_time();
    gint64 remaining = app.frame_deadline - now;
    if (remaining <= 0)
      break;
    if (remaining > 2000)
      g_usleep((gulong)(remaining - 1000));
    else
      g_thread_yield();
  }
}

static void on_frame(framebuffer buffer) {
  if (!buffer)
    return;
  g_mutex_lock(&app.frame_mutex);
  memcpy(app.frame, buffer, sizeof(app.frame));
  g_mutex_unlock(&app.frame_mutex);

  atomic_fetch_add_explicit(&app.frame_count, 1, memory_order_relaxed);
  pace_frame();
}

static void on_audio(f64 sample) {
  audio_push(sample);
}

static gpointer emulation_worker(gpointer data) {
  NesEmulator *emulator = data;

  while (atomic_load_explicit(&app.running, memory_order_relaxed)) {
    if (atomic_load_explicit(&app.paused, memory_order_relaxed)) {
      g_usleep(1000);
      continue;
    }

    g_mutex_lock(&app.core_mutex);
    NesEmulator_clock(emulator);
    gboolean jammed = NesEmulator_is_jammed(emulator);
    g_mutex_unlock(&app.core_mutex);

    if (jammed) {
      atomic_store(&app.paused, true);
      g_idle_add(show_jammed_status, NULL);
      break;
    }
  }

  return NULL;
}

static guint32 sample_crt_pixel(const guint32 *source, double x, double y) {
  if (x < 0.0 || y < 0.0 || x > NES_WIDTH - 1.0 || y > NES_HEIGHT - 1.0)
    return 0xff000000u;

  int     x0     = (int)floor(x);
  int     y0     = (int)floor(y);
  int     x1     = MIN(x0 + 1, NES_WIDTH - 1);
  int     y1     = MIN(y0 + 1, NES_HEIGHT - 1);
  double  fx     = x - x0;
  double  fy     = y - y0;
  guint32 p00    = source[y0 * NES_WIDTH + x0];
  guint32 p10    = source[y0 * NES_WIDTH + x1];
  guint32 p01    = source[y1 * NES_WIDTH + x0];
  guint32 p11    = source[y1 * NES_WIDTH + x1];
  guint32 result = 0xff000000u;

  for (int shift = 0; shift <= 16; shift += 8) {
    double  a     = (double)((p00 >> shift) & 0xffu) * (1.0 - fx) +
                    (double)((p10 >> shift) & 0xffu) * fx;
    double  b     = (double)((p01 >> shift) & 0xffu) * (1.0 - fx) +
                    (double)((p11 >> shift) & 0xffu) * fx;
    guint32 value = (guint32)CLAMP(a * (1.0 - fy) + b * fy, 0.0, 255.0);
    result |= value << shift;
  }

  return result;
}

static void apply_crt_filter(const guint32 *source, guint32 *destination) {
  const double distortion    = -0.075;
  const double corner_radius = sqrt(2.0);
  const double normalization = 1.0 + distortion * corner_radius * corner_radius;

  for (int y = 0; y < NES_HEIGHT; y++) {
    double dy = ((double)y / (NES_HEIGHT - 1)) * 2.0 - 1.0;

    for (int x = 0; x < NES_WIDTH; x++) {
      double dx = ((double)x / (NES_WIDTH - 1)) * 2.0 - 1.0;
      double rd = sqrt(dx * dx + dy * dy);
      double rs = rd * normalization;

      for (int i = 0; i < 7; i++) {
        double f  = rs * (1.0 + distortion * rs * rs) - rd * normalization;
        double df = 1.0 + 3.0 * distortion * rs * rs;
        rs -= f / df;
      }

      double  factor = rd > 0.000001 ? rs / rd : normalization;
      double  sx     = dx * factor;
      double  sy     = dy * factor;
      guint32 pixel  = 0xff000000u;

      if (fabs(sx) <= 1.0 && fabs(sy) <= 1.0) {
        double source_x = (sx + 1.0) * 0.5 * (NES_WIDTH - 1);
        double source_y = (sy + 1.0) * 0.5 * (NES_HEIGHT - 1);
        pixel           = sample_crt_pixel(source, source_x, source_y);
      }

      double vignette = 1.0 - 0.075 * (dx * dx + dy * dy);
      double scanline = (y & 1) ? 0.945 : 1.0;
      double mask_r   = 0.975;
      double mask_g   = 0.975;
      double mask_b   = 0.975;

      switch (x % 3) {
        case 0:
          mask_r = 1.0;
          break;
        case 1:
          mask_g = 1.0;
          break;
        default:
          mask_b = 1.0;
          break;
      }

      double r = (double)((pixel >> 16) & 0xffu) * vignette * scanline * mask_r;
      double g = (double)((pixel >> 8) & 0xffu) * vignette * scanline * mask_g;
      double b = (double)(pixel & 0xffu) * vignette * scanline * mask_b;
      guint32 red   = (guint32)CLAMP(r, 0.0, 255.0);
      guint32 green = (guint32)CLAMP(g, 0.0, 255.0);
      guint32 blue  = (guint32)CLAMP(b, 0.0, 255.0);

      destination[y * NES_WIDTH + x] =
        0xff000000u | (red << 16) | (green << 8) | blue;
    }
  }
}

static gboolean draw_frame(GtkWidget *widget, cairo_t *cr, gpointer data) {
  (void)data;
  int width  = gtk_widget_get_allocated_width(widget);
  int height = gtk_widget_get_allocated_height(widget);
  if (width <= 0 || height <= 0)
    return FALSE;

  double draw_width;
  double draw_height;
  double scale_x;
  double scale_y;

  if (app.scale_mode == SCALE_MODE_4_3) {
    const double aspect_ratio = 4.0 / 3.0;
    if ((double)width / height > aspect_ratio) {
      draw_height = height;
      draw_width  = draw_height * aspect_ratio;
    } else {
      draw_width  = width;
      draw_height = draw_width / aspect_ratio;
    }
    scale_x = draw_width / NES_WIDTH;
    scale_y = draw_height / NES_HEIGHT;
  } else {
    double scale = MIN((double)width / NES_WIDTH, (double)height / NES_HEIGHT);
    if (app.scale_mode == SCALE_MODE_INTEGER) {
      int integer = (int)floor(scale);
      if (integer >= 1)
        scale = integer;
    }
    draw_width  = NES_WIDTH * scale;
    draw_height = NES_HEIGHT * scale;
    scale_x     = scale;
    scale_y     = scale;
  }

  double x = (width - draw_width) / 2.0;
  double y = (height - draw_height) / 2.0;

  cairo_set_source_rgb(cr, 0.035, 0.039, 0.055);
  cairo_paint(cr);

  g_mutex_lock(&app.frame_mutex);
  const guint32 *display_frame = app.frame;
  if (app.crt_filter) {
    apply_crt_filter(app.frame, app.crt_frame);
    display_frame = app.crt_frame;
  }
  cairo_surface_t *surface = cairo_image_surface_create_for_data(
    (unsigned char *)display_frame,
    CAIRO_FORMAT_ARGB32,
    NES_WIDTH,
    NES_HEIGHT,
    NES_WIDTH * (int)sizeof(guint32)
  );

  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, scale_x, scale_y);
  cairo_set_source_surface(cr, surface, 0, 0);
  cairo_pattern_set_filter(
    cairo_get_source(cr),
    app.smooth_filter ? CAIRO_FILTER_BILINEAR : CAIRO_FILTER_NEAREST
  );
  cairo_rectangle(cr, 0, 0, NES_WIDTH, NES_HEIGHT);
  cairo_fill(cr);
  cairo_restore(cr);

  cairo_surface_destroy(surface);
  g_mutex_unlock(&app.frame_mutex);

  return FALSE;
}

static gboolean queue_redraw(gpointer data) {
  (void)data;
  if (app.drawing_area)
    gtk_widget_queue_draw(app.drawing_area);
  return G_SOURCE_CONTINUE;
}

static gboolean update_status(gpointer data) {
  (void)data;
  if (!app.emulator || !atomic_load(&app.loaded))
    return G_SOURCE_CONTINUE;

  if (g_get_monotonic_time() < app.status_until)
    return G_SOURCE_CONTINUE;

  gint64 now     = g_get_monotonic_time();
  gint64 elapsed = now - app.fps_started;
  if (elapsed >= G_USEC_PER_SEC) {
    guint frames =
      atomic_exchange_explicit(&app.frame_count, 0, memory_order_relaxed);
    app.measured_fps = frames * 1000000.0 / (double)elapsed;
    app.fps_started  = now;
  }

  char text[256];
  g_mutex_lock(&app.core_mutex);
  unsigned mapper = NesEmulator_get_current_mapper(app.emulator);
  g_mutex_unlock(&app.core_mutex);
  double speed =
    atomic_load_explicit(&app.speed_tenths, memory_order_relaxed) / 10.0;
  snprintf(
    text,
    sizeof(text),
    "%.2f FPS  |  %.1f×  |  Mapper %03X  |  %s",
    app.measured_fps,
    speed,
    mapper,
    atomic_load(&app.paused) ? "Paused" : "Running"
  );
  gtk_label_set_text(GTK_LABEL(app.status), text);
  return G_SOURCE_CONTINUE;
}

static void clear_audio_queue(void) {
  if (app.audio_device)
    SDL_LockAudioDevice(app.audio_device);
  unsigned write = atomic_load_explicit(&app.audio_write, memory_order_acquire);
  atomic_store_explicit(&app.audio_read, write, memory_order_release);
  if (app.audio_device)
    SDL_UnlockAudioDevice(app.audio_device);
}

static gboolean is_supported_speed(int speed_tenths) {
  for (guint i = 0; i < G_N_ELEMENTS(speed_values_tenths); i++)
    if (speed_values_tenths[i] == speed_tenths)
      return TRUE;
  return FALSE;
}

static u32 audio_rate_for_speed(int speed_tenths) {
  return (u32)((AUDIO_RATE * 10 + speed_tenths / 2) / speed_tenths);
}

static void set_speed(int speed_tenths) {
  if (!is_supported_speed(speed_tenths))
    return;

  int current = atomic_load_explicit(&app.speed_tenths, memory_order_relaxed);
  if (current == speed_tenths)
    return;

  gboolean was_paused =
    atomic_exchange_explicit(&app.paused, TRUE, memory_order_acq_rel);

  g_mutex_lock(&app.core_mutex);
  if (app.emulator)
    NesEmulator_change_audio_rate(
      app.emulator, audio_rate_for_speed(speed_tenths)
    );

  atomic_store_explicit(&app.speed_tenths, speed_tenths, memory_order_relaxed);

  if (app.emulator && atomic_load_explicit(&app.loaded, memory_order_relaxed)) {
    gint64 period =
      (gint64)(10000000.0 / (app.emulator->FRAME_RATE * (double)speed_tenths));
    atomic_store_explicit(
      &app.frame_period_us, MAX(period, 1), memory_order_relaxed
    );
  } else {
    atomic_store_explicit(&app.frame_period_us, 0, memory_order_relaxed);
  }
  app.frame_deadline = 0;
  g_mutex_unlock(&app.core_mutex);

  clear_audio_queue();
  atomic_store_explicit(&app.paused, was_paused, memory_order_release);

  char message[80];
  g_snprintf(
    message, sizeof(message), "Emulation speed: %.1f×", speed_tenths / 10.0
  );
  set_status(message);
}

static void speed_item_toggled(GtkCheckMenuItem *item, gpointer data) {
  if (!gtk_check_menu_item_get_active(item))
    return;
  set_speed(GPOINTER_TO_INT(data));
}

static void set_paused(gboolean paused) {
  atomic_store(&app.paused, paused);
  if (app.pause_item)
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(app.pause_item), paused);
  if (paused)
    set_status("Emulation paused");
  else
    set_status("Emulation running");
}

static void pause_toggled(GtkCheckMenuItem *item, gpointer data) {
  (void)data;
  set_paused(gtk_check_menu_item_get_active(item));
}

static void reset_emulation(gboolean hard) {
  if (!app.emulator || !atomic_load(&app.loaded))
    return;

  gboolean was_paused = atomic_load(&app.paused);
  atomic_store(&app.paused, true);

  g_mutex_lock(&app.core_mutex);
  if (hard)
    NesEmulator_hard_reset(app.emulator);
  else
    NesEmulator_soft_reset(app.emulator);
  app.frame_deadline = 0;
  g_mutex_unlock(&app.core_mutex);

  clear_audio_queue();
  atomic_store(&app.paused, was_paused);
  set_status(hard ? "Hard reset completed" : "Soft reset completed");
}

static void soft_reset(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  reset_emulation(FALSE);
}

static void hard_reset(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  reset_emulation(TRUE);
}

static void toggle_fullscreen(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  if (!app.fullscreen)
    gtk_window_fullscreen(GTK_WINDOW(app.window));
  else
    gtk_window_unfullscreen(GTK_WINDOW(app.window));
  app.fullscreen = !app.fullscreen;
  if (app.fullscreen_item)
    gtk_check_menu_item_set_active(
      GTK_CHECK_MENU_ITEM(app.fullscreen_item), app.fullscreen
    );
}

static void fullscreen_toggled(GtkCheckMenuItem *item, gpointer data) {
  (void)data;
  gboolean wanted = gtk_check_menu_item_get_active(item);
  if (wanted != app.fullscreen)
    toggle_fullscreen(NULL, NULL);
}

static void set_region_from_settings(void) {
  if (!app.emulator)
    return;

  switch (app.region_override) {
    case 1:
      NesEmulator_force_region(app.emulator, NTSC);
      break;
    case 2:
      NesEmulator_force_region(app.emulator, PAL);
      break;
    case 3:
      NesEmulator_force_region(app.emulator, DENDY);
      break;
    default:
      app.emulator->forced_region_given = false;
      break;
  }
}

static void load_rom_path(const char *path) {
  if (!path || !*path)
    return;

  GStatBuf rom_stat;
  if (
    !g_file_test(path, G_FILE_TEST_IS_REGULAR) ||
    g_stat(path, &rom_stat) != 0 || rom_stat.st_size < 16 ||
    rom_stat.st_size > 512LL * 1024LL * 1024LL
  ) {
    set_status(
      "Invalid ROM file or unsupported file size (16 bytes to 512 MiB)"
    );
    return;
  }

  if (!app.emulator) {
    app.emulator = NesEmulator_new(AUDIO_RATE, on_audio, on_frame);
    if (!app.emulator) {
      set_status("Could not initialize the NES emulator");
      return;
    }
  }

  if (app.emulation_thread) {
    atomic_store(&app.running, false);
    g_thread_join(app.emulation_thread);
    app.emulation_thread = NULL;
  }

  atomic_store(&app.running, true);
  atomic_store(&app.paused, true);
  if (atomic_load(&app.loaded))
    NesEmulator_unload(app.emulator);
  atomic_store(&app.loaded, false);
  clear_audio_queue();
  app.frame_deadline = 0;

  set_region_from_settings();

  const char *error = NULL;
  g_mutex_lock(&app.core_mutex);
  NesEmulator_load_game_file(app.emulator, (char *)path, &error);
  if (!error)
    NesEmulator_change_audio_rate(
      app.emulator,
      audio_rate_for_speed(
        atomic_load_explicit(&app.speed_tenths, memory_order_relaxed)
      )
    );
  g_mutex_unlock(&app.core_mutex);
  if (error) {
    set_status(error);
    return;
  }

  if (!isfinite(app.emulator->FRAME_RATE) || app.emulator->FRAME_RATE <= 0.0) {
    set_status("ROM reported an invalid frame rate");
    return;
  }

  int speed_tenths =
    atomic_load_explicit(&app.speed_tenths, memory_order_relaxed);
  atomic_store_explicit(
    &app.frame_period_us,
    (gint64)(10000000.0 / (app.emulator->FRAME_RATE * speed_tenths)),
    memory_order_relaxed
  );
  g_free(app.rom_path);
  app.rom_path     = g_strdup(path);
  gchar *base_name = g_path_get_basename(path);
  gtk_label_set_text(GTK_LABEL(app.rom_label), base_name);

  atomic_store(&app.loaded, true);
  atomic_store(&app.paused, false);
  app.fps_started = g_get_monotonic_time();
  atomic_store(&app.frame_count, 0);

  g_mutex_lock(&app.core_mutex);
  unsigned mapper = NesEmulator_get_current_mapper(app.emulator);
  g_mutex_unlock(&app.core_mutex);

  app.emulation_thread =
    g_thread_new("nes-emulation", emulation_worker, app.emulator);

  if (app.audio_device)
    SDL_PauseAudioDevice(app.audio_device, 0);

  char message[160];
  g_snprintf(
    message,
    sizeof(message),
    "Loaded %s  |  %.5f FPS  |  Mapper %03X",
    base_name,
    app.emulator->FRAME_RATE,
    mapper
  );
  set_status(message);
  g_free(base_name);
}

static void open_rom(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  GtkWidget *dialog = gtk_file_chooser_dialog_new(
    "Open NES ROM",
    GTK_WINDOW(app.window),
    GTK_FILE_CHOOSER_ACTION_OPEN,
    "_Cancel",
    GTK_RESPONSE_CANCEL,
    "_Open",
    GTK_RESPONSE_ACCEPT,
    NULL
  );

  GtkFileFilter *filter = gtk_file_filter_new();
  gtk_file_filter_set_name(filter, "NES ROM images (*.nes)");
  gtk_file_filter_add_pattern(filter, "*.nes");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);

  if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
    char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    load_rom_path(filename);
    g_free(filename);
  }
  gtk_widget_destroy(dialog);
}

static void save_battery(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  if (!app.emulator || !atomic_load(&app.loaded)) {
    set_status("Load a game before exporting save data");
    return;
  }

  g_mutex_lock(&app.core_mutex);
  size qty = NesEmulator_get_save_data_size(app.emulator);
  g_mutex_unlock(&app.core_mutex);
  if (!qty || qty > 64u * 1024u * 1024u) {
    set_status("This game has no battery-backed save data");
    return;
  }

  guint8 *buffer = g_try_malloc(qty);
  if (!buffer) {
    set_status("Not enough memory to export save data");
    return;
  }
  g_mutex_lock(&app.core_mutex);
  gboolean save_ok = NesEmulator_get_save_data(app.emulator, buffer, qty);
  g_mutex_unlock(&app.core_mutex);
  if (!save_ok) {
    g_free(buffer);
    set_status("Could not export save data");
    return;
  }

  GtkWidget *dialog = gtk_file_chooser_dialog_new(
    "Export Battery Save",
    GTK_WINDOW(app.window),
    GTK_FILE_CHOOSER_ACTION_SAVE,
    "_Cancel",
    GTK_RESPONSE_CANCEL,
    "_Save",
    GTK_RESPONSE_ACCEPT,
    NULL
  );
  gtk_file_chooser_set_do_overwrite_confirmation(
    GTK_FILE_CHOOSER(dialog), TRUE
  );
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "game.sav");

  if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
    char   *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    GError *error    = NULL;
    if (!g_file_set_contents(filename, (const char *)buffer, qty, &error)) {
      set_status(error ? error->message : "Save export failed");
      if (error)
        g_error_free(error);
    } else {
      set_status("Battery save exported");
    }
    g_free(filename);
  }
  gtk_widget_destroy(dialog);
  g_free(buffer);
}

static void import_battery(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  if (!app.emulator || !atomic_load(&app.loaded)) {
    set_status("Load a game before importing save data");
    return;
  }

  GtkWidget *dialog = gtk_file_chooser_dialog_new(
    "Import Battery Save",
    GTK_WINDOW(app.window),
    GTK_FILE_CHOOSER_ACTION_OPEN,
    "_Cancel",
    GTK_RESPONSE_CANCEL,
    "_Open",
    GTK_RESPONSE_ACCEPT,
    NULL
  );

  if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
    char    *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    GStatBuf save_stat;
    g_mutex_lock(&app.core_mutex);
    size expected_size = NesEmulator_get_save_data_size(app.emulator);
    g_mutex_unlock(&app.core_mutex);

    if (
      !expected_size || expected_size > 64u * 1024u * 1024u ||
      !g_file_test(filename, G_FILE_TEST_IS_REGULAR) ||
      g_stat(filename, &save_stat) != 0 || save_stat.st_size < 0 ||
      (guint64)save_stat.st_size != (guint64)expected_size
    ) {
      set_status(
        "Save file has an invalid size or this game has no battery data"
      );
    } else {
      gchar  *contents = NULL;
      gsize   length   = 0;
      GError *error    = NULL;
      if (g_file_get_contents(filename, &contents, &length, &error)) {
        g_mutex_lock(&app.core_mutex);
        gboolean import_ok = length == expected_size &&
                             NesEmulator_load_save_data(
                               app.emulator, (const u8 *)contents, length
                             );
        g_mutex_unlock(&app.core_mutex);
        set_status(
          import_ok ? "Battery save imported"
                    : "Save data is incompatible with this game"
        );
        g_free(contents);
      } else {
        set_status(error ? error->message : "Could not read save data");
        if (error)
          g_error_free(error);
      }
    }
    g_free(filename);
  }
  gtk_widget_destroy(dialog);
}

static void volume_changed(GtkRange *range, gpointer data) {
  (void)data;
  int value = (int)(gtk_range_get_value(range) * 10.0);
  atomic_store(&app.volume_milli, value);
}

static void mute_toggled(GtkToggleButton *button, gpointer data) {
  (void)data;
  atomic_store(&app.muted, gtk_toggle_button_get_active(button));
}

static void scale_changed(GtkComboBox *combo, gpointer data) {
  (void)data;
  if (app.crt_filter) {
    app.scale_mode = SCALE_MODE_4_3;
    if (gtk_combo_box_get_active(combo) != SCALE_MODE_4_3)
      gtk_combo_box_set_active(combo, SCALE_MODE_4_3);
  } else {
    app.scale_mode = (ScaleMode)gtk_combo_box_get_active(combo);
  }
  if (app.drawing_area)
    gtk_widget_queue_draw(app.drawing_area);
}

static void crt_toggled(GtkToggleButton *button, gpointer data) {
  (void)data;
  app.crt_filter = gtk_toggle_button_get_active(button);
  if (app.crt_filter) {
    app.scale_mode = SCALE_MODE_4_3;
    if (app.scale_combo)
      gtk_combo_box_set_active(GTK_COMBO_BOX(app.scale_combo), SCALE_MODE_4_3);
  }
  if (app.scale_combo)
    gtk_widget_set_sensitive(app.scale_combo, !app.crt_filter);
  if (app.drawing_area)
    gtk_widget_queue_draw(app.drawing_area);
}

static void blur_toggled(GtkToggleButton *button, gpointer data) {
  (void)data;
  app.smooth_filter = gtk_toggle_button_get_active(button);
  if (app.drawing_area)
    gtk_widget_queue_draw(app.drawing_area);
}

static void region_changed(GtkComboBox *combo, gpointer data) {
  (void)data;

  app.region_override = gtk_combo_box_get_active(combo);

  if (atomic_load(&app.loaded))
    set_status("Region changes apply to the next ROM load");
}

static GtkWidget *make_menu_item(
  GtkWidget *menu, const char *label, GCallback callback, gpointer data
) {
  GtkWidget *item = gtk_menu_item_new_with_label(label);
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
  if (callback)
    g_signal_connect(item, "activate", callback, data);
  return item;
}

static GtkWidget *make_separator(void) {
  return gtk_separator_menu_item_new();
}

static GtkWidget *build_menu_bar(void) {
  GtkWidget *bar = gtk_menu_bar_new();

  GtkWidget *file_root = gtk_menu_item_new_with_label("File");
  GtkWidget *file_menu = gtk_menu_new();
  gtk_menu_item_set_submenu(GTK_MENU_ITEM(file_root), file_menu);
  make_menu_item(file_menu, "Open ROM…", G_CALLBACK(open_rom), NULL);
  make_menu_item(
    file_menu, "Import battery save…", G_CALLBACK(import_battery), NULL
  );
  make_menu_item(
    file_menu, "Export battery save…", G_CALLBACK(save_battery), NULL
  );
  gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), make_separator());
  make_menu_item(file_menu, "Quit", G_CALLBACK(quit_app), NULL);
  gtk_menu_shell_append(GTK_MENU_SHELL(bar), file_root);

  GtkWidget *emu_root = gtk_menu_item_new_with_label("Emulation");
  GtkWidget *emu_menu = gtk_menu_new();
  gtk_menu_item_set_submenu(GTK_MENU_ITEM(emu_root), emu_menu);
  app.pause_item = gtk_check_menu_item_new_with_label("Pause");
  gtk_menu_shell_append(GTK_MENU_SHELL(emu_menu), app.pause_item);
  g_signal_connect(app.pause_item, "toggled", G_CALLBACK(pause_toggled), NULL);
  make_menu_item(emu_menu, "Soft reset", G_CALLBACK(soft_reset), NULL);
  make_menu_item(emu_menu, "Hard reset", G_CALLBACK(hard_reset), NULL);
  gtk_menu_shell_append(GTK_MENU_SHELL(emu_menu), make_separator());

  GtkWidget *speed_root = gtk_menu_item_new_with_label("Speed");
  GtkWidget *speed_menu = gtk_menu_new();
  gtk_menu_item_set_submenu(GTK_MENU_ITEM(speed_root), speed_menu);
  GSList *speed_group = NULL;
  int     selected_speed =
    atomic_load_explicit(&app.speed_tenths, memory_order_relaxed);
  for (guint i = 0; i < G_N_ELEMENTS(speed_values_tenths); i++) {
    app.speed_items[i] =
      gtk_radio_menu_item_new_with_label(speed_group, speed_labels[i]);
    speed_group =
      gtk_radio_menu_item_get_group(GTK_RADIO_MENU_ITEM(app.speed_items[i]));
    gtk_menu_shell_append(GTK_MENU_SHELL(speed_menu), app.speed_items[i]);
    if (speed_values_tenths[i] == selected_speed)
      gtk_check_menu_item_set_active(
        GTK_CHECK_MENU_ITEM(app.speed_items[i]), TRUE
      );
    g_signal_connect(
      app.speed_items[i],
      "toggled",
      G_CALLBACK(speed_item_toggled),
      GINT_TO_POINTER(speed_values_tenths[i])
    );
  }
  gtk_menu_shell_append(GTK_MENU_SHELL(emu_menu), speed_root);
  gtk_menu_shell_append(GTK_MENU_SHELL(bar), emu_root);

  GtkWidget *view_root = gtk_menu_item_new_with_label("View");
  GtkWidget *view_menu = gtk_menu_new();
  gtk_menu_item_set_submenu(GTK_MENU_ITEM(view_root), view_menu);
  app.fullscreen_item = gtk_check_menu_item_new_with_label("Fullscreen");
  gtk_menu_shell_append(GTK_MENU_SHELL(view_menu), app.fullscreen_item);
  g_signal_connect(
    app.fullscreen_item, "toggled", G_CALLBACK(fullscreen_toggled), NULL
  );
  gtk_menu_shell_append(GTK_MENU_SHELL(bar), view_root);

  return bar;
}

static GtkWidget *build_player_mapping_grid(guint player);
static void       reset_keymap_clicked(GtkButton *button, gpointer data);

static GtkWidget *build_settings_dialog(void) {
  GtkWidget *dialog = gtk_dialog_new_with_buttons(
    "Preferences",
    GTK_WINDOW(app.window),
    GTK_DIALOG_MODAL,
    "_Close",
    GTK_RESPONSE_CLOSE,
    NULL
  );
  gtk_window_set_default_size(GTK_WINDOW(dialog), 440, 330);

  GtkWidget *content  = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
  GtkWidget *notebook = gtk_notebook_new();
  gtk_container_set_border_width(GTK_CONTAINER(notebook), 12);
  gtk_box_pack_start(GTK_BOX(content), notebook, TRUE, TRUE, 0);

  GtkWidget *video = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(video), 14);
  gtk_grid_set_column_spacing(GTK_GRID(video), 18);
  gtk_container_set_border_width(GTK_CONTAINER(video), 18);

  GtkWidget *scale_label = gtk_label_new("Scaling mode");
  gtk_widget_set_halign(scale_label, GTK_ALIGN_START);
  app.scale_combo = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(
    GTK_COMBO_BOX_TEXT(app.scale_combo), "4:3 (default)"
  );
  gtk_combo_box_text_append_text(
    GTK_COMBO_BOX_TEXT(app.scale_combo), "Fit to window"
  );
  gtk_combo_box_text_append_text(
    GTK_COMBO_BOX_TEXT(app.scale_combo), "Integer scaling"
  );
  gtk_combo_box_set_active(GTK_COMBO_BOX(app.scale_combo), app.scale_mode);
  g_signal_connect(app.scale_combo, "changed", G_CALLBACK(scale_changed), NULL);
  gtk_grid_attach(GTK_GRID(video), scale_label, 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(video), app.scale_combo, 1, 0, 1, 1);

  app.blur_check =
    gtk_check_button_new_with_label("Smooth image filtering (soft blur)");
  gtk_toggle_button_set_active(
    GTK_TOGGLE_BUTTON(app.blur_check), app.smooth_filter
  );
  g_signal_connect(app.blur_check, "toggled", G_CALLBACK(blur_toggled), NULL);
  gtk_grid_attach(GTK_GRID(video), app.blur_check, 1, 1, 1, 1);

  app.crt_check = gtk_check_button_new_with_label("CRT Filter (4:3 display)");
  gtk_toggle_button_set_active(
    GTK_TOGGLE_BUTTON(app.crt_check), app.crt_filter
  );
  g_signal_connect(app.crt_check, "toggled", G_CALLBACK(crt_toggled), NULL);
  gtk_grid_attach(GTK_GRID(video), app.crt_check, 1, 2, 1, 1);
  gtk_widget_set_sensitive(app.scale_combo, !app.crt_filter);

  GtkWidget *region_label = gtk_label_new("Region override");
  gtk_widget_set_halign(region_label, GTK_ALIGN_START);
  app.region_combo = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(
    GTK_COMBO_BOX_TEXT(app.region_combo), "ROM default"
  );
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.region_combo), "NTSC");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.region_combo), "PAL");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(app.region_combo), "Dendy");
  gtk_combo_box_set_active(
    GTK_COMBO_BOX(app.region_combo), app.region_override
  );
  g_signal_connect(
    app.region_combo, "changed", G_CALLBACK(region_changed), NULL
  );
  gtk_grid_attach(GTK_GRID(video), region_label, 0, 3, 1, 1);
  gtk_grid_attach(GTK_GRID(video), app.region_combo, 1, 3, 1, 1);

  gtk_notebook_append_page(
    GTK_NOTEBOOK(notebook), video, gtk_label_new("Video")
  );

  GtkWidget *audio = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(audio), 16);
  gtk_grid_set_column_spacing(GTK_GRID(audio), 18);
  gtk_container_set_border_width(GTK_CONTAINER(audio), 18);

  GtkWidget *volume_label = gtk_label_new("Output volume");
  gtk_widget_set_halign(volume_label, GTK_ALIGN_START);
  app.volume_scale =
    gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 150, 5);
  gtk_range_set_value(GTK_RANGE(app.volume_scale), 100);
  gtk_scale_set_value_pos(GTK_SCALE(app.volume_scale), GTK_POS_RIGHT);
  g_signal_connect(
    app.volume_scale, "value-changed", G_CALLBACK(volume_changed), NULL
  );
  gtk_grid_attach(GTK_GRID(audio), volume_label, 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(audio), app.volume_scale, 1, 0, 1, 1);

  app.mute_check = gtk_check_button_new_with_label("Mute audio");
  g_signal_connect(app.mute_check, "toggled", G_CALLBACK(mute_toggled), NULL);
  gtk_grid_attach(GTK_GRID(audio), app.mute_check, 1, 1, 1, 1);

  GtkWidget *audio_info = gtk_label_new("48,000 Hz · 32-bit float · mono");
  gtk_widget_set_halign(audio_info, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(audio), audio_info, 1, 2, 1, 1);
  gtk_notebook_append_page(
    GTK_NOTEBOOK(notebook), audio, gtk_label_new("Audio")
  );

  GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(controls), 18);
  GtkWidget *players = gtk_notebook_new();
  GtkWidget *player1 = build_player_mapping_grid(0);
  GtkWidget *player2 = build_player_mapping_grid(1);
  gtk_container_set_border_width(GTK_CONTAINER(player1), 10);
  gtk_container_set_border_width(GTK_CONTAINER(player2), 10);
  gtk_notebook_append_page(
    GTK_NOTEBOOK(players), player1, gtk_label_new("Player 1")
  );
  gtk_notebook_append_page(
    GTK_NOTEBOOK(players), player2, gtk_label_new("Player 2")
  );
  gtk_box_pack_start(GTK_BOX(controls), players, TRUE, TRUE, 0);
  GtkWidget *reset_keys = gtk_button_new_with_label("Restore default mappings");
  g_signal_connect(
    reset_keys, "clicked", G_CALLBACK(reset_keymap_clicked), NULL
  );
  gtk_widget_set_halign(reset_keys, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(controls), reset_keys, FALSE, FALSE, 0);
  gtk_notebook_append_page(
    GTK_NOTEBOOK(notebook), controls, gtk_label_new("Controls")
  );

  GtkWidget *about = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(about), 18);
  GtkWidget *about_text = gtk_label_new(
    "<span size='xx-large' weight='bold'>nanoNES</span>\n"
    "<span size='small' foreground='#aab3c7'>"
    "A native Nintendo Entertainment System emulator"
    "</span>\n\n"
    "<b>Developed by</b>\n"
    "Ali Ahmad (@im-ali-ahmad)\n\n"
    "<b>Project</b>\n"
    "Open-source NES emulation project\n\n"
    "<b>Technology</b>\n"
    "GTK 3 · SDL2 · Native NES Core\n\n"
    "<b>License</b>\n"
    "MIT License\n\n"
    "<b>Source Code</b>\n"
    "<a href='https://github.com/im-ali-ahmad'>"
    "github.com/im-ali-ahmad</a>\n\n"
    "<span size='small' foreground='#8993a8'>"
    "Copyright © Ali Ahmad\n"
    "Built with open-source software."
    "</span>"
  );

  gtk_label_set_use_markup(GTK_LABEL(about_text), TRUE);
  gtk_label_set_selectable(GTK_LABEL(about_text), TRUE);
  gtk_label_set_xalign(GTK_LABEL(about_text), 0.0f);
  gtk_label_set_line_wrap(GTK_LABEL(about_text), TRUE);
  gtk_label_set_track_visited_links(GTK_LABEL(about_text), TRUE);
  gtk_box_pack_start(GTK_BOX(about), about_text, FALSE, FALSE, 0);
  gtk_notebook_append_page(
    GTK_NOTEBOOK(notebook), about, gtk_label_new("About")
  );

  gtk_widget_show_all(dialog);
  return dialog;
}

static void show_settings(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;

  GtkWidget *dialog = build_settings_dialog();

  gtk_dialog_run(GTK_DIALOG(dialog));
  gtk_widget_destroy(dialog);

  app.region_combo = NULL;
  app.scale_combo  = NULL;
  app.volume_scale = NULL;
  app.mute_check   = NULL;
  app.blur_check   = NULL;
  app.crt_check    = NULL;
}

static gboolean
key_to_button(guint keyval, unsigned *player, NesButton *button) {
  for (guint p = 0; p < 2; p++)
    for (guint b = 0; b < 8; b++)
      if (app.keymap[p][b] == keyval) {
        *player = p;
        *button = button_values[b];
        return TRUE;
      }
  return FALSE;
}

static gboolean
key_press(GtkWidget *widget, GdkEventKey *event, gpointer data) {
  (void)widget;
  (void)data;
  if (event->keyval == GDK_KEY_Escape && app.fullscreen) {
    toggle_fullscreen(NULL, NULL);
    return TRUE;
  }
  if (event->keyval == GDK_KEY_space) {
    set_paused(!atomic_load(&app.paused));
    return TRUE;
  }
  if (event->keyval == GDK_KEY_F5) {
    reset_emulation(FALSE);
    return TRUE;
  }
  if (event->keyval == GDK_KEY_F6) {
    reset_emulation(TRUE);
    return TRUE;
  }
  unsigned  player;
  NesButton button;
  if (
    atomic_load(&app.loaded) && key_to_button(event->keyval, &player, &button)
  ) {
    g_mutex_lock(&app.core_mutex);
    NesEmulator_set_button_state(app.emulator, player == 1, button, true);
    g_mutex_unlock(&app.core_mutex);
    return TRUE;
  }
  return FALSE;
}

static gboolean
key_release(GtkWidget *widget, GdkEventKey *event, gpointer data) {
  (void)widget;
  (void)data;
  unsigned  player;
  NesButton button;
  if (
    atomic_load(&app.loaded) && key_to_button(event->keyval, &player, &button)
  ) {
    g_mutex_lock(&app.core_mutex);
    NesEmulator_set_button_state(app.emulator, player == 1, button, false);
    g_mutex_unlock(&app.core_mutex);
    return TRUE;
  }
  return FALSE;
}

static gboolean
focus_lost(GtkWidget *widget, GdkEventFocus *event, gpointer data) {
  (void)widget;
  (void)event;
  (void)data;
  release_all_buttons();
  return FALSE;
}

typedef struct {
  guint      player;
  guint      button;
  GtkWidget *label;
} KeyCapture;

static void free_key_capture(gpointer data, GClosure *closure) {
  (void)closure;
  g_free(data);
}

static gboolean
capture_key_event(GtkWidget *dialog, GdkEventKey *event, gpointer data) {
  KeyCapture *capture = data;
  guint       key     = event->keyval;
  if (key == GDK_KEY_Escape) {
    gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
    return TRUE;
  }
  if (
    key == GDK_KEY_Shift_L || key == GDK_KEY_Shift_R ||
    key == GDK_KEY_Control_L || key == GDK_KEY_Control_R ||
    key == GDK_KEY_Alt_L || key == GDK_KEY_Alt_R || key == GDK_KEY_Super_L ||
    key == GDK_KEY_Super_R || key == GDK_KEY_space || key == GDK_KEY_F5 ||
    key == GDK_KEY_F6
  )
    return TRUE;
  for (guint p = 0; p < 2; p++)
    for (guint b = 0; b < 8; b++)
      if (
        (p != capture->player || b != capture->button) &&
        app.keymap[p][b] == key
      ) {
        gtk_label_set_text(
          GTK_LABEL(capture->label), "Already assigned — choose another key."
        );
        return TRUE;
      }
  app.keymap[capture->player][capture->button] = key;
  save_keymap();
  gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
  return TRUE;
}

static void remap_button(GtkButton *button, gpointer data) {
  (void)button;
  KeyCapture *capture = data;
  char        title[96];
  g_snprintf(
    title,
    sizeof(title),
    "Map Player %u · %s",
    capture->player + 1,
    button_names[capture->button]
  );
  GtkWidget *dialog = gtk_dialog_new_with_buttons(
    title,
    GTK_WINDOW(app.window),
    GTK_DIALOG_MODAL,
    "_Cancel",
    GTK_RESPONSE_CANCEL,
    NULL
  );
  gtk_window_set_default_size(GTK_WINDOW(dialog), 360, 130);
  GtkWidget *label = gtk_label_new("Press the key to assign.\nEscape cancels.");
  gtk_widget_set_margin_start(label, 22);
  gtk_widget_set_margin_end(label, 22);
  gtk_widget_set_margin_top(label, 22);
  gtk_widget_set_margin_bottom(label, 22);
  gtk_box_pack_start(
    GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
    label,
    TRUE,
    TRUE,
    0
  );
  KeyCapture local = *capture;
  local.label      = label;
  g_signal_connect(
    dialog, "key-press-event", G_CALLBACK(capture_key_event), &local
  );
  gtk_widget_show_all(dialog);
  gtk_widget_set_can_focus(dialog, TRUE);
  gtk_widget_grab_focus(dialog);
  gtk_dialog_run(GTK_DIALOG(dialog));
  gtk_widget_destroy(dialog);
  gtk_label_set_text(
    GTK_LABEL(capture->label),
    key_name(app.keymap[capture->player][capture->button])
  );
}

static void reset_keymap_clicked(GtkButton *button, gpointer data) {
  (void)data;
  memcpy(app.keymap, default_keymap, sizeof(app.keymap));
  save_keymap();
  set_status("Default controller mappings restored");
  gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(button)));
}

static GtkWidget *build_player_mapping_grid(guint player) {
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(grid), 9);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 14);
  for (guint b = 0; b < 8; b++) {
    GtkWidget *name = gtk_label_new(button_names[b]);
    gtk_widget_set_halign(name, GTK_ALIGN_START);
    GtkWidget *value = gtk_label_new(key_name(app.keymap[player][b]));
    gtk_label_set_width_chars(GTK_LABEL(value), 14);
    GtkWidget  *change  = gtk_button_new_with_label("Change");
    KeyCapture *capture = g_new0(KeyCapture, 1);
    capture->player     = player;
    capture->button     = b;
    capture->label      = value;
    g_signal_connect_data(
      change, "clicked", G_CALLBACK(remap_button), capture, free_key_capture, 0
    );
    gtk_grid_attach(GTK_GRID(grid), name, 0, b, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), value, 1, b, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), change, 2, b, 1, 1);
  }
  return grid;
}

static void on_destroy(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;
  app.closing = TRUE;
  atomic_store(&app.running, false);
  if (app.emulation_thread) {
    g_thread_join(app.emulation_thread);
    app.emulation_thread = NULL;
  }
  if (app.audio_device) {
    SDL_PauseAudioDevice(app.audio_device, 1);
    SDL_CloseAudioDevice(app.audio_device);
    app.audio_device = 0;
  }
  if (app.emulator) {
    NesEmulator_unload(app.emulator);
    NesEmulator_dump(app.emulator);
    app.emulator = NULL;
  }
  if (app.draw_timer)
    g_source_remove(app.draw_timer);
  if (app.status_timer)
    g_source_remove(app.status_timer);
  g_free(app.rom_path);
  g_mutex_clear(&app.frame_mutex);
  g_mutex_clear(&app.core_mutex);
  SDL_Quit();
  gtk_main_quit();
}

static void apply_css(void) {
  const char *css =
    "window { background: #10131d; color: #edf0fa; }"
    "headerbar, .menubar { background: #252c40; color: #f1f3fb; border: 0; }"
    "menubar { padding: 5px 10px; }"
    "menubar menuitem { padding: 8px 14px; border-radius: 8px; }"
    "menu, popover { background: #20283a; color: #edf0fa; border: 1px solid "
    "#46516b; }"
    "button { background: linear-gradient(to bottom, #39445e, #29344b); color: "
    "#f4f6ff; border: 1px solid #52617e; border-radius: 10px; padding: 8px "
    "14px; box-shadow: 0 3px 12px alpha(#050812, 0.35); }"
    "button:hover { background: linear-gradient(to bottom, #526486, #34435f); "
    "border-color: #8295bb; }"
    "button:active { background: #202b40; }"
    "entry, spinbutton, combobox { background: #1b2334; color: #f1f3fb; "
    "border: 1px solid #3d4b68; border-radius: 8px; }"
    "notebook { background: #171e2d; border: 1px solid #303c55; border-radius: "
    "12px; padding: 6px; }"
    "notebook header { background: #20283a; border-radius: 9px; }"
    "notebook tab { padding: 8px 16px; }"
    "frame { border: 1px solid #34415c; border-radius: 12px; }"
    "label { color: #e5eaf7; }"
    ".toolbar { background: #20283a; border-bottom: 1px solid #39445d; }"
    ".statusbar { background: #171e2c; color: #aebbd4; padding: 9px 14px; "
    "border-top: 1px solid #303b52; }"
    ".rom-title { font-weight: bold; font-size: 14px; color: #c9d8ff; }"
    "dialog { background: #171e2c; color: #edf0fa; }"
    "scale highlight { background: #91a9e8; }"
    "checkbutton check { border-radius: 5px; background: #263149; border: 1px "
    "solid #64769b; }";
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_data(provider, css, -1, NULL);
  gtk_style_context_add_provider_for_screen(
    gdk_screen_get_default(),
    GTK_STYLE_PROVIDER(provider),
    GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
  );
  g_object_unref(provider);
}

static GtkWidget *
toolbar_button(const char *label, const char *tooltip, GCallback callback) {
  GtkWidget *button = gtk_button_new_with_label(label);
  gtk_widget_set_tooltip_text(button, tooltip);
  g_signal_connect(button, "clicked", callback, NULL);
  return button;
}

static void create_window(void) {
  app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(app.window), "NES Emulator");
  gtk_window_set_default_size(GTK_WINDOW(app.window), 960, 720);
  gtk_window_set_position(GTK_WINDOW(app.window), GTK_WIN_POS_CENTER);
  gtk_container_set_border_width(GTK_CONTAINER(app.window), 0);
  g_signal_connect(app.window, "destroy", G_CALLBACK(on_destroy), NULL);
  g_signal_connect(app.window, "key-press-event", G_CALLBACK(key_press), NULL);
  g_signal_connect(
    app.window, "key-release-event", G_CALLBACK(key_release), NULL
  );
  g_signal_connect(app.window, "focus-out-event", G_CALLBACK(focus_lost), NULL);

  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(app.window), root);

  gtk_box_pack_start(GTK_BOX(root), build_menu_bar(), FALSE, FALSE, 0);

  GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_container_set_border_width(GTK_CONTAINER(toolbar), 10);
  gtk_style_context_add_class(gtk_widget_get_style_context(toolbar), "toolbar");
  gtk_box_pack_start(GTK_BOX(root), toolbar, FALSE, FALSE, 0);

  gtk_box_pack_start(
    GTK_BOX(toolbar),
    toolbar_button("Open ROM", "Load a .nes ROM", G_CALLBACK(open_rom)),
    FALSE,
    FALSE,
    0
  );
  gtk_box_pack_start(
    GTK_BOX(toolbar),
    toolbar_button(
      "Soft reset", "Reset CPU and emulator state", G_CALLBACK(soft_reset)
    ),
    FALSE,
    FALSE,
    0
  );
  gtk_box_pack_start(
    GTK_BOX(toolbar),
    toolbar_button(
      "Hard reset", "Perform a hard reset", G_CALLBACK(hard_reset)
    ),
    FALSE,
    FALSE,
    0
  );
  gtk_box_pack_start(
    GTK_BOX(toolbar),
    toolbar_button(
      "Preferences",
      "Configure video, audio and controls",
      G_CALLBACK(show_settings)
    ),
    FALSE,
    FALSE,
    0
  );

  app.rom_label = gtk_label_new("No game loaded");
  gtk_style_context_add_class(
    gtk_widget_get_style_context(app.rom_label), "rom-title"
  );
  gtk_widget_set_halign(app.rom_label, GTK_ALIGN_END);
  gtk_box_pack_end(GTK_BOX(toolbar), app.rom_label, TRUE, TRUE, 8);

  app.drawing_area = gtk_drawing_area_new();
  gtk_widget_set_hexpand(app.drawing_area, TRUE);
  gtk_widget_set_vexpand(app.drawing_area, TRUE);
  gtk_widget_set_size_request(app.drawing_area, 512, 480);
  g_signal_connect(app.drawing_area, "draw", G_CALLBACK(draw_frame), NULL);
  gtk_box_pack_start(GTK_BOX(root), app.drawing_area, TRUE, TRUE, 0);

  app.status = gtk_label_new("Ready · Open a NES ROM to begin");
  gtk_label_set_xalign(GTK_LABEL(app.status), 0.0f);
  gtk_style_context_add_class(
    gtk_widget_get_style_context(app.status), "statusbar"
  );
  gtk_box_pack_start(GTK_BOX(root), app.status, FALSE, FALSE, 0);

  app.draw_timer   = g_timeout_add(16, queue_redraw, NULL);
  app.status_timer = g_timeout_add(500, update_status, NULL);
}

static gboolean initialize_audio(void) {
  if (SDL_Init(SDL_INIT_AUDIO) != 0) {
    g_printerr("SDL audio initialization failed: %s\n", SDL_GetError());
    return FALSE;
  }

  SDL_AudioSpec desired  = {0};
  SDL_AudioSpec obtained = {0};
  desired.freq           = AUDIO_RATE;
  desired.format         = AUDIO_F32SYS;
  desired.channels       = 1;
  desired.samples        = AUDIO_SAMPLES;
  desired.callback       = audio_callback;

  app.audio_device = SDL_OpenAudioDevice(NULL, 0, &desired, &obtained, 0);
  if (!app.audio_device) {
    g_printerr("Audio device initialization failed: %s\n", SDL_GetError());
    return FALSE;
  }

  if (
    obtained.freq != AUDIO_RATE || obtained.format != AUDIO_F32SYS ||
    obtained.channels != 1
  ) {
    g_printerr(
      "Audio device did not accept the required 48 kHz float mono format\n"
    );
    SDL_CloseAudioDevice(app.audio_device);
    app.audio_device = 0;
    return FALSE;
  }

  SDL_PauseAudioDevice(app.audio_device, 0);
  return TRUE;
}

int main(int argc, char **argv) {
  const char *rom_path        = NULL;
  int         region_override = 0;
  int         volume          = 100;
  int         speed_tenths    = 10;
  gboolean    speed_given     = FALSE;
  gboolean    crt_filter      = FALSE;
  gboolean    smooth          = FALSE;
  gboolean    region_given    = FALSE;
  gboolean    volume_given    = FALSE;
  gboolean    rom_given       = FALSE;
  gboolean    options_enabled = TRUE;

  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];

    if (options_enabled && strcmp(arg, "--") == 0) {
      options_enabled = FALSE;
      continue;
    }

    if (options_enabled && strcmp(arg, "--help") == 0) {
      g_print(
        "%s  - %s\n"
        "%s - %s\n\n"
        "Usage: %s [ROM] [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --region <ntsc|pal|dendy>  Force video region\n"
        "  --crt                      Enable CRT filter (4:3)\n"
        "  --volume <0-150>           Set audio volume percentage\n"
        "  --speed <0.5|1|2|3|4>      Set emulation speed\n"
        "  --help                     Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s game.nes\n"
        "  %s game.nes --region pal\n"
        "  %s game.nes --crt --volume 120\n"
        "  %s game.nes --volume 150 --region ntsc --crt\n"
        "  %s game.nes --speed 2\n",
        NES_EMULATOR_APP_NAME,
        NES_EMULATOR_APP_VERSION,
        NES_EMULATOR_CORE_NAME,
        NES_EMULATOR_CORE_VERSION,
        argv[0],
        argv[0],
        argv[0],
        argv[0],
        argv[0],
        argv[0]
      );
      return 0;
    }

    if (
      options_enabled &&
      (strcmp(arg, "--region") == 0 || g_str_has_prefix(arg, "--region="))
    ) {
      if (region_given) {
        g_printerr("Error: --region specified more than once\n");
        return 2;
      }

      const char *value;

      if (arg[8] == '=') {
        value = arg + 9;
      } else {
        if (++i >= argc) {
          g_printerr("Error: --region requires a value\n");
          return 2;
        }
        value = argv[i];
      }

      if (strcmp(value, "ntsc") == 0) {
        region_override = 1;
      } else if (strcmp(value, "pal") == 0) {
        region_override = 2;
      } else if (strcmp(value, "dendy") == 0) {
        region_override = 3;
      } else {
        g_printerr(
          "Error: invalid region '%s'. Expected ntsc, pal or dendy\n", value
        );
        return 2;
      }

      region_given = TRUE;
      continue;
    }

    if (
      options_enabled &&
      (strcmp(arg, "--volume") == 0 || g_str_has_prefix(arg, "--volume="))
    ) {
      if (volume_given) {
        g_printerr("Error: --volume specified more than once\n");
        return 2;
      }

      const char *value;

      if (arg[8] == '=') {
        value = arg + 9;
      } else {
        if (++i >= argc) {
          g_printerr("Error: --volume requires a value\n");
          return 2;
        }
        value = argv[i];
      }

      char  *end    = NULL;
      gint64 parsed = g_ascii_strtoll(value, &end, 10);

      if (!value[0] || !end || *end != '\0' || parsed < 0 || parsed > 150) {
        g_printerr(
          "Error: invalid volume '%s'. Expected an integer from 0 to 150\n",
          value
        );
        return 2;
      }

      volume       = (int)parsed;
      volume_given = TRUE;
      continue;
    }

    if (
      options_enabled &&
      (strcmp(arg, "--speed") == 0 || g_str_has_prefix(arg, "--speed="))
    ) {
      if (speed_given) {
        g_printerr("Error: --speed specified more than once\n");
        return 2;
      }

      const char *value;
      if (strcmp(arg, "--speed") == 0) {
        if (++i >= argc) {
          g_printerr("Error: --speed requires a value\n");
          return 2;
        }
        value = argv[i];
      } else {
        value = arg + 8;
      }

      char  *end    = NULL;
      double parsed = g_ascii_strtod(value, &end);
      if (
        !value[0] || !end || *end != '\0' || !isfinite(parsed) ||
        parsed < 0.5 || parsed > 4.0
      ) {
        g_printerr(
          "Error: invalid speed '%s'. Expected 0.5, 1, 2, 3 or 4\n", value
        );
        return 2;
      }

      int parsed_tenths = (int)llround(parsed * 10.0);
      if (
        !is_supported_speed(parsed_tenths) ||
        fabs(parsed * 10.0 - parsed_tenths) > 1e-8
      ) {
        g_printerr(
          "Error: invalid speed '%s'. Expected 0.5, 1, 2, 3 or 4\n", value
        );
        return 2;
      }

      speed_tenths = parsed_tenths;
      speed_given  = TRUE;
      continue;
    }

    if (options_enabled && strcmp(arg, "--crt") == 0) {
      if (crt_filter) {
        g_printerr("Error: --crt specified more than once\n");
        return 2;
      }

      crt_filter = TRUE;
      continue;
    }

    if (options_enabled && strcmp(arg, "--smooth") == 0) {
      if (smooth) {
        g_printerr("Error: --smooth specified more than once\n");
        return 2;
      }

      smooth = TRUE;
      continue;
    }

    if (options_enabled && arg[0] == '-') {
      g_printerr("Error: unknown option '%s'\n", arg);
      return 2;
    }

    if (rom_given) {
      g_printerr("Error: multiple ROM files specified\n");
      return 2;
    }

    rom_path  = arg;
    rom_given = TRUE;
  }

  gtk_init(NULL, NULL);

  memset(&app, 0, sizeof(app));
  g_mutex_init(&app.frame_mutex);
  g_mutex_init(&app.core_mutex);

  load_keymap();

  atomic_init(&app.frame_count, 0);
  atomic_init(&app.audio_read, 0);
  atomic_init(&app.audio_write, 0);
  atomic_init(&app.running, true);
  atomic_init(&app.paused, false);
  atomic_init(&app.loaded, false);
  atomic_init(&app.muted, false);
  atomic_init(&app.volume_milli, volume * 10);
  atomic_init(&app.speed_tenths, speed_tenths);
  atomic_init(&app.frame_period_us, 0);

  app.scale_mode      = SCALE_MODE_4_3;
  app.region_override = region_override;
  app.crt_filter      = crt_filter;
  app.smooth_filter   = smooth;

  apply_css();

  if (!initialize_audio()) {
    GtkWidget *message = gtk_message_dialog_new(
      NULL,
      GTK_DIALOG_MODAL,
      GTK_MESSAGE_ERROR,
      GTK_BUTTONS_CLOSE,
      "Could not initialize audio output. Check your SDL2 audio configuration."
    );

    gtk_dialog_run(GTK_DIALOG(message));
    gtk_widget_destroy(message);

    g_mutex_clear(&app.frame_mutex);
    g_mutex_clear(&app.core_mutex);
    SDL_Quit();

    return 1;
  }

  app.emulator = NesEmulator_new(AUDIO_RATE, on_audio, on_frame);

  if (!app.emulator) {
    g_printerr("Could not create NES emulator instance\n");

    SDL_CloseAudioDevice(app.audio_device);
    SDL_Quit();

    g_mutex_clear(&app.frame_mutex);
    g_mutex_clear(&app.core_mutex);

    return 1;
  }

  NesEmulator_change_audio_rate(
    app.emulator, audio_rate_for_speed(speed_tenths)
  );

  create_window();
  gtk_widget_show_all(app.window);

  if (rom_path)
    load_rom_path(rom_path);

  gtk_main();
  return 0;
}
