#include <pebble.h>
#include "Timely.h"

#define DEBUGLOG 0
#define CONFIG_VERSION "7.0"

static Window *window;
static Layer *battery_layer, *datetime_layer, *calendar_layer, *splash_layer, *weather_layer, *statusbar, *slot_status, *slot_top, *slot_bot;
static Layer *s_bottom_active_layer = NULL;
static TextLayer *date_layer, *time_layer, *week_layer, *ampm_layer, *day_layer, *text_connection_layer, *text_phone_battery_layer;
static GFont cal_normal, cal_bold, climacons;
#if defined(PBL_PLATFORM_EMERY)
static GFont s_time_font;
#endif
static BitmapLayer *bmp_connection_layer, *bmp_charging_layer;
static GBitmap *image_connection_icon, *image_noconnection_icon, *image_charging_icon, *image_hourvibe_icon, *image_dnd_icon;

static uint8_t battery_percent = 10;
static bool battery_charging = false;
static bool battery_plugged = false;
static int8_t cached_phone_battery = -1;
AppTimer *timezone_request = NULL;
AppTimer *weather_request = NULL;
AppTimer *bottom_toggle = NULL;
static bool bluetooth_connected = false;
static bool bluetooth_state_seen = false;
static bool vibe_suppression = true;
#if defined(PBL_PLATFORM_EMERY)
static bool tap_to_cycle = false;
#endif
static bool s_window_loaded = false;
static bool s_last_quiet_time = false;
static bool s_battery_state_seen = false;
static GBitmap *s_last_charging_icon = NULL;
static int8_t s_last_charging_hidden = -1;

// Advanced color themes are compiled only on color-capable watches.
#if defined(PBL_COLOR)
typedef struct Theme {
  GColor bg;         // window and cell background
  GColor fg;         // primary text, outlines
  GColor time;       // big clock digits
  GColor secondary;  // date line, weekday header
  GColor muted;      // days before today
  GColor grid;       // calendar grid lines
  GColor today;      // today's box and today's weekday header
  GColor today_text;
  GColor steps;      // footprints icon
  GColor sleep;      // moon icon
  bool light;        // light background (Light mode)
} Theme;
static Theme theme;
#define FACE_BG theme.bg
#define FACE_FG theme.fg
#define THEME_TIME theme.time
#define THEME_SECONDARY theme.secondary
#define THEME_MUTED theme.muted
#define THEME_GRID theme.grid
#define THEME_TODAY theme.today
#define THEME_TODAY_TEXT theme.today_text
#else
// Original monochrome Light/Dark mode: no advanced theme state or palette.
static GColor face_bg, face_fg;
#define FACE_BG face_bg
#define FACE_FG face_fg
#define THEME_TIME FACE_FG
#define THEME_SECONDARY FACE_FG
#define THEME_MUTED FACE_FG
#define THEME_GRID FACE_FG
#define THEME_TODAY FACE_FG
#define THEME_TODAY_TEXT FACE_BG
#endif

#define TIMEZONE_UNINITIALIZED 80
static int8_t timezone_offset = TIMEZONE_UNINITIALIZED;
static struct tm s_current_time;
struct tm *currentTime = &s_current_time;
static int8_t seconds_shown = 0;
static bool dnd_period_active = false;
static bool vibe_period_active = false;
static bool showing_statusbar = true;
#if defined(PBL_PLATFORM_APLITE) || defined(PBL_PLATFORM_BASALT) || \
    defined(PBL_PLATFORM_DIORITE) || defined(PBL_PLATFORM_FLINT)
// These four targets have fixed 144 x 168 geometry. Fold scaling into constants.
#define device_width 144
#define device_height 168
#define layout_slot_height 72
#define stat_batt_left 96
#define s_slot_top_height 24
#define s_batt_top 4
#define s_batt_height 15
#define s_batt_nib_height 5
#define s_batt_width 44
#else
static int device_width = 144;
static int device_height = 168;
static int layout_slot_height = 72;
static int stat_batt_left = 96;
static int s_slot_top_height = 24;
static int s_batt_top = 4;
static int s_batt_height = 15;
static int s_batt_nib_height = 5;
static int s_batt_width = 44;
#endif

#define PK_SETTINGS 0
#define PK_LANG_GEN 1
// Persistent key 2 is reserved for legacy language data.
#define PK_LANG_MONTHS 3
#define PK_LANG_DAYS 4
// Persistent key 5 is reserved for legacy debug settings.
#define PK_ADV_SETTINGS 6
#define PK_PHONE_BATT 7
#define PK_COMPLICATION_MODE 8
#define PK_CACHED_BPM 9
#define PK_WEATHER_TEMP 10
#define PK_WEATHER_COND 11
#define PK_TAP_TO_CYCLE 12
#define PK_WEATHER_TIMESTAMP 13
#if defined(PBL_COLOR)
#define PK_COLORS 15
#endif

// The health complication (steps, sleep, heart rate, Rotate) needs the
// health service. Heart rate also needs a heart-rate monitor, which only some
// of those watches have (see hrm_present()).
#if defined(PBL_HEALTH)
#define HAS_COMPLICATION 1
#endif

#define MSG_VAL_TIMEZONE_OFFSET 103
#define MSG_VAL_SEND_WATCH_VERSION 104
#define MSG_VAL_REQUEST_WEATHER 106

#if defined(HAS_COMPLICATION)
enum ComplicationMode {
  MODE_STEPS = 0,
  MODE_WEATHER = 1,
  MODE_HEART = 2,
  MODE_SLEEP = 3,
  MODE_ROTATE = 4,
  MODE_NONE = 5
};
static uint8_t complication_mode = MODE_WEATHER;
static uint8_t active_display_metric = MODE_WEATHER;
static int cached_steps = 0;
static int cached_bpm = 0;
static int cached_sleep_hours = 0;
static int cached_sleep_mins = 0;
#else
#define MODE_WEATHER 1
static uint8_t active_display_metric = MODE_WEATHER;
#endif

// Macros & Structs
#define LAYOUT_STAT 0
#define LAYOUT_SLOT_TOP 24
#define STAT_BATT_TOP 4
#define STAT_BATT_WIDTH 44
#define STAT_BATT_HEIGHT 15
#define STAT_BATT_NIB_WIDTH 3
#define STAT_BATT_NIB_HEIGHT 5
#define STAT_BT_ICON_LEFT -2
#define STAT_BT_ICON_TOP (s_batt_top + (s_batt_height - STAT_ICON_SIZE) / 2)
#define STAT_CHRG_ICON_LEFT 76
#define STAT_CHRG_ICON_TOP STAT_BT_ICON_TOP
#if defined(PBL_PLATFORM_EMERY)
// Emery uses a 48 px weather glyph font (the recommended maximum custom-font size)
// with +6 px box growth (52 px total) to reduce vertical clipping risk.
#define CLIMACONS_RESOURCE RESOURCE_ID_FONT_CLIMACONS_48
#define WEATHER_ICON_NUDGE -3
#define WEATHER_ICON_GROW 6
#define WEATHER_TEMP_NUDGE 6
#define MOON_NUDGE -10
#else
#define CLIMACONS_RESOURCE RESOURCE_ID_FONT_CLIMACONS_32
#define WEATHER_ICON_NUDGE 0
#define WEATHER_ICON_GROW 0
#define WEATHER_TEMP_NUDGE 0
#define MOON_NUDGE -5
#endif
#define STAT_ICON_SIZE 20
#define REL_CLOCK_DATE_LEFT 2
#define REL_CLOCK_DATE_TOP 0
#define REL_CLOCK_DATE_HEIGHT 30
#define REL_CLOCK_TIME_LEFT 0
#define REL_CLOCK_TIME_TOP 7
#define REL_CLOCK_TIME_HEIGHT 60
#define REL_CLOCK_SUBTEXT_TOP 56
#define SY(n) ((n) * device_height / 168)
#define SX(n) ((n) * device_width / 144)
// The hand-drawn complication icons are sized for Emery; shrink them for the 144 px watches.
#define ICON(n) (device_width > 144 ? (n) : ((n) * 9 + 5) / 10)

