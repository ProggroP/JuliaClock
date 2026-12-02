// Julia Clock -- watchface for emery and gabbro.
//
// Every minute has its own Julia set: the parameter c travels once in 12 hours
// just outside the main cardioid of the Mandelbrot set. Computed in fixed point,
// in small slices driven by a timer, and only for the upper half of the screen
// (Julia sets are point symmetric). canvas_update is the only drawing entry
// point.

#include <pebble.h>

// ---- Fractal ---------------------------------------------------------------
#define FIX_BITS           26                    // Q6.26
#define FIX_FOUR           (4 << FIX_BITS)
#define MAX_ITER           96
#define CARDIOID_PERCENT   104                   // >100 = slightly outside
#ifdef PBL_PLATFORM_EMERY
#define SPAN_MILLI         3350                  // view span over screen height; narrow screen, so wider
#else
#define SPAN_MILLI         3000
#endif
#define ITER_PER_BAND      2
#define ROWS_PER_SLICE     6
#define SLICES_PER_REDRAW  4
#define MINUTES_PER_LAP    720

// ---- Colours ----------------------------------------------------------------
#define SCHEME_COUNT       3
#define BAND_COUNT         8
#define COLOR_TEXT         GColorWhite
#define COLOR_OUTLINE      GColorBlack
#define COLOR_INSIDE       GColorBlackARGB8

// From outside (few iterations) inwards, then cycling from band 1.
static const uint8_t PALETTES[SCHEME_COUNT][BAND_COUNT] = {
  { // Ocean
    GColorBlackARGB8, GColorOxfordBlueARGB8, GColorDukeBlueARGB8, GColorCobaltBlueARGB8,
    GColorVividCeruleanARGB8, GColorElectricBlueARGB8, GColorWhiteARGB8, GColorPictonBlueARGB8 },
  { // Fire
    GColorBlackARGB8, GColorBulgarianRoseARGB8, GColorDarkCandyAppleRedARGB8, GColorRedARGB8,
    GColorOrangeARGB8, GColorChromeYellowARGB8, GColorYellowARGB8, GColorWindsorTanARGB8 },
  { // Violet
    GColorBlackARGB8, GColorImperialPurpleARGB8, GColorPurpleARGB8, GColorVividVioletARGB8,
    GColorShockingPinkARGB8, GColorRichBrilliantLavenderARGB8, GColorCelesteARGB8, GColorTiffanyBlueARGB8 },
};

// ---- Layout ----------------------------------------------------------------
#define TIME_FONT_KEY      FONT_KEY_LECO_42_NUMBERS
#define DATE_FONT_KEY      FONT_KEY_GOTHIC_24_BOLD
#define TIME_HEIGHT        46
#define DATE_HEIGHT        30
#define OUTLINE            2
#ifdef PBL_PLATFORM_EMERY
#define TIME_TOP           0      // gap between time and top edge
#define DATE_BOTTOM        2      // gap between date box and bottom edge
#else
#define TIME_TOP           12     // round: the chord is narrow near the top
#define DATE_BOTTOM        6
#endif

// ---- AppMessage ------------------------------------------------------------
// The watchface never sends anything, so the outbox stays minimal.
#define INBOX_SIZE         256
#define OUTBOX_SIZE        64

// ---- Settings ---------------------------------------------------------
// Append new fields at the END only.
#define SETTINGS_KEY       1
#define SETTINGS_VERSION   1

typedef struct {
  uint8_t version;
  uint8_t scheme;
} Settings;

static Window *s_window;
static Layer *s_canvas;
static GFont s_time_font;
static GFont s_date_font;
static Settings s_settings;

static uint8_t *s_pixels;          // upper half of the screen, one GColor8 per pixel
static int s_width, s_height, s_half;
static AppTimer *s_timer;
static int s_next_row, s_slices;
static int32_t s_cr, s_ci, s_half_step;
static uint32_t s_render_start;

static void settings_load(void) {
  s_settings.version = SETTINGS_VERSION;
  s_settings.scheme = 0;
  if (persist_exists(SETTINGS_KEY)) {
    persist_read_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
  }
  if (s_settings.scheme >= SCHEME_COUNT) {
    s_settings.scheme = 0;
  }
}

static void settings_save(void) {
  s_settings.version = SETTINGS_VERSION;
  persist_write_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
}

static uint32_t now_ms(void) {
  time_t s;
  uint16_t ms;
  time_ms(&s, &ms);
  return (uint32_t)s * 1000 + ms;
}

static inline int32_t fix_mul(int32_t a, int32_t b) {
  return (int32_t)(((int64_t)a * b) >> FIX_BITS);
}

static uint8_t julia_color(int32_t zr, int32_t zi) {
  for (int i = 0; i < MAX_ITER; i++) {
    int32_t rr = fix_mul(zr, zr);
    int32_t ii = fix_mul(zi, zi);
    if (rr + ii > FIX_FOUR) {
      int band = i / ITER_PER_BAND;
      if (band >= BAND_COUNT) {
        band = 1 + (band - 1) % (BAND_COUNT - 1);
      }
      return PALETTES[s_settings.scheme][band];
    }
    zi = 2 * fix_mul(zr, zi) + s_ci;
    zr = rr - ii + s_cr;
  }
  return COLOR_INSIDE;
}

