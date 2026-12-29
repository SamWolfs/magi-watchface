#include <pebble.h>

static Window *s_main_window;
static Layer *s_canvas_layer;
static GBitmap *s_nerv_logo;
static GFont s_font_jp_12;
static GFont s_font_jp_10;

// Persistent storage keys
#define PERSIST_KEY_TEMP_C_X10 1
#define PERSIST_KEY_TEMP_TIMESTAMP 2
#define PERSIST_KEY_TEMP_UNIT 3
#define WEATHER_CACHE_MAX_AGE_SEC (6 * 60 * 60)

typedef enum {
  TEMP_UNIT_AUTO = 0,
  TEMP_UNIT_CELSIUS = 1,
  TEMP_UNIT_FAHRENHEIT = 2
} TempUnitMode;

static const char *WEEKDAY_EN[7] = {"SUN", "MON", "TUE", "WED",
                                    "THU", "FRI", "SAT"};
static const char *WEEKDAY_JP[7] = {"日曜", "月曜", "火曜", "水曜",
                                    "木曜", "金曜", "土曜"};

// Live state variables
static int s_hours = 12;
static int s_minutes = 8;
static int s_seconds = 45;
static int s_battery_level = 82;
static bool s_bt_connected = true;
static char s_weekday_str[24] = "TUE // 火曜";
static char s_date_jp[24] = "12月29日";
static int s_temp_c_x10 = 0;
static bool s_has_temp = false;
static time_t s_temp_timestamp = 0;
static TempUnitMode s_temp_unit = TEMP_UNIT_AUTO;
static char s_temp_str[16] = "--°C";

// Color Palette (Pebble 64-color equivalents)
#define COL_BG GColorBlack
#define COL_ORANGE GColorChromeYellow
#define COL_AMBER GColorOrange
#define COL_DARK_AMBER GColorWindsorTan
#define COL_RED GColorRed
#define COL_DIM_SEG GColorBulgarianRose

// Helper: Draw a flat-topped hexagon centered at (cx, cy) with radius r
static void draw_hex(GContext *ctx, int cx, int cy, int r, int stroke_w,
                     GColor stroke, GColor fill, bool do_fill) {
  GPoint pts[6];
  // Precomputed flat-top hex offsets for crisp integer alignment
  int dx_outer = r;
  int dx_inner = (r * 500) / 1000;
  int dy = (r * 866) / 1000;

  pts[0] = GPoint(cx - dx_inner, cy - dy);
  pts[1] = GPoint(cx + dx_inner, cy - dy);
  pts[2] = GPoint(cx + dx_outer, cy);
  pts[3] = GPoint(cx + dx_inner, cy + dy);
  pts[4] = GPoint(cx - dx_inner, cy + dy);
  pts[5] = GPoint(cx - dx_outer, cy);

  GPathInfo info = {.num_points = 6, .points = pts};
  GPath *path = gpath_create(&info);

  if (do_fill) {
    graphics_context_set_fill_color(ctx, fill);
    gpath_draw_filled(ctx, path);
  }
  graphics_context_set_stroke_color(ctx, stroke);
  graphics_context_set_stroke_width(ctx, stroke_w);
  gpath_draw_outline(ctx, path);
  gpath_destroy(path);
}

// Helper: Draw Evangelion-style corner brackets aligned to a rectangle's edges
static void draw_hud_brackets(GContext *ctx, GRect r, int arm_x, int arm_y,
                              int stroke_w, GColor col) {
  int x1 = r.origin.x;
  int y1 = r.origin.y;
  int x2 = r.origin.x + r.size.w - 1;
  int y2 = r.origin.y + r.size.h - 1;
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, stroke_w);
  // Top-left
  graphics_draw_line(ctx, GPoint(x1, y1), GPoint(x1 + arm_x, y1));
  graphics_draw_line(ctx, GPoint(x1, y1), GPoint(x1, y1 + arm_y));
  // Top-right
  graphics_draw_line(ctx, GPoint(x2 - arm_x, y1), GPoint(x2, y1));
  graphics_draw_line(ctx, GPoint(x2, y1), GPoint(x2, y1 + arm_y));
  // Bottom-left
  graphics_draw_line(ctx, GPoint(x1, y2 - arm_y), GPoint(x1, y2));
  graphics_draw_line(ctx, GPoint(x1, y2), GPoint(x1 + arm_x, y2));
  // Bottom-right
  graphics_draw_line(ctx, GPoint(x2, y2 - arm_y), GPoint(x2, y2));
  graphics_draw_line(ctx, GPoint(x2 - arm_x, y2), GPoint(x2, y2));
}