weather_data weather = { .current = 999, .condition = {'h'}, .requests = 0 };
static time_t weather_timestamp = 0;
static time_t s_persisted_weather_timestamp = 0;
static bool weather_dirty = false;
#define WEATHER_STALE_SECONDS (6 * SECONDS_PER_HOUR)
persist settings = { .version = 13, .inverted = 1, .day_invert = 1, .grid = 1, .vibe_hour = 0, .dayOfWeekOffset = 0, .date_format = 197, .show_am_pm = 1, .show_day = 2, .show_week = 0, .week_format = 0, .vibe_pat_disconnect = 3, .vibe_pat_connect = 3, .strftime_format = "%Y-%m-%d", .track_battery = 1 };
persist_months_lang lang_months = { .monthsNames = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" } };
persist_days_lang lang_days = { .DaysOfWeek = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" } };
persist_general_lang lang_gen = { .statuses = { "Linked", "NOLINK" }, .abbrTime = { "AM", "PM" }, .abbrDaysOfWeek = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" }, .abbrMonthsNames = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }, .language = "EN" };
persist_adv_settings adv_settings = { .week_pattern = 0, .invertStatBar = 0, .invertTopSlot = 0, .invertBotSlot = 0, .showStatus = 1, .showStatusBat = 100, .showDate = 1, .DND_start = 0, .DND_stop = 0, .DND_accel_off = 0, .vibe_hour_start = 0, .vibe_hour_stop = 0, .vibe_hour_days = 0, .idle_reminder = 0, .idle_pattern = 0, .idle_message = { "Let's Move!" }, .idle_start = 0, .idle_stop = 0, .clock2_tz = 0, .clock2_desc = { "Second Clock" }, .weather_format = 0, .weather_update = 30, .weather_lat = "", .weather_lon = "", .clock_font = 1, .token_type = { 0, 0 }, .token_code = { "", "" }, .slots = { 0, 1, 2, 3, 0, 1, 0, 1, 0, 1 } };

#if defined(PBL_COLOR)
static persist_colors color_cfg = { .time_color = GColorWhiteARGB8, .date_color = GColorWhiteARGB8, .today_color = GColorWhiteARGB8, .accent_color = GColorWhiteARGB8, .colored_icons = 0, .status_colors = 0 };
#endif

static bool system_quiet_time_active(void) {
#if !defined(PBL_PLATFORM_APLITE)
  return quiet_time_is_active();
#else
  return false;
#endif
}

static void copy_cstring(char *dest, size_t dest_size, const char *src) {
  if (!dest || dest_size == 0) return;
  if (!src) {
    dest[0] = '\0';
    return;
  }

  size_t i = 0;
  while (i + 1 < dest_size && src[i] != '\0') {
    dest[i] = src[i];
    i++;
  }
  dest[i] = '\0';
}

// Keep the already initialized English defaults until we know whether the
// saved language is usable. Avoid a second copy of all three default records.
static void __attribute__((noinline)) load_saved_language(void) {
  persist_general_lang saved = lang_gen;
  if (persist_exists(PK_LANG_GEN)) {
    persist_read_data(PK_LANG_GEN, &saved, sizeof(saved));
  }
  saved.language[sizeof(saved.language) - 1] = '\0';
  if (strcmp(saved.language, "RU") == 0) {
    persist_write_data(PK_LANG_GEN, &lang_gen, sizeof(lang_gen));
    persist_write_data(PK_LANG_MONTHS, &lang_months, sizeof(lang_months));
    persist_write_data(PK_LANG_DAYS, &lang_days, sizeof(lang_days));
    return;
  }
  lang_gen = saved;
  if (persist_exists(PK_LANG_MONTHS)) {
    persist_read_data(PK_LANG_MONTHS, &lang_months, sizeof(lang_months));
  }
  if (persist_exists(PK_LANG_DAYS)) {
    persist_read_data(PK_LANG_DAYS, &lang_days, sizeof(lang_days));
  }
}

static bool valid_weather_interval(int32_t interval) {
  return interval == 0 || interval == 10 || interval == 15 ||
         interval == 30 || interval == 60;
}

static bool timezone_displayed(void) {
  return settings.show_week == 2 || settings.show_day == 3 || settings.show_am_pm == 2;
}

static bool complication_visible(void) {
#if defined(HAS_COMPLICATION)
  if (complication_mode == MODE_NONE) {
    return false;
  }
  return adv_settings.weather_update != 0 || complication_mode != MODE_WEATHER;
#else
  return adv_settings.weather_update != 0;
#endif
}

static bool weather_needed(void) {
  if (!adv_settings.weather_update) {
    return false;
  }
#if defined(HAS_COMPLICATION)
  return complication_mode == MODE_WEATHER || complication_mode == MODE_ROTATE;
#else
  return true;
#endif
}

// Eligibility allows an already-requested response to update the cache in
// Rotate mode. New requests require weather to be the visible metric.
static bool weather_visible(void) {
  return weather_needed() && active_display_metric == MODE_WEATHER;
}

static bool weather_is_fresh(void) {
  if (weather.current == 999 || weather_timestamp <= 0 || !adv_settings.weather_update) {
    return false;
  }
  time_t now = time(NULL);
  return now >= weather_timestamp &&
         (now - weather_timestamp) < (time_t)(adv_settings.weather_update * 60);
}

#if defined(HAS_COMPLICATION)
static bool hrm_present(void);

static uint8_t next_rotated_metric(uint8_t current) {
  uint8_t next = (current + 1) % 4;
  if (next == MODE_WEATHER && adv_settings.weather_update == 0) {
    next = (next + 1) % 4;
  }
  if (next == MODE_HEART && !hrm_present()) {
    next = MODE_SLEEP;
  }
  return next;
}
#endif

static int32_t get_int(Tuple *t) {
  if (!t) return 0;
  if (t->type == TUPLE_UINT) {
    if (t->length == 1) return t->value->uint8;
    if (t->length == 2) return t->value->uint16;
    if (t->length == 4) return t->value->uint32;
  } else if (t->type == TUPLE_INT) {
    if (t->length == 1) return t->value->int8;
    if (t->length == 2) return t->value->int16;
    if (t->length == 4) return t->value->int32;
  }
  return 0;
}

int daysInMonth(int mon, int year) {
  mon++;
  if (mon == 4 || mon == 6 || mon == 9 || mon == 11) {
    return 30;
  } else if (mon == 2) {
    if (year % 400 == 0) return 29;
    else if (year % 100 == 0) return 28;
    else if (year % 4 == 0) return 29;
    else return 28;
  } else {
    return 31;
  }
}

struct tm *get_time(void) {
  time_t tt = time(0);
  return localtime(&tt);
}

#if defined(PBL_COLOR)
// Pure black and pure white both mean "use the text color".
static GColor resolve_color(uint8_t argb, GColor fg) {
  GColor c = (GColor) { .argb = argb };
  return (gcolor_equal(c, GColorBlack) || gcolor_equal(c, GColorWhite)) ? fg : c;
}

// True when every color is text-colored and nothing is switched on: the original
// untinted look, which leaves the bitmap icons exactly as shipped.
static bool plain_look(void) {
  return !color_cfg.colored_icons && !color_cfg.status_colors &&
         gcolor_equal(resolve_color(color_cfg.time_color, GColorClear), GColorClear) &&
         gcolor_equal(resolve_color(color_cfg.date_color, GColorClear), GColorClear) &&
         gcolor_equal(resolve_color(color_cfg.today_color, GColorClear), GColorClear) &&
         gcolor_equal(resolve_color(color_cfg.accent_color, GColorClear), GColorClear);
}

static bool status_colors_on(void) {
  return color_cfg.status_colors != 0;
}

// Semantic icon colors for the complication, weather and the Bluetooth icon.
// Bright shades on black, deep shades on white.
static bool semantic_colors_on(void) {
  return color_cfg.colored_icons != 0;
}

static GColor sun_color(void) { return theme.light ? GColorOrange : GColorYellow; }
#if defined(HAS_COMPLICATION)
static GColor heart_color(void) { return theme.light ? GColorDarkCandyAppleRed : GColorRed; }
#endif
static GColor bt_on_color(void) { return theme.light ? GColorCobaltBlue : GColorPictonBlue; }

// Color for a Climacons condition character (see CLIMACON in pkjs/index.js).
static GColor weather_glyph_color(char c) {
  bool l = theme.light;
  switch (c) {
    case 'I': case '"': case 'J': case 'K': return sun_color(); // sun, partly cloudy day, sunrise/set
    case '!': case '#': case '<': case '=': case '>': case '?': case '@': case 'A':
    case 'B': case 'C': case 'D': case 'E': case 'h': // cloud, fog, haze, wind
      return l ? GColorDarkGray : GColorLightGray;
    case '$': case '%': case '&': case '\'': case '(': case ')': case '*': case '+':
    case ',': case '-': case '.': case '/': case 'f': // rain, showers, drizzle
      return l ? GColorCobaltBlue : GColorPictonBlue;
    case '0': case '1': case '2': case '3': case '4': case '5':
    case '6': case '7': case '8': case '9': case ':': case ';': case 'W': // sleet, hail, snow
      return l ? GColorBlueMoon : GColorCeleste;
    case 'F': case 'G': case 'H': return GColorOrange; // thunder
    case 'N': case 'O': case 'P': case 'Q': case 'R':
    case 'S': case 'T': case 'U': case 'V': // moon and night moon phases
      return l ? GColorWindsorTan : GColorPastelYellow;
    default: return FACE_FG;
  }
}

// Green above 40%, yellow 20-40%, red below 20%. Darker green/yellow on light backgrounds.
static GColor battery_status_color(int pct) {
  bool light_bg = gcolor_equal(gcolor_legible_over(FACE_BG), GColorBlack);
  if (pct > 40) { return light_bg ? GColorIslamicGreen : GColorGreen; }
  if (pct >= 20) { return light_bg ? GColorChromeYellow : GColorYellow; }
  return GColorRed;
}
#endif

static void theme_resolve(void) {
  bool light = settings.inverted != 0;
  GColor bg = light ? GColorWhite : GColorBlack;
  GColor fg = light ? GColorBlack : GColorWhite;
#if defined(PBL_COLOR)
  theme = (Theme) { .bg = bg, .fg = fg, .time = fg, .secondary = fg, .muted = fg, .grid = fg, .today = fg, .today_text = bg,
                    .steps = fg, .sleep = fg, .light = light };
  THEME_TIME = resolve_color(color_cfg.time_color, fg);
  THEME_SECONDARY = resolve_color(color_cfg.date_color, fg);
  THEME_TODAY = resolve_color(color_cfg.today_color, fg);
  THEME_MUTED = THEME_GRID = resolve_color(color_cfg.accent_color, fg);
  if (color_cfg.colored_icons) {
    theme.steps = light ? GColorIslamicGreen : GColorScreaminGreen;
    theme.sleep = light ? GColorIndigo : GColorBabyBlueEyes;
  }
  if (!gcolor_equal(THEME_TODAY, FACE_FG)) {
    THEME_TODAY_TEXT = gcolor_legible_over(THEME_TODAY);
  }
#else
  FACE_BG = bg;
  FACE_FG = fg;
#endif
}

static void update_phone_battery_color(void) {
#if defined(PBL_COLOR)
  bool colored = status_colors_on() && cached_phone_battery >= 0;
  text_layer_set_text_color(text_phone_battery_layer, colored ? battery_status_color(cached_phone_battery) : FACE_FG);
#else
  text_layer_set_text_color(text_phone_battery_layer, FACE_FG);
#endif
}

// Push the resolved theme to the window and the text layers.
static void theme_apply(void) {
  window_set_background_color(window, FACE_BG);
  text_layer_set_text_color(date_layer, THEME_SECONDARY);
  text_layer_set_text_color(time_layer, THEME_TIME);
  text_layer_set_text_color(week_layer, FACE_FG);
  text_layer_set_text_color(day_layer, FACE_FG);
  text_layer_set_text_color(ampm_layer, FACE_FG);
  text_layer_set_text_color(text_connection_layer, FACE_FG);
  update_phone_battery_color();
  layer_mark_dirty(window_get_root_layer(window));
}

void setColors(GContext* ctx) {
  graphics_context_set_stroke_color(ctx, FACE_FG);
  graphics_context_set_fill_color(ctx, FACE_BG);
  graphics_context_set_text_color(ctx, FACE_FG);
}

#if defined(HAS_COMPLICATION)
// Heart rate needs a heart-rate monitor: Pebble Time 2 and Pebble 2 HR have one;
// Pebble Time, Pebble 2 SE and Pebble 2 Duo do not. The SDK has no compile-time
// flag for it and the health service reports heart rate as available even on
// the Time emulator, so go by platform, then rule out the Pebble 2 SE (also a
// diorite) by model and by the watch saying the metric is unsupported.
static bool hrm_present(void) {
#if defined(PBL_PLATFORM_EMERY)
  return true;
#elif defined(PBL_PLATFORM_DIORITE)
  static int8_t present = -1;
  if (present < 0) {
    time_t now = time(NULL);
    HealthServiceAccessibilityMask access =
      health_service_metric_aggregate_averaged_accessible(
        HealthMetricHeartRateBPM, now, now,
        HealthAggregationAvg, HealthServiceTimeScopeOnce);
    present = (watch_info_get_model() == WATCH_INFO_MODEL_PEBBLE_2_SE ||
               (access & HealthServiceAccessibilityMaskNotSupported)) ? 0 : 1;
  }
  return present == 1;
#else
  return false;
#endif
}

// A stored or received mode that needs a heart-rate monitor falls back to steps.
static uint8_t usable_mode(uint8_t mode) {
  return (mode == MODE_HEART && !hrm_present()) ? MODE_STEPS : mode;
}

// Refresh only the health metric currently visible in the complication.
// Returns true when the cached value changed and the complication needs redraw.
static bool update_health_cache(void) {
  time_t now = time(NULL);
  time_t start_today = time_start_of_today();

  if (active_display_metric == MODE_STEPS) {
    HealthServiceAccessibilityMask access =
      health_service_metric_accessible(HealthMetricStepCount, start_today, now);
    if (access & HealthServiceAccessibilityMaskAvailable) {
      int steps = (int)health_service_sum_today(HealthMetricStepCount);
      if (steps != cached_steps) {
        cached_steps = steps;
        return true;
      }
    }
  } else if (active_display_metric == MODE_HEART && hrm_present()) {
    // Use aggregate_averaged_accessible: the ordinary metric access check
    // incorrectly reports heart rate unavailable on some supported firmware.
    HealthServiceAccessibilityMask access =
      health_service_metric_aggregate_averaged_accessible(
        HealthMetricHeartRateBPM, now, now,
        HealthAggregationAvg, HealthServiceTimeScopeOnce);
    if (access & HealthServiceAccessibilityMaskAvailable) {
      int bpm = (int)health_service_peek_current_value(HealthMetricHeartRateBPM);
      if (bpm > 0 && bpm != cached_bpm) {
        cached_bpm = bpm;
        return true;
      }
    }
  } else if (active_display_metric == MODE_SLEEP) {
    HealthServiceAccessibilityMask access =
      health_service_metric_accessible(HealthMetricSleepSeconds, start_today, now);
    if (access & HealthServiceAccessibilityMaskAvailable) {
      HealthValue sleep_sec = health_service_sum_today(HealthMetricSleepSeconds);
      int hours = (int)(sleep_sec / 3600);
      int mins = (int)((sleep_sec % 3600) / 60);
      if (hours != cached_sleep_hours || mins != cached_sleep_mins) {
        cached_sleep_hours = hours;
        cached_sleep_mins = mins;
        return true;
      }
    }
  }
  return false;
}

// Compact step count: 987, 4.2k, 10.5k, 105k (truncated, never rounded up).
static void format_steps(char *buf, size_t len, int steps) {
  if (steps < 1000) {
    snprintf(buf, len, "%d", steps);
  } else if (steps < 100000) {
    snprintf(buf, len, "%d.%dk", steps / 1000, (steps % 1000) / 100);
  } else {
    snprintf(buf, len, "%dk", steps / 1000);
  }
}

// Cached text measurements for the health complication only.
static struct {
  char metric[16];
  char clock[8];
  GFont font, clock_font;
  GRect clock_frame;
  int cx, box_w, mx, fi;
  bool valid;
} s_metric_layout;

static GFont clock_metric_font(void) {
#if defined(PBL_PLATFORM_EMERY)
  return s_time_font ? s_time_font : fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD);
#else
  return fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD);
#endif
}

// Left edge of the clock digits, which shifts with 1- vs 2-digit hours.
static int clock_left_edge(const char *time_str, GRect tf, GFont time_font) {
  int clock_left = device_width;
  if (time_str) {
    GSize ts = graphics_text_layout_get_content_size(time_str, time_font,
      GRect(0, 0, 2 * device_width, tf.size.h), GTextOverflowModeWordWrap, GTextAlignmentLeft);
    clock_left = tf.origin.x + tf.size.w - ts.w;
  }
  return clock_left;
}

// Width available to the metric text, which is centred on cx, before it would
// run into the clock digits. The 144 px watches have little room left of the
// clock, so there the text may also slide left of centre (see metric_center()).
static int metric_max_width(int cx, int clock_left) {
  if (device_width <= 144) {
    return (clock_left - 2) < 2 * cx ? (clock_left - 2) : 2 * cx;
  }
  int right_room = clock_left - 2 - cx;
  return 2 * (right_room < cx ? right_room : cx);
}

static int metric_center(int cx, int clock_left, int text_w) {
  if (device_width <= 144 && cx + text_w / 2 > clock_left - 2) {
    return clock_left - 2 - text_w / 2;
  }
  return cx;
}
#endif

void weather_layer_update_callback(Layer *me, GContext* ctx) {
  (void)me;
  setColors(ctx);

#if defined(HAS_COMPLICATION)
  if (active_display_metric == MODE_NONE) {
    return;
  }
  if (active_display_metric == MODE_WEATHER) {
#endif
    static char temp_current[10] = "N/A ";
    static char cond_current[2] = "0";
    if (weather.current < 900) {
      snprintf(temp_current, sizeof(temp_current), "%d\u00b0", weather.current);
    } else {
      snprintf(temp_current, sizeof(temp_current), "N/A");
    }
    snprintf(cond_current, sizeof(cond_current), "%s", weather.condition);

#if defined(PBL_COLOR)
    if (semantic_colors_on()) { graphics_context_set_text_color(ctx, weather_glyph_color(cond_current[0])); }
#endif
    graphics_draw_text(ctx, cond_current, climacons, GRect(2, SY(16) + WEATHER_ICON_NUDGE, SY(34) + WEATHER_ICON_GROW, SY(34) + WEATHER_ICON_GROW), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    graphics_context_set_text_color(ctx, FACE_FG);
    graphics_draw_text(ctx, temp_current, fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_28 : FONT_KEY_GOTHIC_24), GRect(2, SY(42) + WEATHER_TEMP_NUDGE, SY(36), SY(36)), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);

#if defined(HAS_COMPLICATION)
  } else {
    static char metric_text[16] = "";

    // Set the drawing color to automatically match your Light/Dark theme
    GColor icon_color = FACE_FG;
#if defined(PBL_COLOR)
    if (semantic_colors_on()) {
      if (active_display_metric == MODE_STEPS) { icon_color = theme.steps; }
      else if (active_display_metric == MODE_HEART) { icon_color = heart_color(); }
    }
#endif
    graphics_context_set_fill_color(ctx, icon_color);
    graphics_context_set_stroke_color(ctx, icon_color);

#if defined(PBL_COLOR)
    // Turn on Anti-Aliasing for smooth custom vectors on color screens
    graphics_context_set_antialiased(ctx, true);
#endif

    // Centre the metrics on the same column as the weather glyph and temperature
    int cx = 2 + SY(18);

    if (active_display_metric == MODE_STEPS) {
      format_steps(metric_text, sizeof(metric_text), cached_steps);
      int cy_steps = SY(30);

      // Draw Left Footprint
      graphics_fill_rect(ctx, GRect(cx - ICON(11), cy_steps, ICON(8), ICON(14)), ICON(4), GCornersAll);
      // Draw Right Footprint
      graphics_fill_rect(ctx, GRect(cx + ICON(3), cy_steps - ICON(6), ICON(8), ICON(14)), ICON(4), GCornersAll);
    }
    else if (active_display_metric == MODE_HEART) {
      if (cached_bpm > 0) {
        snprintf(metric_text, sizeof(metric_text), "%d", cached_bpm);
      } else {
        snprintf(metric_text, sizeof(metric_text), "--");
      }
      int r = ICON(6);            // lobe radius; the point keeps its length
      int cy_heart = SY(31) - 1;  // row of the lobe centres; the heart spans cy-r .. cy+ICON(16)
      int tri_h = ICON(16);

      // Draw Heart Lobes
      graphics_fill_circle(ctx, GPoint(cx - r, cy_heart), r);
      graphics_fill_circle(ctx, GPoint(cx + r, cy_heart), r);

      // Bottom triangle, starting at the lobes' outer edges (half-width 2r) so the sides don't pinch
      for (int i = 0; i <= tri_h; i++) {
        int half = 2 * r * (tri_h - i) / tri_h;
        graphics_fill_rect(ctx, GRect(cx - half, cy_heart + i, 2 * half + 1, 1), 0, GCornerNone);
      }
    }
    else if (active_display_metric == MODE_SLEEP) {
      snprintf(metric_text, sizeof(metric_text), "%dh%02d", cached_sleep_hours, cached_sleep_mins);

      // Draw Moon using the weather font with enough vertical height for the 48 px Emery glyph
#if defined(PBL_COLOR)
      if (semantic_colors_on()) { graphics_context_set_text_color(ctx, theme.sleep); }
#endif
      graphics_draw_text(ctx, "N", climacons, GRect(cx - SY(25), SY(20) + MOON_NUDGE, SY(50), SY(34) + WEATHER_ICON_GROW), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }

    graphics_context_set_text_color(ctx, FACE_FG);
    // Cache measurements, not pixels: every actual redraw still paints the
    // current colors and icon. Seconds alone do not change these inputs.
    const char *raw_clock_text = text_layer_get_text(time_layer);
    const char *clock_text = raw_clock_text ? raw_clock_text : "";
    GRect clock_frame = layer_get_frame(text_layer_get_layer(time_layer));
    GFont clock_font = clock_metric_font();
    if (!raw_clock_text || !s_metric_layout.valid ||
        strcmp(s_metric_layout.metric, metric_text) != 0 ||
        strcmp(s_metric_layout.clock, clock_text) != 0 ||
        s_metric_layout.clock_font != clock_font ||
        s_metric_layout.clock_frame.origin.x != clock_frame.origin.x ||
        s_metric_layout.clock_frame.size.w != clock_frame.size.w ||
        s_metric_layout.clock_frame.size.h != clock_frame.size.h ||
        s_metric_layout.cx != cx) {
      int clock_left = clock_left_edge(raw_clock_text, clock_frame, clock_font);
      int max_w = metric_max_width(cx, clock_left);
      const bool big = device_height > 168;
      const char *font_keys[] = { big ? FONT_KEY_GOTHIC_28 : FONT_KEY_GOTHIC_24,
                                  big ? FONT_KEY_GOTHIC_24 : FONT_KEY_GOTHIC_18,
                                  big ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14 };
      int fi = 0;
      GSize metric_size = GSize(0, 0);
      GFont metric_font = NULL;
      for (; fi < 3; fi++) {
        metric_font = fonts_get_system_font(font_keys[fi]);
        metric_size = graphics_text_layout_get_content_size(metric_text, metric_font,
          GRect(0, 0, 200, 40), GTextOverflowModeWordWrap, GTextAlignmentLeft);
        if (metric_size.w <= max_w) break;
      }
      if (fi == 3) fi = 2;
      s_metric_layout.font = metric_font;
      s_metric_layout.box_w = metric_size.w + 6;
      s_metric_layout.mx = metric_center(cx, clock_left, metric_size.w);
      s_metric_layout.fi = fi;
      s_metric_layout.clock_font = clock_font;
      s_metric_layout.clock_frame = clock_frame;
      s_metric_layout.cx = cx;
      copy_cstring(s_metric_layout.metric, sizeof(s_metric_layout.metric), metric_text);
      copy_cstring(s_metric_layout.clock, sizeof(s_metric_layout.clock), clock_text);
      s_metric_layout.valid = raw_clock_text != NULL;
    }
    static const int font_nudge[] = { 0, 3, 6 };
    int y = SY(42) + WEATHER_TEMP_NUDGE + font_nudge[s_metric_layout.fi];
#if defined(PBL_PLATFORM_EMERY)
    // Give the sleep duration a little more breathing room above seconds.
    if (active_display_metric == MODE_SLEEP && s_metric_layout.fi > 0) { y -= 2; }
#endif
    graphics_draw_text(ctx, metric_text, s_metric_layout.font,
      GRect(s_metric_layout.mx - s_metric_layout.box_w / 2, y, s_metric_layout.box_w, SY(36)),
      GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
#endif
}

void splash_layer_update_callback(Layer *me, GContext* ctx) {
  (void)me;
  setColors(ctx);
  graphics_draw_text(ctx, "Timely 2", fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GRect(0, 0, device_width, SY(36)), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, CONFIG_VERSION, fonts_get_system_font(FONT_KEY_GOTHIC_28), GRect(0, SY(32), device_width, SY(36)), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

void calendar_layer_update_callback(Layer *me, GContext* ctx) {
  (void)me;
  int mon = currentTime->tm_mon;
  int year = currentTime->tm_year + 1900;
  int daysThisMonth = daysInMonth(mon, year);
  int specialDay = currentTime->tm_wday - settings.dayOfWeekOffset;

  int show_last = 1;
  int show_next = 1;
  switch ( adv_settings.week_pattern ) {
    case 0: break;
    case 1: show_last = 2; show_next = 0; break;
    case 2: show_last = 0; show_next = 2; break;
  }

  int calendar[21];
  int cellNum = 0;
  int daysVisPrevMonth = 0;
  int daysVisNextMonth = 0;
  int daysPriorToToday = specialDay;
  int daysAfterToday = (6 - specialDay) % 7;

  if (currentTime->tm_wday < settings.dayOfWeekOffset) {
    daysPriorToToday += 7 * (show_last+1);
    specialDay += 7;
  } else {
    daysPriorToToday += 7 * show_last;
  }
  daysAfterToday += 7 * show_next;

  if ( daysPriorToToday >= currentTime->tm_mday ) {
    int prevMon = (mon == 0) ? 11 : mon - 1;
    int prevYear = (mon == 0) ? year - 1 : year;
    int daysInPrevMonth = daysInMonth(prevMon, prevYear);
    daysVisPrevMonth = daysPriorToToday - currentTime->tm_mday + 1;
    for (int i = 0; i < daysVisPrevMonth; i++, cellNum++ ) {
      calendar[cellNum] = daysInPrevMonth + i - daysVisPrevMonth + 1;
    }
  }

  int firstDayShownThisMonth = daysVisPrevMonth + currentTime->tm_mday - daysPriorToToday;
  for (int i = firstDayShownThisMonth; i < currentTime->tm_mday; i++, cellNum++ ) {
    calendar[cellNum] = i;
  }

  calendar[cellNum] = currentTime->tm_mday;
  cellNum++;

  if ( currentTime->tm_mday + daysAfterToday > daysThisMonth ) {
    daysVisNextMonth = currentTime->tm_mday + daysAfterToday - daysThisMonth;
  }

  int daysLeftThisMonth = daysAfterToday - daysVisNextMonth;
  for (int i = 0; i < daysLeftThisMonth; i++, cellNum++ ) {
    calendar[cellNum] = i + currentTime->tm_mday + 1;
  }

  for (int i = 0; i < daysVisNextMonth; i++, cellNum++ ) {
    calendar[cellNum] = i + 1;
  }

  #define CAL_DAYS 7
  #define CAL_GAP 1
  #define CAL_LEFT 2
  int cal_height = SY(18);
  int cal_width = (device_width - 2 * CAL_LEFT) / CAL_DAYS;
  int weeks = 3;

  GFont current = cal_normal;
  int font_vert_offset = 0;

  if (settings.grid) {
    graphics_context_set_fill_color(ctx, THEME_GRID);
    graphics_fill_rect(ctx, GRect (CAL_LEFT + CAL_GAP, cal_height - CAL_GAP, device_width - 2 * (CAL_LEFT + CAL_GAP), cal_height * weeks), 0, GCornerNone);
  }
  setColors(ctx);
  graphics_context_set_text_color(ctx, THEME_SECONDARY);

  for (int col = 0; col < CAL_DAYS; col++) {
    int weekday = col + settings.dayOfWeekOffset;
    if (weekday > 6) { weekday -= 7; }

    if (col == specialDay) {
      current = cal_bold;
      font_vert_offset = -3;
#if defined(PBL_COLOR)
      if (!gcolor_equal(THEME_TODAY, FACE_FG)) { graphics_context_set_text_color(ctx, THEME_TODAY); }
#endif
    }

    graphics_draw_text(ctx, lang_gen.abbrDaysOfWeek[weekday], current, GRect(cal_width * col + CAL_LEFT + CAL_GAP, CAL_GAP + font_vert_offset, cal_width, cal_height), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    if (col == specialDay) {
      current = cal_normal;
      font_vert_offset = 0;
      graphics_context_set_text_color(ctx, THEME_SECONDARY);
    }
  }

  GFont normal = fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
  GFont bold = fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
  current = normal;
  font_vert_offset = 0;
  int week = 0;
  int specialRow = show_last+1;

  for (int row = 1; row <= 3; row++) {
    week++;
    for (int col = 0; col < CAL_DAYS; col++) {
      int cell = col + 7 * (row - 1);
      bool past = cell < specialDay + 7 * (specialRow - 1);
      graphics_context_set_text_color(ctx, past ? THEME_MUTED : FACE_FG);

      if ( row == specialRow && col == specialDay) {
        if (settings.day_invert) {
          graphics_context_set_fill_color(ctx, THEME_TODAY);
          graphics_context_set_text_color(ctx, THEME_TODAY_TEXT);
        }
        current = bold;
        font_vert_offset = -3;
      }

      graphics_fill_rect(ctx, GRect (cal_width * col + CAL_LEFT + CAL_GAP, cal_height * week, cal_width - CAL_GAP, cal_height - CAL_GAP), 0, GCornerNone);

      char date_text[3];
      snprintf(date_text, sizeof(date_text), "%d", calendar[cell]);
      graphics_draw_text(ctx, date_text, current, GRect(cal_width * col + CAL_LEFT, cal_height * week - CAL_GAP + font_vert_offset, cal_width, cal_height), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);

      if ( row == specialRow && col == specialDay) {
        setColors(ctx);
        current = normal;
        font_vert_offset = 0;
      }
    }
  }
}

void update_date_text(void) {
  char date_text[24] = "";
  static char date_string[64];

  if (settings.date_format < 195) {
    char date_text_2[24];
    switch ( settings.date_format ) {
      case 0:
        strftime(date_text, sizeof(date_text), "%d, %Y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s", lang_months.monthsNames[currentTime->tm_mon], date_text);
        break;
      case 1:
        strftime(date_text, sizeof(date_text), "%d, '%y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s", lang_months.monthsNames[currentTime->tm_mon], date_text);
        break;
      case 2:
        strftime(date_text, sizeof(date_text), "%d, %Y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s", lang_gen.abbrMonthsNames[currentTime->tm_mon], date_text);
        break;
      case 3:
        strftime(date_text, sizeof(date_text), "%d, '%y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s", lang_gen.abbrMonthsNames[currentTime->tm_mon], date_text);
        break;
      case 11:
        strftime(date_text, sizeof(date_text), "%d", currentTime);
        strftime(date_text_2, sizeof(date_text_2), "%Y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s %s", date_text, lang_months.monthsNames[currentTime->tm_mon], date_text_2);
        break;
      case 12:
        strftime(date_text, sizeof(date_text), "%d", currentTime);
        strftime(date_text_2, sizeof(date_text_2), "'%y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s %s", date_text, lang_months.monthsNames[currentTime->tm_mon], date_text_2);
        break;
      case 13:
        strftime(date_text, sizeof(date_text), "%d", currentTime);
        strftime(date_text_2, sizeof(date_text_2), "%Y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s %s", date_text, lang_gen.abbrMonthsNames[currentTime->tm_mon], date_text_2);
        break;
      case 14:
        strftime(date_text, sizeof(date_text), "%d", currentTime);
        strftime(date_text_2, sizeof(date_text_2), "'%y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s %s %s", date_text, lang_gen.abbrMonthsNames[currentTime->tm_mon], date_text_2);
        break;
      default:
        strftime(date_text, sizeof(date_text), "%m/%d/%Y", currentTime);
        snprintf(date_string, sizeof(date_string), "%s", date_text);
        break;
    }
  } else {
    if ((settings.date_format >= 195) && (settings.date_format <= 254)) {
      // The 60 legacy formats are 12 field orders x 5 separators.
      // Generate the same strftime format without a 60-pointer table.
      static const char fields[] = "mdYmdymeYmeydmYdmyemYemyYmdymdYmeyme";
      static const char separators[] = ".-/ ";
      unsigned int index = settings.date_format - 195;
      const char *order = fields + (index / 5) * 3;
      unsigned int sep = index % 5;
      char format[9];
      unsigned int pos = 0;
      for (unsigned int i = 0; i < 3; i++) {
        if (i && sep < 4) format[pos++] = separators[sep];
        format[pos++] = '%';
        format[pos++] = order[i];
      }
      format[pos] = '\0';
      strftime(date_text, sizeof(date_text), format, currentTime);
    } else {
      strftime(date_text, sizeof(date_text), "%Y-%m-%d", currentTime);
    }
    snprintf(date_string, sizeof(date_string), "%s", date_text);
  }
  text_layer_set_text(date_layer, date_string);
}

void update_time_text(void) {
  static char time_text[] = "00:00";
  const char *time_format;

  if (clock_is_24h_style()) {
    time_format = "%R";
  } else {
    time_format = "%I:%M";
  }

  strftime(time_text, sizeof(time_text), time_format, currentTime);

  if (!clock_is_24h_style() && (time_text[0] == '0')) {
    memmove(time_text, &time_text[1], sizeof(time_text) - 1);
  }
  text_layer_set_text(time_layer, time_text);
}

void update_day_text(TextLayer *which_layer) {
  text_layer_set_text(which_layer, lang_days.DaysOfWeek[currentTime->tm_wday]);
}

void update_month_text(TextLayer *which_layer) {
  text_layer_set_text(which_layer, lang_months.monthsNames[currentTime->tm_mon]);
}

void update_week_text(TextLayer *which_layer) {
  static char week_text[] = "W00";
  char week_format[] = "W%V";
  if (settings.week_format == 1) {
    week_format[2] = 'U';
  } else if (settings.week_format == 2) {
    week_format[2] = 'W';
  }
  strftime(week_text, sizeof(week_text), week_format, currentTime);
  text_layer_set_text(which_layer, week_text);
}

void update_ampm_text(TextLayer *which_layer) {
  if (currentTime->tm_hour < 12 ) {
    text_layer_set_text(which_layer, lang_gen.abbrTime[0]);
  } else {
    text_layer_set_text(which_layer, lang_gen.abbrTime[1]);
  }
}

void update_seconds_text(TextLayer *which_layer) {
  static char seconds_text[] = "00";
  strftime(seconds_text, sizeof(seconds_text), "%S", currentTime);
  text_layer_set_text(which_layer, seconds_text);
}

char *get_doy_text(void) {
  static char doy_text[] = "D000";
  strftime(doy_text, sizeof(doy_text), "D%j", currentTime);
  return doy_text;
}

char *get_dliy_text(void) {
  static char dliy_text[14] = "R000";
  int daysThisFeb = daysInMonth(1, currentTime->tm_year + 1900);
  int daysThisYear = 365;
  if (daysThisFeb == 29) { daysThisYear = 366; }
  int daysSinceJanFirst = currentTime->tm_yday;
  int daysLeftThisYear = daysThisYear - daysSinceJanFirst - 1;
  snprintf(dliy_text, sizeof(dliy_text), "R%03d", daysLeftThisYear);
  return dliy_text;
}

void update_doy_text(TextLayer *which_layer) {
  text_layer_set_text(which_layer, get_doy_text());
}

void update_dliy_text(TextLayer *which_layer) {
  text_layer_set_text(which_layer, get_dliy_text());
}

void update_doy_dliy_text(TextLayer *which_layer) {
  static char doy_dliy_text[] = "D000/R000";
  snprintf(doy_dliy_text, sizeof(doy_dliy_text), "%s/%s", get_doy_text(), get_dliy_text());
  text_layer_set_text(which_layer, doy_dliy_text);
}

void update_timezone_text(TextLayer *which_layer) {
  static char timezone_text[12];
  int tz_hours = 0;
  int tz_mins = 0;
  tz_mins = timezone_offset % 4;
  tz_hours = (timezone_offset - tz_mins)/ 4;
  tz_mins = tz_mins * 15;
  if (timezone_offset == TIMEZONE_UNINITIALIZED) {
    snprintf(timezone_text, sizeof(timezone_text), "UTC ?");
  } else if (timezone_offset > 0) {
    if (tz_mins == 0) {
      snprintf(timezone_text, sizeof(timezone_text), "UTC-%d", tz_hours);
    } else {
      snprintf(timezone_text, sizeof(timezone_text), "UTC-%d:%02d", tz_hours, tz_mins);
    }
  } else {
    if (tz_mins == 0) {
      snprintf(timezone_text, sizeof(timezone_text), "UTC+%d", abs(tz_hours));
    } else {
      snprintf(timezone_text, sizeof(timezone_text), "UTC+%d:%02d", abs(tz_hours), abs(tz_mins));
    }
  }
  text_layer_set_text(which_layer, timezone_text);
}

void process_show_week(void) {
  switch ( settings.show_week ) {
    case 0: return;
    case 1: update_week_text(week_layer); break;
    case 2: update_timezone_text(week_layer); break;
    case 3: update_ampm_text(week_layer); break;
    case 4: update_doy_text(week_layer); break;
    case 5: update_dliy_text(week_layer); break;
    case 6: update_seconds_text(week_layer); break;
  }
}

void process_show_day(void) {
  switch ( settings.show_day ) {
    case 0: return;
    case 1: update_day_text(day_layer); break;
    case 2: update_month_text(day_layer); break;
    case 3: update_timezone_text(day_layer); break;
    case 4: update_week_text(day_layer); break;
    case 5: update_ampm_text(day_layer); break;
    case 6: update_doy_dliy_text(day_layer); break;
  }
}

void process_show_ampm(void) {
  switch ( settings.show_am_pm ) {
    case 0: return;
    case 1: update_ampm_text(ampm_layer); break;
    case 2: update_timezone_text(ampm_layer); break;
    case 3: update_week_text(ampm_layer); break;
    case 4: update_doy_text(ampm_layer); break;
    case 5: update_dliy_text(ampm_layer); break;
    case 6: update_seconds_text(ampm_layer); break;
  }
}

void position_connection_layer(void) {
  layer_set_frame(text_layer_get_layer(text_connection_layer), GRect(20 + STAT_BT_ICON_LEFT, 0, stat_batt_left - (20 + STAT_BT_ICON_LEFT), SY(22)));
}

void position_date_layer(void) {
  int date_vert_offset = showing_statusbar ? -9 : -5;
  layer_set_frame(text_layer_get_layer(date_layer), GRect(REL_CLOCK_DATE_LEFT, REL_CLOCK_DATE_TOP + date_vert_offset, device_width - 4, SY(REL_CLOCK_DATE_HEIGHT)));
}

void position_day_layer(void) {
  layer_set_frame(text_layer_get_layer(day_layer), GRect(REL_CLOCK_DATE_LEFT, SY(REL_CLOCK_SUBTEXT_TOP), device_width - 4, SY(REL_CLOCK_DATE_HEIGHT)));
}

void position_time_layer(void) {
  int time_offset, weather_offset;
  if (!settings.show_day && !settings.show_week && !settings.show_am_pm) {
    time_offset = SY(12);
    weather_offset = 0;
  } else {
    time_offset = SY(2);
    weather_offset = SY(-10);
  }
  layer_set_frame( text_layer_get_layer(time_layer), GRect(REL_CLOCK_TIME_LEFT, SY(REL_CLOCK_TIME_TOP) + time_offset, device_width, SY(REL_CLOCK_TIME_HEIGHT)) );
  layer_set_frame( weather_layer, GRect(REL_CLOCK_TIME_LEFT, weather_offset, device_width, layout_slot_height) );
}

void update_datetime_subtext(void) {
  process_show_week();
  process_show_day();
  process_show_ampm();
}

void update_datetime_layers(void) {
  update_date_text();
  update_time_text();
  update_datetime_subtext();
}

void statusbar_visible(void) {
  if (adv_settings.showStatus == 0) {
    showing_statusbar = false;
  } else if (adv_settings.showStatus == 1) {
    showing_statusbar = true;
  } else if (battery_percent <= adv_settings.showStatusBat) {
    showing_statusbar = true;
  } else {
    showing_statusbar = false;
  }
}

void toggle_weather(void) {
  if (complication_visible()) {
    text_layer_set_text_alignment(time_layer, GTextAlignmentRight);
    layer_set_hidden(weather_layer, false);
  } else {
    layer_set_hidden(weather_layer, true);
    text_layer_set_text_alignment(time_layer, GTextAlignmentCenter);
  }
}

void update_battery_text_size(bool is_large) {
#if defined(PBL_PLATFORM_EMERY)
  if (is_large) {
    layer_set_frame(text_layer_get_layer(text_phone_battery_layer), GRect(4, s_batt_top - 6, 80, s_batt_height + 10));
    text_layer_set_font(text_phone_battery_layer, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  } else {
    layer_set_frame(text_layer_get_layer(text_phone_battery_layer), GRect(4, s_batt_top - 3, 64, s_batt_height + 4));
    text_layer_set_font(text_phone_battery_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  }
#else
  (void)is_large;
#endif
}

void toggle_statusbar(void) {
  if (showing_statusbar) {
    layer_set_hidden(statusbar, false);
    layer_add_child(datetime_layer, text_layer_get_layer(date_layer));

    if (complication_visible() && (settings.show_day || settings.show_week || settings.show_am_pm)) {
      text_layer_set_text_alignment(date_layer, GTextAlignmentRight);
      update_battery_text_size(true);
    } else {
      text_layer_set_text_alignment(date_layer, GTextAlignmentCenter);
      update_battery_text_size(false);
    }

    layer_add_child(statusbar, bitmap_layer_get_layer(bmp_charging_layer));
    layer_add_child(statusbar, battery_layer);

  } else {
    layer_set_hidden(statusbar, true);
    layer_add_child(slot_status, text_layer_get_layer(date_layer));
    text_layer_set_text_alignment(date_layer, GTextAlignmentCenter);
    update_battery_text_size(false);

    layer_add_child(datetime_layer, bitmap_layer_get_layer(bmp_charging_layer));
    layer_add_child(datetime_layer, battery_layer);
  }
  position_date_layer();
}

void battery_layer_update_callback(Layer *me, GContext* ctx) {
  (void)me;
  setColors(ctx);

  graphics_draw_rect(ctx, GRect(stat_batt_left, s_batt_top, s_batt_width, s_batt_height));
  graphics_draw_rect(ctx, GRect(stat_batt_left + s_batt_width - 1,
                                s_batt_top + (s_batt_height - s_batt_nib_height)/2,
                                STAT_BATT_NIB_WIDTH,
                                s_batt_nib_height));

  uint8_t battery_meter = battery_percent * (s_batt_width - 4) / 100;
  GColor fill_color = FACE_FG;
  GColor empty_color = FACE_BG;
#if defined(PBL_COLOR)
  bool status = status_colors_on();
  if (status) {
    fill_color = battery_status_color(battery_percent);
  }
#endif

  graphics_context_set_fill_color(ctx, fill_color);
  graphics_fill_rect(ctx, GRect(stat_batt_left + 2, s_batt_top + 2, battery_meter, s_batt_height - 4), 0, GCornerNone);

  char batt_str[5];
  snprintf(batt_str, sizeof(batt_str), "%d", battery_percent);
  GFont batt_font = fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14);

  int text_y_offset = (device_height > 168) ? 3 : 2;
  GRect tb = GRect(stat_batt_left, s_batt_top - text_y_offset, s_batt_width, s_batt_height + 4);

  // Below 50% the digits sit mostly over the empty part of the gauge.
#if defined(PBL_COLOR)
  GColor text_color = (battery_percent >= 50) ? (status ? gcolor_legible_over(fill_color) : empty_color) : FACE_FG;
#else
  GColor text_color = (battery_percent >= 50) ? empty_color : FACE_FG;
#endif
  GColor outline_color = (battery_percent >= 50) ? fill_color : empty_color;

  graphics_context_set_text_color(ctx, outline_color);
  graphics_draw_text(ctx, batt_str, batt_font, GRect(tb.origin.x - 1, tb.origin.y, tb.size.w, tb.size.h), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, batt_str, batt_font, GRect(tb.origin.x + 1, tb.origin.y, tb.size.w, tb.size.h), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, batt_str, batt_font, GRect(tb.origin.x, tb.origin.y - 1, tb.size.w, tb.size.h), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, batt_str, batt_font, GRect(tb.origin.x, tb.origin.y + 1, tb.size.w, tb.size.h), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);

  graphics_context_set_text_color(ctx, text_color);
  graphics_draw_text(ctx, batt_str, batt_font, tb, GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

static void request_weather(void *data) {
  (void)data;
  // A fired AppTimer is no longer valid. Clear the handle before any early return.
  weather_request = NULL;
  if (!bluetooth_connected || !weather_visible()) return;

  DictionaryIterator *iter = NULL;
  AppMessageResult result = app_message_outbox_begin(&iter);
  if (result != APP_MSG_OK || iter == NULL) return;

  if (dict_write_uint8(iter, MESSAGE_KEY_message_type, MSG_VAL_REQUEST_WEATHER) != DICT_OK) return;
  if (dict_write_uint8(iter, MESSAGE_KEY_weather_fmt, adv_settings.weather_format) != DICT_OK) return;

  result = app_message_outbox_send();
  if (result == APP_MSG_OK && weather.requests < 100) {
    weather.requests++;
  }
}

static void schedule_weather_request(uint32_t delay_ms) {
  if (!weather_visible() || weather_request != NULL) return;
  weather_request = app_timer_register(delay_ms, &request_weather, NULL);
}

static void cancel_weather_request(void) {
  if (weather_request != NULL) {
    app_timer_cancel(weather_request);
    weather_request = NULL;
  }
}

static void request_timezone(void *data) {
  (void)data;
  // A fired AppTimer is no longer valid. Clear the handle before any early return.
  timezone_request = NULL;

  DictionaryIterator *iter = NULL;
  AppMessageResult result = app_message_outbox_begin(&iter);
  if (result != APP_MSG_OK || iter == NULL) return;

  if (dict_write_uint8(iter, MESSAGE_KEY_message_type, MSG_VAL_TIMEZONE_OFFSET) != DICT_OK) return;

  app_message_outbox_send();
}

static void schedule_timezone_request(uint32_t delay_ms) {
  if (timezone_request != NULL) return;
  timezone_request = app_timer_register(delay_ms, &request_timezone, NULL);
}

#if DEBUGLOG == 1
static void watch_version_send(void *data) {
  (void)data;
  DictionaryIterator *iter = NULL;
  AppMessageResult result = app_message_outbox_begin(&iter);

  if (iter == NULL || result != APP_MSG_OK) { return; }

  if (dict_write_uint8(iter, MESSAGE_KEY_message_type, MSG_VAL_SEND_WATCH_VERSION) != DICT_OK) return;
  if (dict_write_uint8(iter, MESSAGE_KEY_send_watch_version, settings.version) != DICT_OK) return;
  if (dict_write_cstring(iter, MESSAGE_KEY_send_config_version, CONFIG_VERSION) != DICT_OK) return;

  app_message_outbox_send();
}
#endif

void set_status_charging_icon(void) {
  bool hidden = true;
  GBitmap *icon = NULL;

  if (battery_charging) {
    hidden = false;
    icon = image_charging_icon;
  } else if (dnd_period_active || system_quiet_time_active()) {
    hidden = false;
    icon = image_dnd_icon;
  } else if (!battery_plugged && settings.vibe_hour && vibe_period_active) {
    hidden = false;
    icon = image_hourvibe_icon;
  }

  if (s_last_charging_hidden != (int8_t)hidden) {
    layer_set_hidden(bitmap_layer_get_layer(bmp_charging_layer), hidden);
    s_last_charging_hidden = (int8_t)hidden;
  }
  if (!hidden && s_last_charging_icon != icon) {
    bitmap_layer_set_bitmap(bmp_charging_layer, icon);
    s_last_charging_icon = icon;
  }
}

static void toggle_slot_bottom(void *data) {
  Layer* which = (Layer*)data;
  if (s_bottom_active_layer != NULL) { layer_set_hidden(s_bottom_active_layer, true); }
  s_bottom_active_layer = which;
  if (s_bottom_active_layer != NULL) { layer_set_hidden(s_bottom_active_layer, false); }
  bottom_toggle = NULL;
}

static void handle_battery(BatteryChargeState charge_state) {
  bool first_seen = !s_battery_state_seen;
  s_battery_state_seen = true;

  bool prev_showing = showing_statusbar;
  bool prev_charging = battery_charging;
  bool prev_plugged = battery_plugged;
  uint8_t prev_percent = battery_percent;

  battery_percent = charge_state.charge_percent;
  battery_charging = charge_state.is_charging;
  battery_plugged = charge_state.is_plugged;

  if (first_seen || battery_charging != prev_charging || battery_plugged != prev_plugged) {
    set_status_charging_icon();
  }
  if (first_seen || battery_percent != prev_percent) {
    layer_mark_dirty(battery_layer);
  }
  statusbar_visible();
  if (showing_statusbar != prev_showing) {
    toggle_statusbar();
  }
  handle_vibe_suppression();
}

void generate_vibe(uint32_t vibe_pattern_number) {
  if (vibe_suppression || system_quiet_time_active()) { return; }
  vibes_cancel();
  switch ( vibe_pattern_number ) {
    case 0: return;
    case 1: vibes_short_pulse(); break;
    case 2: vibes_double_pulse(); break;
    case 3:
      vibes_enqueue_custom_pattern( (VibePattern) {
        .durations = (uint32_t []) {200, 100, 200, 100, 200},
        .num_segments = 5
      } );
      break;
    case 4: vibes_long_pulse(); break;
    case 5:
      vibes_enqueue_custom_pattern( (VibePattern) {
        .durations = (uint32_t []) {50, 200, 50, 200, 50, 200, 50},
        .num_segments = 7
      } );
      break;
    case 6:
      vibes_enqueue_custom_pattern( (VibePattern) {
        .durations = (uint32_t []) {100, 200, 100, 200, 100, 200, 100},
        .num_segments = 7
      } );
      break;
    case 7:
      vibes_enqueue_custom_pattern( (VibePattern) {
        .durations = (uint32_t []) {500, 250, 500, 250, 500, 250, 500},
        .num_segments = 7
      } );
      break;
    default: return;
  }
}

void toggle_phone_battery_display(void) {
  if (settings.track_battery) {
    layer_set_hidden(text_layer_get_layer(text_phone_battery_layer), false);
    layer_set_hidden(text_layer_get_layer(text_connection_layer), true);
  } else {
    layer_set_hidden(text_layer_get_layer(text_phone_battery_layer), true);
    layer_set_hidden(text_layer_get_layer(text_connection_layer), false);
  }
}

static void set_connection_icon(void) {
  bitmap_layer_set_bitmap(bmp_connection_layer, bluetooth_connected ? image_connection_icon : image_noconnection_icon);
}

void update_connection(void) {
  text_layer_set_text(text_connection_layer, bluetooth_connected ? lang_gen.statuses[0] : lang_gen.statuses[1]) ;
  if (bluetooth_connected) {
    generate_vibe(settings.vibe_pat_connect);
  } else {
    generate_vibe(settings.vibe_pat_disconnect);
  }
  set_connection_icon();
}

static void handle_bluetooth(bool connected) {
  // The first peek during init establishes state; it is not a reconnect.
  if (!bluetooth_state_seen) {
    bluetooth_state_seen = true;
    if (bluetooth_connected != connected) {
      bluetooth_connected = connected;
      update_connection();
    }
    return;
  }

  if (bluetooth_connected != connected) {
    bluetooth_connected = connected;
    update_connection();
    if (bluetooth_connected) {
      if (weather.current == 999) { weather.requests = 0; }
      if (weather_visible() && !weather_is_fresh()) {
        schedule_weather_request(1500);
      }
      if (timezone_displayed() || settings.track_battery) {
        // Refresh visible timezone and allow phone battery to sync on reconnect.
        schedule_timezone_request(5000);
      }
    } else {
      cancel_weather_request();
    }
  }
}

// Set weight only on setup/settings changes, never on each second tick.
static void set_subtext_fonts(void) {
  GFont normal = fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
  GFont bold = fonts_get_system_font(device_height > 168 ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  text_layer_set_font(week_layer, (settings.show_week == 3 || settings.show_week == 6) ? bold : normal);
  text_layer_set_font(day_layer, (settings.show_day == 2 || settings.show_day == 5) ? bold : normal);
  text_layer_set_font(ampm_layer, (settings.show_am_pm == 1 || settings.show_am_pm == 6) ? bold : normal);
}

static void set_language_fonts(void) {
  if (device_height > 168) {
    text_layer_set_font(text_connection_layer, fonts_get_system_font(FONT_KEY_GOTHIC_24));
    text_layer_set_font(date_layer, fonts_get_system_font(FONT_KEY_GOTHIC_28));
    cal_normal = fonts_get_system_font(FONT_KEY_GOTHIC_18);
    cal_bold = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  } else {
    text_layer_set_font(text_connection_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18));
    text_layer_set_font(date_layer, fonts_get_system_font(FONT_KEY_GOTHIC_24));
    cal_normal = fonts_get_system_font(FONT_KEY_GOTHIC_14);
    cal_bold = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  }
  position_connection_layer();
  position_date_layer();
  position_time_layer();
  position_day_layer();
}

bool period_check(uint8_t start_incr, uint8_t stop_incr, bool retval_on_equal) {
  if (start_incr == stop_incr) { return retval_on_equal; }
  bool inside_period = false;
  uint8_t current_min_incr = (currentTime->tm_min - (currentTime->tm_min%10))/10;
  uint8_t current_incr = currentTime->tm_hour * 6 + current_min_incr;
  if (start_incr > stop_incr) {
    if (current_incr >= start_incr || current_incr <= stop_incr) {
      inside_period = true;
    }
  } else {
    if (current_incr >= start_incr && current_incr <= stop_incr) {
      inside_period = true;
    }
  }
  return inside_period;
}

bool dnd_period_check(void) {
  dnd_period_active = period_check(adv_settings.DND_start, adv_settings.DND_stop, false);
  return dnd_period_active;
}

bool hourvibe_period_check(void) {
  vibe_period_active = period_check(adv_settings.vibe_hour_start, adv_settings.vibe_hour_stop, true);
  return vibe_period_active;
}

#if defined(PBL_COLOR)
// The icons are white glyphs on black tiles. Recolor them so the glyph takes
// glyph_color and the tile takes the background, blending in between.
static GColor tint_color(GColor src, GColor glyph_color, GColor tile_color) {
  int t = src.r + src.g + src.b;
  GColor out = src;
  out.r = (tile_color.r * (9 - t) + glyph_color.r * t + 4) / 9;
  out.g = (tile_color.g * (9 - t) + glyph_color.g * t + 4) / 9;
  out.b = (tile_color.b * (9 - t) + glyph_color.b * t + 4) / 9;
  return out;
}

static void tint_icon(GBitmap *bitmap, GColor glyph_color, GColor tile_color) {
  GBitmapFormat format = gbitmap_get_format(bitmap);
  GColor *palette = gbitmap_get_palette(bitmap);
  if (palette) {
    int colors = (format == GBitmapFormat1BitPalette) ? 2 : (format == GBitmapFormat2BitPalette) ? 4 : 16;
    for (int i = 0; i < colors; i++) {
      palette[i] = tint_color(palette[i], glyph_color, tile_color);
    }
  } else if (format == GBitmapFormat8Bit) {
    GRect bounds = gbitmap_get_bounds(bitmap);
    uint8_t *data = gbitmap_get_data(bitmap);
    int stride = gbitmap_get_bytes_per_row(bitmap);
    for (int y = 0; y < bounds.size.h; y++) {
      for (int x = 0; x < bounds.size.w; x++) {
        GColor *pixel = (GColor *)&data[y * stride + x];
        *pixel = tint_color(*pixel, glyph_color, tile_color);
      }
    }
  }
}
#endif

#if defined(PBL_COLOR)
static GBitmap *load_icon(uint32_t resource_id, GColor glyph_color) {
  GBitmap *bitmap = gbitmap_create_with_resource(resource_id);
  // The plain black and white look keeps the original icons untouched.
  if (bitmap && !plain_look()) {
    tint_icon(bitmap, glyph_color, FACE_BG);
  }
  return bitmap;
}

// (Re)create the status icons in the current theme's colors. The bitmaps are
// recolored in place, so they are reloaded from the resources on every theme change.
static void load_icons(void) {
  GColor bt_off_color = status_colors_on() ? GColorRed : FACE_FG;
  GColor bt_on = semantic_colors_on() ? bt_on_color() : FACE_FG;
  // Detach bitmaps from layers before destroying old handles so hidden layers
  // never retain a dangling pointer to freed memory.
  if (bmp_connection_layer) { bitmap_layer_set_bitmap(bmp_connection_layer, NULL); }
  if (bmp_charging_layer) { bitmap_layer_set_bitmap(bmp_charging_layer, NULL); }

  if (image_connection_icon) { gbitmap_destroy(image_connection_icon); }
  if (image_noconnection_icon) { gbitmap_destroy(image_noconnection_icon); }
  if (image_charging_icon) { gbitmap_destroy(image_charging_icon); }
  if (image_hourvibe_icon) { gbitmap_destroy(image_hourvibe_icon); }
  if (image_dnd_icon) { gbitmap_destroy(image_dnd_icon); }
  image_connection_icon = load_icon(RESOURCE_ID_IMAGE_BT_LINKED_ICON, bt_on);
  image_noconnection_icon = load_icon(RESOURCE_ID_IMAGE_BT_UNLINK_ICON, bt_off_color);
  image_charging_icon = load_icon(RESOURCE_ID_IMAGE_CHARGING_ICON, FACE_FG);
  image_hourvibe_icon = load_icon(RESOURCE_ID_IMAGE_HOURVIBE_ICON, FACE_FG);
  image_dnd_icon = load_icon(RESOURCE_ID_IMAGE_DONOTDISTURB_ICON, FACE_FG);
  // These pointers refer to the former bitmaps after a theme change.
  // Clear the watch's icon cache before set_status_charging_icon() runs.
  s_last_charging_icon = NULL;
  s_last_charging_hidden = -1;
}
#endif

void set_layer_attr(TextLayer *textlayer, GTextAlignment Alignment) {
  text_layer_set_text_alignment(textlayer, Alignment);
  text_layer_set_text_color(textlayer, FACE_FG);
  text_layer_set_background_color(textlayer, GColorClear);
}

void set_layer_attr_sfont(TextLayer *textlayer, const char *font_key, GTextAlignment Alignment) {
  set_layer_attr(textlayer, Alignment);
  text_layer_set_font(textlayer, fonts_get_system_font(font_key));
}

static void window_load(Window *win) {
#if defined(HAS_COMPLICATION)
  s_metric_layout.valid = false;
#endif
#if defined(PBL_PLATFORM_EMERY)
  // Dedicated large clock font. Language text uses Pebble system fonts.
  s_time_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_FUTURA_CONDENSED_65));
#endif

  climacons = fonts_load_custom_font(resource_get_handle(CLIMACONS_RESOURCE));
  cal_normal = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  cal_bold = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);

  Layer *window_layer = window_get_root_layer(win);
#if defined(PBL_PLATFORM_APLITE) || defined(PBL_PLATFORM_BASALT) || \
    defined(PBL_PLATFORM_DIORITE) || defined(PBL_PLATFORM_FLINT)
  const int ox = 0;
  const int layout_slot_bot = s_slot_top_height + layout_slot_height;
#else
  GRect bounds = layer_get_bounds(window_layer);

  device_width = bounds.size.w;
  device_height = bounds.size.h;

  int ox = 0;

  s_slot_top_height = LAYOUT_SLOT_TOP * device_height / 168;
  s_batt_top = STAT_BATT_TOP * device_height / 168;
  s_batt_height = STAT_BATT_HEIGHT * device_height / 168;
  s_batt_nib_height = STAT_BATT_NIB_HEIGHT * device_height / 168;
  s_batt_width = STAT_BATT_WIDTH * device_width / 144;

  layout_slot_height = (device_height - s_slot_top_height) / 2;
  int layout_slot_bot = s_slot_top_height + layout_slot_height;
  stat_batt_left = device_width - s_batt_width - STAT_BATT_NIB_WIDTH - 1;
#endif

  slot_status = layer_create(GRect(ox, LAYOUT_STAT, device_width, s_slot_top_height));
  layer_add_child(window_layer, slot_status);

  statusbar = layer_create(GRect(0, 0, device_width, s_slot_top_height));
  layer_add_child(slot_status, statusbar);
  GRect stat_bounds = layer_get_bounds(statusbar);

  slot_top = layer_create(GRect(ox, s_slot_top_height, device_width, layout_slot_height));
  layer_add_child(window_layer, slot_top);
  GRect slot_top_bounds = layer_get_bounds(slot_top);

  slot_bot = layer_create(GRect(ox, layout_slot_bot, device_width, layout_slot_height));
  layer_add_child(window_layer, slot_bot);
  GRect slot_bot_bounds = layer_get_bounds(slot_bot);

  bmp_connection_layer = bitmap_layer_create( GRect((device_width / 2) - STAT_ICON_SIZE / 2, STAT_BT_ICON_TOP, STAT_ICON_SIZE, STAT_ICON_SIZE) );
  layer_add_child(statusbar, bitmap_layer_get_layer(bmp_connection_layer));
#if !defined(PBL_COLOR)
  // Monochrome watches use the original untinted bitmap startup path.
  image_connection_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_BT_LINKED_ICON);
  image_noconnection_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_BT_UNLINK_ICON);
#endif

  bmp_charging_layer = bitmap_layer_create( GRect(SX(STAT_CHRG_ICON_LEFT), STAT_CHRG_ICON_TOP, STAT_ICON_SIZE, STAT_ICON_SIZE) );
  layer_add_child(statusbar, bitmap_layer_get_layer(bmp_charging_layer));
#if !defined(PBL_COLOR)
  image_charging_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_CHARGING_ICON);
  image_hourvibe_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_HOURVIBE_ICON);
  image_dnd_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_DONOTDISTURB_ICON);
  s_last_charging_icon = NULL;
  s_last_charging_hidden = -1;
#else
  load_icons();
#endif

  dnd_period_check();
  hourvibe_period_check();
  s_last_quiet_time = system_quiet_time_active();
  set_status_charging_icon();

  battery_layer = layer_create(stat_bounds);
  layer_set_update_proc(battery_layer, battery_layer_update_callback);
  layer_add_child(statusbar, battery_layer);

  datetime_layer = layer_create(slot_top_bounds);
  layer_add_child(slot_top, datetime_layer);

  calendar_layer = layer_create(slot_bot_bounds);
  layer_set_update_proc(calendar_layer, calendar_layer_update_callback);
  layer_add_child(slot_bot, calendar_layer);
  layer_set_hidden(calendar_layer, true);

  splash_layer = layer_create(slot_bot_bounds);
  layer_set_update_proc(splash_layer, splash_layer_update_callback);
  layer_add_child(slot_bot, splash_layer);

  s_bottom_active_layer = NULL;
  toggle_slot_bottom((void*)splash_layer);
  bottom_toggle = app_timer_register(2000, &toggle_slot_bottom, (void*)calendar_layer);

  date_layer = text_layer_create( GRect(REL_CLOCK_DATE_LEFT, REL_CLOCK_DATE_TOP, device_width - 4, SY(REL_CLOCK_DATE_HEIGHT)) );
  set_layer_attr_sfont(date_layer, device_height > 168 ? FONT_KEY_GOTHIC_28 : FONT_KEY_GOTHIC_24, GTextAlignmentCenter);
  position_date_layer();
  update_date_text();
  layer_add_child(datetime_layer, text_layer_get_layer(date_layer));

  weather_layer = layer_create(slot_top_bounds);
  layer_set_update_proc(weather_layer, weather_layer_update_callback);
  layer_add_child(datetime_layer, weather_layer);

  time_layer = text_layer_create( GRect(REL_CLOCK_TIME_LEFT, SY(REL_CLOCK_TIME_TOP), device_width - 2, SY(REL_CLOCK_TIME_HEIGHT)) );

#if defined(PBL_PLATFORM_EMERY)
  set_layer_attr(time_layer, GTextAlignmentCenter);
  text_layer_set_font(time_layer, s_time_font ? s_time_font : fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD));
#else
  set_layer_attr_sfont(time_layer, FONT_KEY_BITHAM_42_BOLD, GTextAlignmentCenter);
#endif

  toggle_weather();
  position_time_layer();
  update_time_text();
  layer_add_child(datetime_layer, text_layer_get_layer(time_layer));

  week_layer = text_layer_create( GRect(4, SY(REL_CLOCK_SUBTEXT_TOP), device_width - 4, SY(18)) );
  set_layer_attr(week_layer, GTextAlignmentLeft);
  layer_add_child(datetime_layer, text_layer_get_layer(week_layer));
  if ( settings.show_week == 0 ) {
    layer_set_hidden(text_layer_get_layer(week_layer), true);
  }

  day_layer = text_layer_create( GRect(4, SY(REL_CLOCK_SUBTEXT_TOP), device_width - 4, SY(18)) );
  set_layer_attr(day_layer, GTextAlignmentCenter);
  position_day_layer();
  layer_add_child(datetime_layer, text_layer_get_layer(day_layer));
  if ( settings.show_day == 0 ) {
    layer_set_hidden(text_layer_get_layer(day_layer), true);
  }

  ampm_layer = text_layer_create( GRect(0, SY(REL_CLOCK_SUBTEXT_TOP), device_width, SY(18)) );
  set_layer_attr(ampm_layer, GTextAlignmentRight);
  layer_add_child(datetime_layer, text_layer_get_layer(ampm_layer));
  if ( settings.show_am_pm == 0 ) {
    layer_set_hidden(text_layer_get_layer(ampm_layer), true);
  }

  set_subtext_fonts();
  update_datetime_subtext();

  text_connection_layer = text_layer_create( GRect(20+STAT_BT_ICON_LEFT, 0, stat_batt_left - (20 + STAT_BT_ICON_LEFT), SY(22)) );
  set_layer_attr_sfont(text_connection_layer, device_height > 168 ? FONT_KEY_GOTHIC_24 : FONT_KEY_GOTHIC_18, GTextAlignmentLeft);
  update_connection();
  position_connection_layer();

  layer_add_child(statusbar, text_layer_get_layer(text_connection_layer));

  text_phone_battery_layer = text_layer_create( GRect(4, s_batt_top - 3, 64, s_batt_height + 4) );
  set_layer_attr_sfont(text_phone_battery_layer, FONT_KEY_GOTHIC_18_BOLD, GTextAlignmentLeft);

  bool phone_batt_loaded = false;
  if (persist_exists(PK_PHONE_BATT)) {
    int32_t saved_pb = persist_read_int(PK_PHONE_BATT);
    if (saved_pb >= 0 && saved_pb <= 100) {
      cached_phone_battery = (int8_t)saved_pb;
      static char pb_text[10];
      snprintf(pb_text, sizeof(pb_text), "P: %d%%", cached_phone_battery);
      text_layer_set_text(text_phone_battery_layer, pb_text);
      phone_batt_loaded = true;
    }
  }
  if (!phone_batt_loaded) {
    cached_phone_battery = -1;
    text_layer_set_text(text_phone_battery_layer, "P: --%");
  }

  layer_add_child(statusbar, text_layer_get_layer(text_phone_battery_layer));

  toggle_phone_battery_display();

  set_language_fonts();

  statusbar_visible();
  toggle_statusbar();

  theme_apply();
  s_window_loaded = true;
}

static void window_unload(Window *win) {
  (void)win;
  s_window_loaded = false;

  if (bottom_toggle != NULL) {
    app_timer_cancel(bottom_toggle);
    bottom_toggle = NULL;
  }
  s_bottom_active_layer = NULL;

  text_layer_destroy(text_phone_battery_layer);
  text_layer_destroy(text_connection_layer);
  text_layer_destroy(ampm_layer);
  text_layer_destroy(day_layer);
  text_layer_destroy(week_layer);
  text_layer_destroy(time_layer);
  text_layer_destroy(date_layer);

  layer_destroy(weather_layer);
  layer_destroy(splash_layer);
  layer_destroy(calendar_layer);
  layer_destroy(datetime_layer);
  layer_destroy(battery_layer);

  bitmap_layer_destroy(bmp_charging_layer);
  bitmap_layer_destroy(bmp_connection_layer);
  bmp_charging_layer = NULL;
  bmp_connection_layer = NULL;

  gbitmap_destroy(image_connection_icon);
  gbitmap_destroy(image_noconnection_icon);
  gbitmap_destroy(image_charging_icon);
  gbitmap_destroy(image_hourvibe_icon);
  gbitmap_destroy(image_dnd_icon);
  image_connection_icon = NULL;
  image_noconnection_icon = NULL;
  image_charging_icon = NULL;
  image_hourvibe_icon = NULL;
  image_dnd_icon = NULL;

  layer_destroy(slot_bot);
  layer_destroy(slot_top);
  layer_destroy(statusbar);
  layer_destroy(slot_status);

  // Destroy every layer that references custom fonts before unloading them.
  fonts_unload_custom_font(climacons);
#if defined(PBL_PLATFORM_EMERY)
  if (s_time_font) {
    fonts_unload_custom_font(s_time_font);
    s_time_font = NULL;
  }
#endif
}

static void deinit(void) {
  if (weather_request != NULL) { app_timer_cancel(weather_request); weather_request = NULL; }
  if (timezone_request != NULL) { app_timer_cancel(timezone_request); timezone_request = NULL; }
  if (bottom_toggle != NULL) { app_timer_cancel(bottom_toggle); bottom_toggle = NULL; }

  if (cached_phone_battery >= 0 &&
      (!persist_exists(PK_PHONE_BATT) || persist_read_int(PK_PHONE_BATT) != cached_phone_battery)) {
    persist_write_int(PK_PHONE_BATT, cached_phone_battery);
  }

#if defined(HAS_COMPLICATION)
  if (cached_bpm > 0 && hrm_present() &&
      (!persist_exists(PK_CACHED_BPM) || persist_read_int(PK_CACHED_BPM) != cached_bpm)) {
    persist_write_int(PK_CACHED_BPM, cached_bpm);
  }
#endif

  if (weather_dirty && weather.current != 999) {
    if (!persist_exists(PK_WEATHER_TEMP) || persist_read_int(PK_WEATHER_TEMP) != weather.current) {
      persist_write_int(PK_WEATHER_TEMP, weather.current);
    }
    char saved_cond[sizeof(weather.condition)] = "";
    if (!persist_exists(PK_WEATHER_COND) ||
        persist_read_string(PK_WEATHER_COND, saved_cond, sizeof(saved_cond)) <= 0 ||
        strcmp(saved_cond, weather.condition) != 0) {
      persist_write_string(PK_WEATHER_COND, weather.condition);
    }
    if (weather_timestamp > 0 && weather_timestamp != s_persisted_weather_timestamp) {
      persist_write_int(PK_WEATHER_TIMESTAMP, (int32_t)weather_timestamp);
      s_persisted_weather_timestamp = weather_timestamp;
    }
    weather_dirty = false;
  }

  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_destroy(window);
}

void handle_vibe_suppression(void) {
  vibe_suppression = (dnd_period_active || battery_plugged || system_quiet_time_active());
}

static void handle_minute_tick(struct tm *tick_time, TimeUnits units_changed)
{
  *currentTime = *tick_time;
  update_time_text();

  bool quiet_now = system_quiet_time_active();
  if (currentTime->tm_min % 10 == 0 || quiet_now != s_last_quiet_time) {
    s_last_quiet_time = quiet_now;
    dnd_period_check();
    hourvibe_period_check();
    set_status_charging_icon();
    handle_vibe_suppression();
  }

  if (weather.current != 999 && weather_timestamp > 0) {
    time_t now = time(NULL);
    if (now < weather_timestamp || (now - weather_timestamp) > WEATHER_STALE_SECONDS) {
      weather.current = 999;
      weather.condition[0] = 'h';
      weather.condition[1] = '\0';
      if (complication_visible() && active_display_metric == MODE_WEATHER) {
        layer_mark_dirty(weather_layer);
      }
    }
  }
  bool weather_rotated_in = false;

#if defined(HAS_COMPLICATION)
  // Rotate first at the top of the hour so the newly selected metric is
  // refreshed immediately instead of briefly showing an hour-old cache.
  bool complication_changed = false;
  if ((units_changed & HOUR_UNIT) && complication_mode == MODE_ROTATE) {
    active_display_metric = next_rotated_metric(active_display_metric);
    complication_changed = true;
    weather_rotated_in = weather_visible();
    if (!weather_rotated_in) { cancel_weather_request(); }
  }

  bool health_changed = false;
  if (active_display_metric != MODE_WEATHER && active_display_metric != MODE_NONE) {
    bool should_poll_health = complication_changed ||
      (active_display_metric == MODE_HEART) ||
      (active_display_metric == MODE_STEPS && (currentTime->tm_min % 5) == 0) ||
      (active_display_metric == MODE_SLEEP && (currentTime->tm_min % 15) == 0);
    if (should_poll_health) {
      health_changed = update_health_cache();
    }
  }

  // Weather redraws when fresh weather arrives. Health redraws only when its
  // value changes, while rotation always redraws because the visible metric did.
  if (complication_changed || health_changed) {
    layer_mark_dirty(weather_layer);
  }
#endif

  // Rotate before deciding whether to use the radio. An entering weather
  // slot refreshes stale/missing data even after a clock adjustment.
  if (bluetooth_connected && weather_visible()) {
    if (weather_rotated_in && !weather_is_fresh()) {
      schedule_weather_request(1000);
    } else if ((currentTime->tm_min + 60) % adv_settings.weather_update == 0) {
      time_t now = time(NULL);
      time_t min_age = (time_t)(adv_settings.weather_update * 60 - 30);
      if (weather.current == 999 || weather_timestamp <= 0 ||
          now < weather_timestamp || (now - weather_timestamp) >= min_age) {
        schedule_weather_request(1000);
      }
    } else if (weather.current == 999 && weather.requests < 5 &&
               (currentTime->tm_min % 5) == 0) {
      // Keep the existing five-minute retry cadence and phone backoff.
      schedule_weather_request(1000);
    }
  }

  bool subtext_updated = false;
  if (units_changed & HOUR_UNIT) {
    if (timezone_displayed() && timezone_request == NULL) {
      request_timezone(NULL);
    }
    update_datetime_subtext();
    subtext_updated = true;
    if (settings.vibe_hour && vibe_period_active) {
      generate_vibe(settings.vibe_hour);
    }
  }

  if (units_changed & DAY_UNIT) {
    update_date_text();
    if (!subtext_updated) {
      update_datetime_subtext();
    }
    layer_mark_dirty(calendar_layer);
  }
}

static void handle_second_tick(struct tm *tick_time, TimeUnits units_changed)
{
  *currentTime = *tick_time;
  if (settings.show_week == 6) {
    update_seconds_text(week_layer);
  }
  if (settings.show_am_pm == 6) {
    update_seconds_text(ampm_layer);
  }
  if (units_changed & MINUTE_UNIT) {
    handle_minute_tick(tick_time, units_changed);
  }
}

static int need_second_tick_handler(void) {
  if ((settings.show_week == 6) || (settings.show_am_pm == 6)) { return 1; }
  return 0;
}

static void switch_tick_handler(void) {
  tick_timer_service_unsubscribe();
  seconds_shown = need_second_tick_handler();
  if (seconds_shown) {
    tick_timer_service_subscribe(SECOND_UNIT, &handle_second_tick);
  } else {
    tick_timer_service_subscribe(MINUTE_UNIT, &handle_minute_tick);
  }
}

void my_out_sent_handler(DictionaryIterator *sent, void *context) {
  (void)sent;
  (void)context;
}

void my_out_fail_handler(DictionaryIterator *failed, AppMessageResult reason, void *context) {
  (void)failed;
  (void)context;
  APP_LOG(APP_LOG_LEVEL_WARNING, "AppMessage outbox failed: %d", (int)reason);
}

void in_js_ready_handler(DictionaryIterator *received, void *context) {
  // The JS ready packet carries timezone offset and phone-battery capability.
  in_timezone_handler(received, context);

  Tuple *track_only = dict_find(received, MESSAGE_KEY_track_battery);
  if (track_only != NULL) {
    uint8_t next_track = (uint8_t)get_int(track_only);
    if (settings.track_battery != next_track) {
      settings.track_battery = next_track;
      toggle_phone_battery_display();
      persist_write_data(PK_SETTINGS, &settings, sizeof(settings));
    }
  }

#if DEBUGLOG == 1
  watch_version_send(NULL);
#endif

  if (weather_visible() && !weather_is_fresh()) {
    schedule_weather_request(3000);
  }
}

void in_weather_handler(DictionaryIterator *received, void *context) {
  (void)context;
  if (!weather_needed()) {
    return;
  }

  Tuple *fmt_key = dict_find(received, MESSAGE_KEY_weather_fmt);
  if (fmt_key != NULL && (fmt_key->type == TUPLE_INT || fmt_key->type == TUPLE_UINT)) {
    if ((uint8_t)get_int(fmt_key) != adv_settings.weather_format) {
      // Drop late in-flight packet whose unit no longer matches active settings.
      return;
    }
  }

  Tuple *temp_key = dict_find(received, MESSAGE_KEY_weather_temp);
  Tuple *cond_key = dict_find(received, MESSAGE_KEY_weather_cond);

  bool valid_temp = false;
  int32_t temp_val = 999;
  if (temp_key != NULL && (temp_key->type == TUPLE_INT || temp_key->type == TUPLE_UINT)) {
    temp_val = get_int(temp_key);
    valid_temp = (temp_val != 999 && temp_val >= -200 && temp_val <= 200);
  }

  bool visual_changed = false;
  if (valid_temp) {
    if (weather.current != (int16_t)temp_val) {
      weather.current = (int16_t)temp_val;
      visual_changed = true;
    }
    if (cond_key != NULL && cond_key->type == TUPLE_CSTRING) {
      char next_cond[sizeof(weather.condition)];
      copy_cstring(next_cond, sizeof(next_cond), cond_key->value->cstring);
      if (strcmp(weather.condition, next_cond) != 0) {
        copy_cstring(weather.condition, sizeof(weather.condition), next_cond);
        visual_changed = true;
      }
    }
    weather.requests = 0;
    time_t now = time(NULL);
    weather_timestamp = now;
    if (visual_changed || s_persisted_weather_timestamp <= 0 ||
        (now - s_persisted_weather_timestamp) >= (time_t)(adv_settings.weather_update * 60)) {
      weather_dirty = true;
    }
  }

  if (visual_changed && complication_visible() && active_display_metric == MODE_WEATHER) {
    layer_mark_dirty(weather_layer);
  }
}

void in_timezone_handler(DictionaryIterator *received, void *context) {
  (void)context;
  Tuple *tz_offset = dict_find(received, MESSAGE_KEY_timezone_offset);
  if (tz_offset != NULL && (tz_offset->type == TUPLE_INT || tz_offset->type == TUPLE_UINT)) {
    int32_t parsed_offset = get_int(tz_offset);
    if (parsed_offset >= -56 && parsed_offset <= 56 &&
        timezone_offset != (int8_t)parsed_offset) {
      timezone_offset = (int8_t)parsed_offset;
      if (timezone_displayed()) {
        update_datetime_subtext();
      }
    }
  }
}

void in_configuration_handler(DictionaryIterator *received, void *context) {
  (void)context;
  // Fast path for JS ready's battery-capability sync (only sends track_battery).
  if (dict_find(received, MESSAGE_KEY_language) == NULL &&
      dict_find(received, MESSAGE_KEY_style_inv) == NULL) {
    Tuple *track_only = dict_find(received, MESSAGE_KEY_track_battery);
    if (track_only != NULL) {
      uint8_t next_track = (uint8_t)get_int(track_only);
      if (settings.track_battery != next_track) {
        settings.track_battery = next_track;
        toggle_phone_battery_display();
        persist_write_data(PK_SETTINGS, &settings, sizeof(settings));
      }
      return;
    }
  }

#if defined(HAS_COMPLICATION)
  bool complication_mode_updated = false;
  Tuple *comp_mode = dict_find(received, MESSAGE_KEY_complication_mode);
  if (comp_mode != NULL) {
    int32_t requested_mode = get_int(comp_mode);
    if (requested_mode >= MODE_STEPS && requested_mode <= MODE_NONE) {
      uint8_t next_mode = usable_mode((uint8_t)requested_mode);
      if (complication_mode != next_mode) {
        complication_mode = next_mode;
        persist_write_int(PK_COMPLICATION_MODE, complication_mode);
      }
      complication_mode_updated = true;
    }
  }
#endif

#if defined(PBL_PLATFORM_EMERY)
  Tuple *tap_t = dict_find(received, MESSAGE_KEY_tap_to_cycle);
  if (tap_t != NULL) {
    bool next_tap = (get_int(tap_t) != 0);
    if (tap_to_cycle != next_tap) {
      tap_to_cycle = next_tap;
      persist_write_bool(PK_TAP_TO_CYCLE, tap_to_cycle);
    }
  }
#endif

  bool theme_changed = false;

  Tuple *style_inv = dict_find(received, MESSAGE_KEY_style_inv);
  if (style_inv != NULL) {
    uint8_t next_inverted = (uint8_t)(get_int(style_inv) != 0);
    if (settings.inverted != next_inverted) {
      settings.inverted = next_inverted;
      theme_changed = true;
    }
  }

#if defined(PBL_COLOR)
  bool colors_changed = false;

  Tuple *status_colors = dict_find(received, MESSAGE_KEY_status_colors);
  if (status_colors != NULL) {
    uint8_t next_status = (uint8_t)(get_int(status_colors) != 0);
    if (color_cfg.status_colors != next_status) {
      color_cfg.status_colors = next_status;
      colors_changed = true;
    }
  }

  Tuple *colored_icons = dict_find(received, MESSAGE_KEY_colored_icons);
  if (colored_icons != NULL) {
    uint8_t next_icons = (uint8_t)(get_int(colored_icons) != 0);
    if (color_cfg.colored_icons != next_icons) {
      color_cfg.colored_icons = next_icons;
      colors_changed = true;
    }
  }

  Tuple *color_time = dict_find(received, MESSAGE_KEY_color_time);
  if (color_time != NULL) {
    uint8_t next_time = GColorFromHEX(get_int(color_time)).argb;
    if (color_cfg.time_color != next_time) {
      color_cfg.time_color = next_time;
      colors_changed = true;
    }
  }

  Tuple *color_date = dict_find(received, MESSAGE_KEY_color_date);
  if (color_date != NULL) {
    uint8_t next_date = GColorFromHEX(get_int(color_date)).argb;
    if (color_cfg.date_color != next_date) {
      color_cfg.date_color = next_date;
      colors_changed = true;
    }
  }

  Tuple *color_today = dict_find(received, MESSAGE_KEY_color_today);
  if (color_today != NULL) {
    uint8_t next_today = GColorFromHEX(get_int(color_today)).argb;
    if (color_cfg.today_color != next_today) {
      color_cfg.today_color = next_today;
      colors_changed = true;
    }
  }

  Tuple *color_accent = dict_find(received, MESSAGE_KEY_color_accent);
  if (color_accent != NULL) {
    uint8_t next_accent = GColorFromHEX(get_int(color_accent)).argb;
    if (color_cfg.accent_color != next_accent) {
      color_cfg.accent_color = next_accent;
      colors_changed = true;
    }
  }

  if (colors_changed) {
    theme_changed = true;
  }
#endif

  Tuple *style_day_inv = dict_find(received, MESSAGE_KEY_style_day_inv);
  if (style_day_inv != NULL) {
    settings.day_invert = get_int(style_day_inv);
  }

  Tuple *style_grid = dict_find(received, MESSAGE_KEY_style_grid);
  if (style_grid != NULL) {
    settings.grid = get_int(style_grid);
  }

  Tuple *vibe_hour = dict_find(received, MESSAGE_KEY_vibe_hour);
  if (vibe_hour != NULL) {
    settings.vibe_hour = get_int(vibe_hour);
    set_status_charging_icon();
  }

  Tuple *INTL_DOWO = dict_find(received, MESSAGE_KEY_intl_dowo);
  if (INTL_DOWO != NULL) {
    int32_t dowo = get_int(INTL_DOWO);
    if (dowo >= 0 && dowo <= 6) {
      settings.dayOfWeekOffset = (uint8_t)dowo;
    }
  }

  Tuple *FMT_DATE = dict_find(received, MESSAGE_KEY_intl_fmt_date);
  if (FMT_DATE != NULL) {
    settings.date_format = get_int(FMT_DATE);
  }

  Tuple *style_week = dict_find(received, MESSAGE_KEY_style_week);
  if (style_week != NULL) {
    settings.show_week = get_int(style_week);
    if ( settings.show_week ) {
      layer_set_hidden(text_layer_get_layer(week_layer), false);
    } else {
      layer_set_hidden(text_layer_get_layer(week_layer), true);
    }
  }

  Tuple *FMT_WEEK = dict_find(received, MESSAGE_KEY_intl_fmt_week);
  if (FMT_WEEK != NULL) {
    settings.week_format = get_int(FMT_WEEK);
  }

  Tuple *style_day = dict_find(received, MESSAGE_KEY_style_day);
  if (style_day != NULL) {
    settings.show_day = get_int(style_day);
    if ( settings.show_day ) {
      layer_set_hidden(text_layer_get_layer(day_layer), false);
    } else {
      layer_set_hidden(text_layer_get_layer(day_layer), true);
    }
  }

  Tuple *style_am_pm = dict_find(received, MESSAGE_KEY_style_am_pm);
  if (style_am_pm != NULL) {
    settings.show_am_pm = get_int(style_am_pm);
    if ( settings.show_am_pm ) {
      layer_set_hidden(text_layer_get_layer(ampm_layer), false);
    } else {
      layer_set_hidden(text_layer_get_layer(ampm_layer), true);
    }
  }

  if (need_second_tick_handler() != seconds_shown) {
    switch_tick_handler();
  }

  Tuple *VIBE_PAT_D = dict_find(received, MESSAGE_KEY_vibe_pat_disconnect);
  if (VIBE_PAT_D != NULL) {
    settings.vibe_pat_disconnect = get_int(VIBE_PAT_D);
  }
  Tuple *VIBE_PAT_C = dict_find(received, MESSAGE_KEY_vibe_pat_connect);
  if (VIBE_PAT_C != NULL) {
    settings.vibe_pat_connect = get_int(VIBE_PAT_C);
  }

  Tuple *track_battery = dict_find(received, MESSAGE_KEY_track_battery);
  if (track_battery != NULL) {
    settings.track_battery = get_int(track_battery);
    toggle_phone_battery_display();
  }

  Tuple *week_pattern = dict_find(received, MESSAGE_KEY_cal_week_pattern);
  if (week_pattern != NULL) {
    adv_settings.week_pattern = get_int(week_pattern);
  }

  Tuple *appkey;

  appkey = dict_find(received, MESSAGE_KEY_show_stat_bar);
  if (appkey != NULL) { adv_settings.showStatus = get_int(appkey); }

  appkey = dict_find(received, MESSAGE_KEY_show_stat_batt);
  if (appkey != NULL) { adv_settings.showStatusBat = get_int(appkey); }

  appkey = dict_find(received, MESSAGE_KEY_dnd_start);
  if (appkey != NULL) { adv_settings.DND_start = get_int(appkey); }

  appkey = dict_find(received, MESSAGE_KEY_dnd_stop);
  if (appkey != NULL) { adv_settings.DND_stop = get_int(appkey); }

  appkey = dict_find(received, MESSAGE_KEY_vibe_start);
  if (appkey != NULL) { adv_settings.vibe_hour_start = get_int(appkey); }

  appkey = dict_find(received, MESSAGE_KEY_vibe_stop);
  if (appkey != NULL) { adv_settings.vibe_hour_stop = get_int(appkey); }

  bool weather_fmt_changed = false;
  appkey = dict_find(received, MESSAGE_KEY_weather_fmt);
  if (appkey != NULL) {
    uint8_t next_weather_fmt = (uint8_t)get_int(appkey);
    if (adv_settings.weather_format != next_weather_fmt) {
      adv_settings.weather_format = next_weather_fmt;
      weather_fmt_changed = true;
    }
  }

  appkey = dict_find(received, MESSAGE_KEY_weather_update);
  if (appkey != NULL) {
    int32_t requested_weather_update = get_int(appkey);
    if (valid_weather_interval(requested_weather_update)) {
      adv_settings.weather_update = (uint8_t)requested_weather_update;
    }
  }

  bool weather_layer_dirtied = false;
#if defined(HAS_COMPLICATION)
  // Resolve active_display_metric AFTER adv_settings.weather_update is
  // updated so combined saves (e.g. MODE_NONE + Off -> MODE_ROTATE + 30m)
  // pick the right initial metric immediately.
  if (complication_mode_updated) {
    if (complication_mode == MODE_ROTATE) {
      if (active_display_metric >= 4 ||
          (active_display_metric == MODE_WEATHER && adv_settings.weather_update == 0)) {
        active_display_metric = adv_settings.weather_update ? MODE_WEATHER : MODE_STEPS;
      }
    } else {
      active_display_metric = complication_mode;
    }

    if (active_display_metric != MODE_WEATHER && active_display_metric != MODE_NONE) {
      update_health_cache();
    }

    layer_mark_dirty(weather_layer);
    weather_layer_dirtied = true;
  } else if (complication_mode == MODE_ROTATE &&
             adv_settings.weather_update == 0 &&
             active_display_metric == MODE_WEATHER) {
    active_display_metric = MODE_STEPS;
    update_health_cache();
    layer_mark_dirty(weather_layer);
    weather_layer_dirtied = true;
  }
#endif

  if (weather_fmt_changed) {
    // Clear wrong-unit weather from both RAM and Flash so a quick reload
    // cannot display a Fahrenheit value as Celsius (or vice versa).
    weather.current = 999;
    weather.condition[0] = 'h';
    weather.condition[1] = '\0';
    weather_timestamp = 0;
    weather.requests = 0;
    s_persisted_weather_timestamp = 0;
    weather_dirty = false;
    persist_delete(PK_WEATHER_TEMP);
    persist_delete(PK_WEATHER_COND);
    persist_delete(PK_WEATHER_TIMESTAMP);
    if (!weather_layer_dirtied && complication_visible() && active_display_metric == MODE_WEATHER) {
      layer_mark_dirty(weather_layer);
    }
  }

  // The watch owns weather scheduling, including after Clay saves. Resolve
  // the selected metric and unit invalidation before deciding to fetch.
  if (!weather_visible()) {
    cancel_weather_request();
  } else if (bluetooth_connected && !weather_is_fresh()) {
    schedule_weather_request(1500);
  }

  statusbar_visible();
  toggle_weather();
  toggle_statusbar();
  position_time_layer();

  Tuple *translation;

  Tuple *chosen_language = dict_find(received, MESSAGE_KEY_language);
  if (chosen_language != NULL && chosen_language->type == TUPLE_CSTRING) {
    if (strcmp(chosen_language->value->cstring, "RU") == 0) {
      copy_cstring(lang_gen.language, sizeof(lang_gen.language), "EN");
    } else {
      copy_cstring(lang_gen.language, sizeof(lang_gen.language), chosen_language->value->cstring);
    }
    set_language_fonts();
  }

  const uint32_t key_abbr_days[7] = { MESSAGE_KEY_trans_abbr_sunday, MESSAGE_KEY_trans_abbr_monday, MESSAGE_KEY_trans_abbr_tuesday, MESSAGE_KEY_trans_abbr_wedsday, MESSAGE_KEY_trans_abbr_thursday, MESSAGE_KEY_trans_abbr_friday, MESSAGE_KEY_trans_abbr_saturday };
  for (int i = 0; i < 7; i++ ) {
    translation = dict_find(received, key_abbr_days[i]);
    if (translation != NULL && translation->type == TUPLE_CSTRING) {
      copy_cstring(lang_gen.abbrDaysOfWeek[i], sizeof(lang_gen.abbrDaysOfWeek[i]), translation->value->cstring);
    }
  }

  const uint32_t key_days[7] = { MESSAGE_KEY_trans_sunday, MESSAGE_KEY_trans_monday, MESSAGE_KEY_trans_tuesday, MESSAGE_KEY_trans_wedsday, MESSAGE_KEY_trans_thursday, MESSAGE_KEY_trans_friday, MESSAGE_KEY_trans_saturday };
  for (int i = 0; i < 7; i++ ) {
    translation = dict_find(received, key_days[i]);
    if (translation != NULL && translation->type == TUPLE_CSTRING) {
      copy_cstring(lang_days.DaysOfWeek[i], sizeof(lang_days.DaysOfWeek[i]), translation->value->cstring);
    }
  }

  const uint32_t key_months[12] = { MESSAGE_KEY_trans_january, MESSAGE_KEY_trans_february, MESSAGE_KEY_trans_march, MESSAGE_KEY_trans_april, MESSAGE_KEY_trans_may, MESSAGE_KEY_trans_june, MESSAGE_KEY_trans_july, MESSAGE_KEY_trans_august, MESSAGE_KEY_trans_september, MESSAGE_KEY_trans_october, MESSAGE_KEY_trans_november, MESSAGE_KEY_trans_december };
  for (int i = 0; i < 12; i++ ) {
    translation = dict_find(received, key_months[i]);
    if (translation != NULL && translation->type == TUPLE_CSTRING) {
      copy_cstring(lang_months.monthsNames[i], sizeof(lang_months.monthsNames[i]), translation->value->cstring);
    }
  }

  const uint32_t key_statuses[2] = { MESSAGE_KEY_trans_connected, MESSAGE_KEY_trans_disconnected };
  for (int i = 0; i < 2; i++ ) {
    translation = dict_find(received, key_statuses[i]);
    if (translation != NULL && translation->type == TUPLE_CSTRING) {
      copy_cstring(lang_gen.statuses[i], sizeof(lang_gen.statuses[i]), translation->value->cstring);
    }
  }

  if (theme_changed) {
    theme_resolve();
#if defined(PBL_COLOR)
    load_icons();
#endif
    set_connection_icon();
    set_status_charging_icon();
    theme_apply();
  }

  vibe_suppression = true;
  update_connection();
  handle_vibe_suppression();

  persist_write_data(PK_SETTINGS, &settings, sizeof(settings) );
  persist_write_data(PK_LANG_GEN, &lang_gen, sizeof(lang_gen) );
  persist_write_data(PK_LANG_MONTHS, &lang_months, sizeof(lang_months) );
  persist_write_data(PK_LANG_DAYS, &lang_days, sizeof(lang_days) );
  persist_write_data(PK_ADV_SETTINGS, &adv_settings, sizeof(adv_settings) );
#if defined(PBL_COLOR)
  if (colors_changed) {
    persist_write_data(PK_COLORS, &color_cfg, sizeof(color_cfg) );
  }
#endif

  set_subtext_fonts();
  update_datetime_layers();
  layer_mark_dirty(calendar_layer);
}

void my_in_rcv_handler(DictionaryIterator *received, void *context) {
  if (!s_window_loaded) {
    return;
  }

  Tuple *phone_batt = dict_find(received, MESSAGE_KEY_PhoneBattery);
  if (phone_batt) {
    int pb_val = (int)get_int(phone_batt);
    if (pb_val >= 0 && pb_val <= 100 && pb_val != cached_phone_battery) {
      cached_phone_battery = (int8_t)pb_val;
      static char pb_text[10];
      snprintf(pb_text, sizeof(pb_text), "P: %d%%", pb_val);
      text_layer_set_text(text_phone_battery_layer, pb_text);
      update_phone_battery_color();
    }
    if (dict_find(received, MESSAGE_KEY_message_type) == NULL) {
      return;
    }
  }

  Tuple *message_type = dict_find(received, MESSAGE_KEY_message_type);
  if (message_type != NULL) {
    switch ( get_int(message_type) ) {
      case MSG_VAL_SEND_WATCH_VERSION:
        in_js_ready_handler(received, context);
        return;
      case MSG_VAL_TIMEZONE_OFFSET:
        in_timezone_handler(received, context);
        return;
      case MSG_VAL_REQUEST_WEATHER:
        in_weather_handler(received, context);
        return;
      case 99:
        in_configuration_handler(received, context);
        return;
      default:
        // Ignore unknown message types instead of falling into config writes.
        return;
    }
  }

  in_configuration_handler(received, context);
}

void my_in_drp_handler(AppMessageResult reason, void *context) {
  (void)context;
  APP_LOG(APP_LOG_LEVEL_WARNING, "AppMessage inbox dropped: %d", (int)reason);
}

static void app_message_init(void) {
  app_message_register_inbox_received(my_in_rcv_handler);
  app_message_register_inbox_dropped(my_in_drp_handler);
  app_message_register_outbox_sent(my_out_sent_handler);
  app_message_register_outbox_failed(my_out_fail_handler);
#if defined(PBL_PLATFORM_APLITE)
  AppMessageResult result = app_message_open(896, 128);
#else
  AppMessageResult result = app_message_open(1280, 128);
#endif
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "app_message_open failed: %d", (int)result);
  }
}