static void render_slice(void *data) {
  s_timer = NULL;
  for (int n = 0; n < ROWS_PER_SLICE && s_next_row < s_half; n++, s_next_row++) {
    uint8_t *row = s_pixels + s_next_row * s_width;
    // distance from the centre in half pixels, so the mirroring is exact
    int dy = 2 * s_next_row - (s_height - 1);
    for (int x = 0; x < s_width; x++) {
      int dx = 2 * x - (s_width - 1);
#ifdef PBL_ROUND
      if (dx * dx + dy * dy > (s_width + 1) * (s_width + 1)) {
        row[x] = COLOR_INSIDE;     // outside the round display
        continue;
      }
#endif
      row[x] = julia_color(dx * s_half_step, dy * s_half_step);
    }
  }
  if (s_next_row < s_half) {
    if (++s_slices % SLICES_PER_REDRAW == 0) {
      layer_mark_dirty(s_canvas);
    }
    s_timer = app_timer_register(1, render_slice, NULL);
  } else {
    APP_LOG(APP_LOG_LEVEL_INFO, "render %d ms", (int)(now_ms() - s_render_start));
    layer_mark_dirty(s_canvas);
  }
}

static void render_start(void) {
  if (!s_pixels) {
    return;
  }
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  int minute = (t->tm_hour % 12) * 60 + t->tm_min;
  int32_t angle = TRIG_MAX_ANGLE * minute / MINUTES_PER_LAP;
  int32_t angle2 = (2 * angle) % TRIG_MAX_ANGLE;

  // c = factor * (e^it / 2 - e^2it / 4)
  int64_t re = 2 * cos_lookup(angle) - cos_lookup(angle2);
  int64_t im = 2 * sin_lookup(angle) - sin_lookup(angle2);
  int64_t scale = (int64_t)CARDIOID_PERCENT << FIX_BITS;
  s_cr = (int32_t)(re * scale / (400LL * TRIG_MAX_RATIO));
  s_ci = (int32_t)(im * scale / (400LL * TRIG_MAX_RATIO));

  if (s_timer) {
    app_timer_cancel(s_timer);
  }
  s_next_row = 0;
  s_slices = 0;
  s_render_start = now_ms();
  s_timer = app_timer_register(1, render_slice, NULL);
}

static void draw_fractal(GContext *ctx) {
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) {
    return;
  }
  for (int y = 0; y < s_height; y++) {
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, y);
    bool mirrored = y >= s_half;
    const uint8_t *row = s_pixels + (mirrored ? s_height - 1 - y : y) * s_width;
    for (int x = info.min_x; x <= info.max_x; x++) {
      info.data[x] = row[mirrored ? s_width - 1 - x : x];
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void draw_outlined(GContext *ctx, const char *text, GFont font, GRect box) {
  graphics_context_set_text_color(ctx, COLOR_OUTLINE);
  for (int dy = -OUTLINE; dy <= OUTLINE; dy += OUTLINE) {
    for (int dx = -OUTLINE; dx <= OUTLINE; dx += OUTLINE) {
      if (dx || dy) {
        GRect shifted = GRect(box.origin.x + dx, box.origin.y + dy, box.size.w, box.size.h);
        graphics_draw_text(ctx, text, font, shifted,
                           GTextOverflowModeFill, GTextAlignmentCenter, NULL);
      }
    }
  }
  graphics_context_set_text_color(ctx, COLOR_TEXT);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);

  graphics_context_set_fill_color(ctx, COLOR_OUTLINE);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  if (s_pixels) {
    draw_fractal(ctx);
  }

  static char time_buf[8];
  static char date_buf[16];
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  clock_copy_time_string(time_buf, sizeof(time_buf));
  strftime(date_buf, sizeof(date_buf), "%a %d", t);

  draw_outlined(ctx, time_buf, s_time_font, GRect(0, TIME_TOP, b.size.w, TIME_HEIGHT));
  draw_outlined(ctx, date_buf, s_date_font,
                GRect(0, b.size.h - DATE_HEIGHT - DATE_BOTTOM, b.size.w, DATE_HEIGHT));
}

static void tick_handler(struct tm *tick_time, TimeUnits changed) {
  render_start();
  layer_mark_dirty(s_canvas);
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *t = dict_find(iter, MESSAGE_KEY_SCHEME);
  if (t) {
    // Clay sends select values as text, test tools as a number
    s_settings.scheme = t->type == TUPLE_CSTRING ? atoi(t->value->cstring) : t->value->int32;
    settings_save();
    settings_load();
    render_start();
  }
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  s_canvas = layer_create(b);
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);

  s_width = b.size.w;
  s_height = b.size.h;
  s_half = (s_height + 1) / 2;
  s_half_step = (int32_t)(((int64_t)SPAN_MILLI << FIX_BITS) / (2000 * s_height));
  s_pixels = malloc(s_width * s_half);
  if (s_pixels) {
    memset(s_pixels, COLOR_INSIDE, s_width * s_half);
    render_start();
  } else {
    APP_LOG(APP_LOG_LEVEL_ERROR, "out of memory for the fractal");
  }
}

static void window_unload(Window *window) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  free(s_pixels);
  s_pixels = NULL;
  layer_destroy(s_canvas);
}

static void init(void) {
  settings_load();
  s_time_font = fonts_get_system_font(TIME_FONT_KEY);
  s_date_font = fonts_get_system_font(DATE_FONT_KEY);

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);

  app_message_register_inbox_received(inbox_received);
  AppMessageResult r = app_message_open(INBOX_SIZE, OUTBOX_SIZE);
  if (r != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "app_message_open: %d", (int)r);
  }
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