// Helper: Draw thin HUD divider rule with bright end-ticks
static void draw_hud_divider(GContext *ctx, int y, int x1, int x2) {
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_stroke_color(ctx, COL_DARK_AMBER);
  graphics_draw_line(ctx, GPoint(x1, y), GPoint(x2, y));
  graphics_context_set_stroke_color(ctx, COL_ORANGE);
  graphics_draw_line(ctx, GPoint(x1, y), GPoint(x1 + 5, y));
  graphics_draw_line(ctx, GPoint(x2 - 5, y), GPoint(x2, y));
}

// Helper: Draw a single 7-segment digit
// Bitmask: 0=Top, 1=TopRight, 2=BotRight, 3=Bot, 4=BotLeft, 5=TopLeft, 6=Mid
static const uint8_t SEG_MAP[10] = {
    0b0111111, // 0
    0b0000110, // 1
    0b1011011, // 2
    0b1001111, // 3
    0b1100110, // 4
    0b1101101, // 5
    0b1111101, // 6
    0b0000111, // 7
    0b1111111, // 8
    0b1101111  // 9
};

static void draw_digit(GContext *ctx, int x, int y, int w, int h, int thick,
                       int digit, bool leading_zero_dim) {
  uint8_t mask = (digit >= 0 && digit <= 9) ? SEG_MAP[digit] : 0;
  if (leading_zero_dim)
    mask = 0;

  int half_h = h / 2;
  GRect segs[7] = {
      GRect(x + thick, y, w - 2 * thick, thick), // 0: Top
      GRect(x + w - thick, y + thick, thick,
            half_h - thick - 1), // 1: Top-Right
      GRect(x + w - thick, y + half_h + 1, thick,
            half_h - thick - 1),                             // 2: Bot-Right
      GRect(x + thick, y + h - thick, w - 2 * thick, thick), // 3: Bottom
      GRect(x, y + half_h + 1, thick, half_h - thick - 1),   // 4: Bot-Left
      GRect(x, y + thick, thick, half_h - thick - 1),        // 5: Top-Left
      GRect(x + thick, y + half_h - (thick / 2), w - 2 * thick,
            thick) // 6: Middle
  };

  for (int i = 0; i < 7; i++) {
    bool on = (mask >> i) & 1;
    graphics_context_set_fill_color(ctx, on ? COL_RED : COL_DIM_SEG);
    graphics_fill_rect(ctx, segs[i], 1, GCornersAll);
  }
}

// Helper: Draw diagonal hazard stripes
static void draw_hazard_bar(GContext *ctx, int x, int y, int w, int h,
                            int stripe_w, GColor col) {
  graphics_context_set_fill_color(ctx, col);
  for (int sx = x; sx < x + w; sx += stripe_w * 2) {
    GPoint pts[4] = {GPoint(sx + 4, y), GPoint(sx + 4 + stripe_w, y),
                     GPoint(sx + stripe_w, y + h), GPoint(sx, y + h)};
    GPathInfo info = {.num_points = 4, .points = pts};
    GPath *p = gpath_create(&info);
    gpath_draw_filled(ctx, p);
    gpath_destroy(p);
  }
}