static void init(void) {

  struct tm *now_tm = get_time();
  if (now_tm != NULL) {
    s_current_time = *now_tm;
  }

  app_message_init();

  if (persist_exists(PK_SETTINGS)) {
    bool settings_migrated = false;
    persist_read_data(PK_SETTINGS, &settings, sizeof(settings) );
    if (settings.version == 11) {
      if (settings.date_format > 234) { settings.date_format = settings.date_format + 1; }
      settings.version = 12;
      settings_migrated = true;
    }
    if (settings.version == 12) {
      uint8_t rescued_track_battery = (uint8_t)settings.strftime_format[4];
      copy_cstring(settings.strftime_format, sizeof(settings.strftime_format), "%Y-%m-%d");
      settings.track_battery = rescued_track_battery;
      settings.version = 13;
      settings_migrated = true;
    }
    if (settings_migrated) {
      persist_write_data(PK_SETTINGS, &settings, sizeof(settings));
    }
    load_saved_language();
    if (persist_exists(PK_ADV_SETTINGS)) {
      persist_read_data(PK_ADV_SETTINGS, &adv_settings, sizeof(adv_settings) );
    }
  }

  // Ensure NUL-termination on persisted string fields in case Flash was truncated.
  settings.strftime_format[sizeof(settings.strftime_format) - 1] = '\0';
  lang_gen.language[sizeof(lang_gen.language) - 1] = '\0';
  for (int i = 0; i < 2; i++) {
    lang_gen.statuses[i][sizeof(lang_gen.statuses[i]) - 1] = '\0';
    lang_gen.abbrTime[i][sizeof(lang_gen.abbrTime[i]) - 1] = '\0';
  }
  for (int i = 0; i < 7; i++) {
    lang_gen.abbrDaysOfWeek[i][sizeof(lang_gen.abbrDaysOfWeek[i]) - 1] = '\0';
    lang_days.DaysOfWeek[i][sizeof(lang_days.DaysOfWeek[i]) - 1] = '\0';
  }
  for (int i = 0; i < 12; i++) {
    lang_gen.abbrMonthsNames[i][sizeof(lang_gen.abbrMonthsNames[i]) - 1] = '\0';
    lang_months.monthsNames[i][sizeof(lang_months.monthsNames[i]) - 1] = '\0';
  }

#if defined(PBL_COLOR)
  // Ignore anything stored under this key that is not a persist_colors (data
  // left by a development build); the defaults are the original look.
  if (persist_exists(PK_COLORS) && persist_get_size(PK_COLORS) == (int)sizeof(color_cfg)) {
    persist_read_data(PK_COLORS, &color_cfg, sizeof(color_cfg) );
  }
#endif
  theme_resolve();


  // Guard against corrupt persisted start-of-week offsets (valid range 0..6).
  if (settings.dayOfWeekOffset > 6) {
    settings.dayOfWeekOffset = 0;
  }

  // Reject legacy/corrupt weather intervals that cannot be represented by
  // the minute-of-hour scheduler used below.
  if (!valid_weather_interval(adv_settings.weather_update)) {
    adv_settings.weather_update = 30;
  }

  // Load newly added persistence items
#if defined(PBL_PLATFORM_EMERY)
  if (persist_exists(PK_TAP_TO_CYCLE)) {
    tap_to_cycle = persist_read_bool(PK_TAP_TO_CYCLE);
  }
#endif
  if (persist_exists(PK_WEATHER_TEMP)) {
    weather.current = persist_read_int(PK_WEATHER_TEMP);
  }
  if (persist_exists(PK_WEATHER_COND)) {
    persist_read_string(PK_WEATHER_COND, weather.condition, sizeof(weather.condition));
  }
  if (persist_exists(PK_WEATHER_TIMESTAMP)) {
    weather_timestamp = (time_t)persist_read_int(PK_WEATHER_TIMESTAMP);
    s_persisted_weather_timestamp = weather_timestamp;
  }

  if (weather.current != 999) {
    time_t now = time(NULL);
    if (weather_timestamp <= 0 || now < weather_timestamp ||
        (now - weather_timestamp) > WEATHER_STALE_SECONDS) {
      weather.current = 999;
      weather.condition[0] = 'h';
      weather.condition[1] = '\0';
    }
  }

#if defined(HAS_COMPLICATION)
  complication_mode = MODE_WEATHER;
  if (persist_exists(PK_COMPLICATION_MODE)) {
    int32_t saved_mode = persist_read_int(PK_COMPLICATION_MODE);
    if (saved_mode >= MODE_STEPS && saved_mode <= MODE_NONE) {
      complication_mode = usable_mode((uint8_t)saved_mode);
    }
  }

  if (complication_mode == MODE_ROTATE) {
    active_display_metric = adv_settings.weather_update ? MODE_WEATHER : MODE_STEPS;
  } else {
    active_display_metric = complication_mode;
  }

  if (persist_exists(PK_CACHED_BPM)) {
    cached_bpm = persist_read_int(PK_CACHED_BPM);
  }

  if (active_display_metric != MODE_WEATHER && active_display_metric != MODE_NONE) {
    update_health_cache();
  }
#endif


  if (weather_visible() && !weather_is_fresh()) {
    schedule_weather_request(1250);
  }

  window = window_create();
  window_set_window_handlers(window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload
  });

  window_stack_push(window, false);

  switch_tick_handler();
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = handle_bluetooth
  });
  handle_bluetooth(connection_service_peek_pebble_app_connection());
  battery_state_service_subscribe(&handle_battery);
  handle_battery(battery_state_service_peek());
#if defined(PBL_PLATFORM_APLITE) && DEBUGLOG
  APP_LOG(APP_LOG_LEVEL_INFO, "APL END free %u", (unsigned int)heap_bytes_free());
#endif
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