static void canvas_update_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, COL_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  // ==========================================
  // 1. TOP MAGI-01 MELCHIOR & NERV EMBLEM
  // ==========================================
  // Left: Clean 2px-accented MAGI-01 MELCHIOR header block
  graphics_context_set_fill_color(ctx, COL_ORANGE);
  graphics_fill_rect(ctx, GRect(6, 7, 3, 44), 0, GCornerNone);

  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, "MAGI-01", s_font_jp_12, GRect(14, 6, 120, 14),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  graphics_context_set_stroke_color(ctx, COL_DARK_AMBER);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(14, 22), GPoint(132, 22));

  graphics_context_set_text_color(ctx, COL_AMBER);
  graphics_draw_text(ctx, "MELCHIOR", s_font_jp_12, GRect(14, 24, 120, 14),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  graphics_context_set_text_color(ctx,
                                  s_bt_connected ? COL_DARK_AMBER : COL_RED);
  graphics_draw_text(ctx, s_bt_connected ? "NERV // NORMAL" : "非常事態 // BT",
                     s_font_jp_10, GRect(14, 41, 120, 12),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  // Top-right: NERV emblem focal hex (2px crisp border)
  const int nerv_cx = bounds.size.w - 32;
  draw_hex(ctx, nerv_cx, 29, 26, 2, COL_ORANGE, COL_BG, true);
  if (s_nerv_logo) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    GRect logo_bounds = gbitmap_get_bounds(s_nerv_logo);
    GRect logo_rect = GRect(nerv_cx - logo_bounds.size.w / 2,
                            29 - logo_bounds.size.h / 2,
                            logo_bounds.size.w, logo_bounds.size.h);
    graphics_draw_bitmap_in_rect(ctx, s_nerv_logo, logo_rect);
  }

  draw_hud_divider(ctx, 58, 6, bounds.size.w - 7);

  // ==========================================
  // 2. CLOCK HEADER & 7-SEGMENT DISPLAY
  // ==========================================
  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, "活動限界まで", s_font_jp_12, GRect(8, 62, 84, 14),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);
  graphics_draw_text(ctx, "ACTIVE TIME REMAINING", s_font_jp_10,
                     GRect(8, 76, 125, 12), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentLeft, NULL);

  // Corner brackets around main time
  draw_hud_brackets(ctx, GRect(6, 90, bounds.size.w - 12, 44), 8, 12, 2,
                    COL_ORANGE);

  int h1 = s_hours / 10;
  int h2 = s_hours % 10;
  draw_digit(ctx, 15, 94, 28, 36, 4, h1, (h1 == 0));
  draw_digit(ctx, 48, 94, 28, 36, 4, h2, false);

  graphics_context_set_fill_color(ctx,
                                  (s_seconds % 2 == 0) ? COL_RED : COL_DIM_SEG);
  graphics_fill_rect(ctx, GRect(81, 102, 5, 5), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(81, 117, 5, 5), 0, GCornerNone);

  draw_digit(ctx, 91, 94, 28, 36, 4, s_minutes / 10, false);
  draw_digit(ctx, 124, 94, 28, 36, 4, s_minutes % 10, false);

  draw_digit(ctx, 161, 113, 11, 17, 2, s_seconds / 10, false);
  draw_digit(ctx, 175, 113, 11, 17, 2, s_seconds % 10, false);

  // ==========================================
  // 3. SYSTEM CLOCK LABEL & CHEVRON BAR
  // ==========================================
  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, "現在時刻", s_font_jp_12, GRect(8, 139, 56, 14),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);
  graphics_draw_text(ctx, "SYSTEM CLOCK", s_font_jp_10, GRect(8, 154, 70, 12),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  // Battery label, exact %, chevrons, and JP subtitle aligned to right edge (x=194)
  graphics_draw_text(ctx, "INTERNAL BATTERY", s_font_jp_10,
                     GRect(88, 140, 82, 12), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentLeft, NULL);

  static char s_bat_pct[8];
  snprintf(s_bat_pct, sizeof(s_bat_pct), "%d%%", s_battery_level);
  graphics_context_set_text_color(ctx, COL_RED);
  graphics_draw_text(ctx, s_bat_pct, s_font_jp_10,
                     GRect(bounds.size.w - 32, 140, 26, 12),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentRight,
                     NULL);

  int active_chevrons = (s_battery_level + 5) / 10;
  for (int i = 0; i < 10; i++) {
    int cx = 98 + (i * 10);
    int cy = 152;
    GColor c = (i < active_chevrons) ? COL_RED : COL_DARK_AMBER;
    graphics_context_set_stroke_color(ctx, c);
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_line(ctx, GPoint(cx, cy), GPoint(cx + 5, cy + 4));
    graphics_draw_line(ctx, GPoint(cx + 5, cy + 4), GPoint(cx, cy + 8));
  }

  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, "主電源供給システム", s_font_jp_10,
                     GRect(96, 162, 98, 12), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentRight, NULL);

  draw_hud_divider(ctx, 176, 6, bounds.size.w - 7);

  // ==========================================
  // 4. BOTTOM HUD TELEMETRY & FOOTER
  // ==========================================
  GRect hud_box = GRect(6, 181, bounds.size.w - 12, 29);
  graphics_context_set_stroke_color(ctx, COL_DARK_AMBER);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_rect(ctx, hud_box);
  draw_hud_brackets(ctx, hud_box, 6, 6, 1, COL_ORANGE);

  int half_w = hud_box.size.w / 2;
  int split_x = hud_box.origin.x + half_w;
  graphics_context_set_stroke_color(ctx, COL_DARK_AMBER);
  graphics_draw_line(ctx, GPoint(split_x, hud_box.origin.y + 4),
                     GPoint(split_x, hud_box.origin.y + hud_box.size.h - 5));

  // Left cell: Bilingual weekday (EN // JP) + JP date
  graphics_context_set_text_color(ctx, COL_AMBER);
  graphics_draw_text(ctx, s_weekday_str, s_font_jp_10,
                     GRect(hud_box.origin.x + 2, hud_box.origin.y + 2,
                           half_w - 4, 12),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter,
                     NULL);
  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, s_date_jp, s_font_jp_12,
                     GRect(hud_box.origin.x + 2, hud_box.origin.y + 13,
                           half_w - 4, 14),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter,
                     NULL);

  // Right cell: Link status + Temperature (left-aligned block centered in cell)
  GRect right_row1 =
      GRect(split_x + 18, hud_box.origin.y + 3, half_w - 22, 12);
  GRect right_row2 =
      GRect(split_x + 18, hud_box.origin.y + 15, half_w - 22, 12);

  graphics_context_set_text_color(ctx, s_bt_connected ? COL_AMBER : COL_RED);
  graphics_draw_text(ctx, s_bt_connected ? "LINK: OK" : "LINK: ERR",
                     s_font_jp_10, right_row1,
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  static char s_temp_line[24];
  snprintf(s_temp_line, sizeof(s_temp_line), "TEMP: %s", s_temp_str);
  graphics_context_set_text_color(ctx, COL_ORANGE);
  graphics_draw_text(ctx, s_temp_line, s_font_jp_10, right_row2,
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft,
                     NULL);

  // Bottom hazard bar + MAGI footer (capitals at y+2..y+8 align with 7px bar)
  int footer_y = bounds.size.h - 13;
  draw_hazard_bar(ctx, 6, footer_y + 2, 74, 7, 5, COL_RED);
  graphics_draw_text(ctx, "MAGI SYSTEM VER 2.0", s_font_jp_10,
                     GRect(84, footer_y, bounds.size.w - 90, 12),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentRight,
                     NULL);
}

// ==========================================
// WEATHER & SETTINGS HELPERS
// ==========================================
static bool use_fahrenheit(void) {
  if (s_temp_unit == TEMP_UNIT_FAHRENHEIT) {
    return true;
  }
  if (s_temp_unit == TEMP_UNIT_CELSIUS) {
    return false;
  }
#if defined(PBL_HEALTH)
  return health_service_get_measurement_system_for_display(
             HealthMetricWalkedDistanceMeters) == MeasurementSystemImperial;
#else
  return false;
#endif
}

static void format_temperature(void) {
  bool is_f = use_fahrenheit();
  if (!s_has_temp) {
    snprintf(s_temp_str, sizeof(s_temp_str), "--°%s", is_f ? "F" : "C");
    return;
  }
  int display_temp;
  if (is_f) {
    int scaled = s_temp_c_x10 * 9;
    display_temp = (scaled + (scaled >= 0 ? 25 : -25)) / 50 + 32;
  } else {
    display_temp = (s_temp_c_x10 + (s_temp_c_x10 >= 0 ? 5 : -5)) / 10;
  }
  snprintf(s_temp_str, sizeof(s_temp_str), "%d°%s", display_temp,
           is_f ? "F" : "C");
}

static void load_persisted_state(void) {
  if (persist_exists(PERSIST_KEY_TEMP_UNIT)) {
    int unit = persist_read_int(PERSIST_KEY_TEMP_UNIT);
    if (unit >= TEMP_UNIT_AUTO && unit <= TEMP_UNIT_FAHRENHEIT) {
      s_temp_unit = (TempUnitMode)unit;
    }
  }
  if (persist_exists(PERSIST_KEY_TEMP_C_X10) &&
      persist_exists(PERSIST_KEY_TEMP_TIMESTAMP)) {
    time_t saved_ts = (time_t)persist_read_int(PERSIST_KEY_TEMP_TIMESTAMP);
    time_t now = time(NULL);
    if (now >= saved_ts && (now - saved_ts) <= WEATHER_CACHE_MAX_AGE_SEC) {
      s_temp_c_x10 = persist_read_int(PERSIST_KEY_TEMP_C_X10);
      s_temp_timestamp = saved_ts;
      s_has_temp = true;
    }
  }
  format_temperature();
}

static void request_weather_update(void) {
  if (!s_bt_connected) {
    return;
  }
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) == APP_MSG_OK) {
    dict_write_uint8(iter, MESSAGE_KEY_RequestWeather, 1);
    app_message_outbox_send();
  }
}

static void inbox_received_callback(DictionaryIterator *iterator,
                                    void *context) {
  bool dirty = false;

  Tuple *temp_t = dict_find(iterator, MESSAGE_KEY_Temperature);
  if (temp_t) {
    s_temp_c_x10 = (int)temp_t->value->int32;
    s_has_temp = true;
    s_temp_timestamp = time(NULL);
    persist_write_int(PERSIST_KEY_TEMP_C_X10, s_temp_c_x10);
    persist_write_int(PERSIST_KEY_TEMP_TIMESTAMP, (int)s_temp_timestamp);
    format_temperature();
    dirty = true;
  }

  Tuple *unit_t = dict_find(iterator, MESSAGE_KEY_TemperatureUnit);
  if (unit_t) {
    int unit = (int)unit_t->value->int32;
    if (unit >= TEMP_UNIT_AUTO && unit <= TEMP_UNIT_FAHRENHEIT) {
      s_temp_unit = (TempUnitMode)unit;
      persist_write_int(PERSIST_KEY_TEMP_UNIT, unit);
      format_temperature();
      dirty = true;
    }
  }

  if (dirty && s_canvas_layer) {
    layer_mark_dirty(s_canvas_layer);
  }
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Inbox dropped: %d", (int)reason);
}

static void outbox_failed_callback(DictionaryIterator *iterator,
                                   AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Outbox failed: %d", (int)reason);
}

// ==========================================
// SYSTEM EVENT HANDLERS
// ==========================================
static void update_time() {
  time_t temp = time(NULL);
  struct tm *tick_time = localtime(&temp);

  s_hours = tick_time->tm_hour;
  if (!clock_is_24h_style()) {
    s_hours = s_hours % 12;
    if (s_hours == 0)
      s_hours = 12;
  }
  s_minutes = tick_time->tm_min;
  s_seconds = tick_time->tm_sec;

  int wday = tick_time->tm_wday;
  if (wday < 0 || wday > 6) {
    wday = 0;
  }
  snprintf(s_weekday_str, sizeof(s_weekday_str), "%s // %s", WEEKDAY_EN[wday],
           WEEKDAY_JP[wday]);
  snprintf(s_date_jp, sizeof(s_date_jp), "%d月%d日", tick_time->tm_mon + 1,
           tick_time->tm_mday);

  if (tick_time->tm_sec == 0) {
    format_temperature();
    if (tick_time->tm_min % 30 == 0) {
      request_weather_update();
    }
  }

  layer_mark_dirty(s_canvas_layer);
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  update_time();
}

static void battery_callback(BatteryChargeState state) {
  s_battery_level = state.charge_percent;
  layer_mark_dirty(s_canvas_layer);
}

static void bluetooth_callback(bool connected) {
  bool was_connected = s_bt_connected;
  s_bt_connected = connected;
  if (!connected) {
    vibes_double_pulse();
  } else if (!was_connected) {
    if (!s_has_temp || (time(NULL) - s_temp_timestamp) >= 1800) {
      request_weather_update();
    }
  }
  layer_mark_dirty(s_canvas_layer);
}

static void main_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  s_nerv_logo = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_NERV_LOGO);
  s_font_jp_12 =
      fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_EVA_JP_12));
  s_font_jp_10 =
      fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_EVA_JP_10));

  s_canvas_layer = layer_create(bounds);
  layer_set_update_proc(s_canvas_layer, canvas_update_proc);
  layer_add_child(window_layer, s_canvas_layer);
}

static void main_window_unload(Window *window) {
  layer_destroy(s_canvas_layer);
  gbitmap_destroy(s_nerv_logo);
  fonts_unload_custom_font(s_font_jp_12);
  fonts_unload_custom_font(s_font_jp_10);
}

static void init() {
  load_persisted_state();

  app_message_register_inbox_received(inbox_received_callback);
  app_message_register_inbox_dropped(inbox_dropped_callback);
  app_message_register_outbox_failed(outbox_failed_callback);
  app_message_open(128, 64);

  s_main_window = window_create();
  window_set_window_handlers(
      s_main_window,
      (WindowHandlers){.load = main_window_load, .unload = main_window_unload});
  window_stack_push(s_main_window, true);

  // Subscribe to second ticks for the live seconds counter
  // (Change SECOND_UNIT to MINUTE_UNIT to maximize battery life)
  tick_timer_service_subscribe(SECOND_UNIT, tick_handler);

  battery_state_service_subscribe(battery_callback);
  battery_callback(battery_state_service_peek());

  connection_service_subscribe((ConnectionHandlers){
      .pebble_app_connection_handler = bluetooth_callback});
  s_bt_connected = connection_service_peek_pebble_app_connection();

  update_time();
}

static void deinit() { window_destroy(s_main_window); }

int main(void) {
  init();
  app_event_loop();
  deinit();
}