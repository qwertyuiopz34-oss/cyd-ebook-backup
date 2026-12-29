// CYD TXT e-book reader v3  —  选择界面 + 设置 + WiFi/NTP + 阅读 + 亮度
#include <lvgl.h>
#include <TFT_eSPI.h>
#include <TFT_Touch.h>
#include <SD.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include "sd_diskio.h"
#include "ff.h"
#include "esp_vfs_fat.h"
#include <time.h>
#include "esp_system.h"
#include <algorithm>
#define TJPGD_LOAD_SD_LIBRARY
#include <TJpg_Decoder.h>
#include <vector>
#include "splash.h"
#include "novel.h"
#include "esp_adc_cal.h"
#define BATT_ADC_PIN 35

static const uint16_t screenWidth  = 240;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 16];

TFT_eSPI tft = TFT_eSPI(screenWidth, screenHeight);

#define DOUT 39
#define DIN  32
#define DCS  33
#define DCLK 25
TFT_Touch touch = TFT_Touch(DCS, DCLK, DIN, DOUT);

LV_FONT_DECLARE(font_multi16);
LV_FONT_DECLARE(font_ui22);

static lv_obj_t *scr_home = NULL;
static lv_obj_t *scr_list = NULL;
static lv_obj_t *scr_reader = NULL;
static lv_obj_t *scr_settings = NULL;
static lv_obj_t *scr_placeholder = NULL;
static lv_obj_t *scr_wifi = NULL;
static lv_obj_t *scr_pass = NULL;

static lv_obj_t *lbl_text = NULL;
static lv_obj_t *lbl_chapter = NULL;
static lv_obj_t *lbl_pageind = NULL;
static lv_obj_t *scr_booklist = NULL;

struct Comic { String name; String path; int pages; };
static std::vector<Comic> g_comics;
static std::vector<String> g_comicPages;
static int g_comicIdx = -1;
static int g_comicPage = 0;
static bool g_comicMode = false;
static bool g_comicTouched = false;
static lv_obj_t *scr_comiclist = NULL;
static lv_obj_t *lbl_status = NULL;
static lv_obj_t *slider_bright = NULL;
static lv_obj_t *slider_set = NULL;
static lv_obj_t *slider_reader = NULL;
static lv_obj_t *slider_comic = NULL;
static lv_obj_t *lbl_pct = NULL;
static lv_obj_t *lbl_pct_set = NULL;
static lv_obj_t *sw_auto = NULL;
static lv_obj_t *lbl_placeholder_msg = NULL;
static lv_obj_t *wifi_list_box = NULL;
static lv_obj_t *wifi_status_lbl = NULL;
static lv_obj_t *ta_pass = NULL;
static lv_obj_t *kb_pass = NULL;

static lv_obj_t *scr_fmt = NULL;
static lv_obj_t *lbl_fmt_msg = NULL;
static lv_obj_t *lbl_batt[24];
static lv_obj_t *lbl_battpct[24];
static int n_batt = 0;
static int g_battMv = 0;
static bool g_usbPow = false;
static esp_adc_cal_characteristics_t g_adcChars;
static unsigned long g_lastBatt = 0;

static lv_obj_t *lbl_clock[24];
static int n_clock = 0;

static bool g_autoBright = true;
static int g_manualLevel = 160;
static int g_ldrSmooth = -1;
static int g_sleepSec = 30;
static bool g_sleeping = false;
static lv_obj_t *scr_sleepsel = NULL;
static int g_sleepStage = 0;
static bool g_ignoreTouch = false;
static unsigned long g_lastAct = 0;
static unsigned long g_lastTap = 0;
static bool g_wakeTouch = false;
static int g_curBright = 160;
static lv_obj_t *lbl_sleep = NULL;
static bool g_sliderLock = false;

static Preferences g_prefs;
static String g_savedSSID;
static String g_savedPWD;
static bool g_ntpStarted = false;
static bool g_wifiOff = false;
static unsigned long g_ntpOkAt = 0;
static unsigned long g_lastWifiTry = 0;

static String g_wifiSSID;
static String g_wifiSSIDs[12];
static int g_wifiCount = 0;

static void bright_apply(int v){ if(v<0)v=0; if(v>255)v=255; g_curBright = v; ledcWrite(0, v); }

static std::vector<String> g_pages;
static int g_page = 0;
static String g_title;
static String g_bookPath;
static const int MAXU = 27;
static const int MAXL = 8;

static String g_paths[20];
static int g_pathCount = 0;
static bool g_sampleOnly = false;
static bool g_sdOk = false;
static lv_obj_t *sd_warnbox = NULL;
static int g_sdFail = 0;
static unsigned long g_lastSdTry = 0;

static void build_home();
static void build_settings();
static void build_wifi();
static void show_wifi();
static void show_pass_screen(const String &ssid);
static void do_wifi_connect(const char *pwd);
static void build_fmt();
static void open_book(int idx);
static void build_booklist();
static void build_chapter_screen();
static void build_sleepsel();
static void build_comiclist();
static void scanComics();
static bool build_draw_screen();
static void home_draw_cb(lv_event_t *e);
static bool inDrawScreen();
static bool inBreakoutScreen();
static void home_snake_cb(lv_event_t *e);
static void home_games_cb(lv_event_t *e);
static void home_gomoku_cb(lv_event_t *e);
static void home_mines_cb(lv_event_t *e);
static void home_2048_cb(lv_event_t *e);
static void home_tetris_cb(lv_event_t *e);
static void home_breakout_cb(lv_event_t *e);
static void home_sokoban_cb(lv_event_t *e);
static void home_ttt_cb(lv_event_t *e);
static void home_mm_cb(lv_event_t *e);
static void home_kl_cb(lv_event_t *e);
static lv_obj_t *scr_games = NULL;

static const char* SAMPLE_TEXT =
  "《测试样本》\n"
  "你好，这是一段内置的测试文本。\n"
  "TXT 电子书阅读器 v1 —— 中文字体：simsun 16。\n"
  "第 1 页。\n"
  "\n"
  "这是一本很小的书，用来测试分页、翻页和字体显示。\n"
  "如果你看到这段文字，说明中文渲染成功了。\n"
  "轻触屏幕右半边翻到下一页，左半边回上一页；轻触顶部回到书单。\n"
  "\n"
  "第二段：今天天气不错，适合读书。\n"
  "第三段：ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789\n"
  "第四段：あいうえお かきくけこ さしすせそ\n"
  "第五段：한글 테스트 입니다\n"
  "第六段：Тест на русском\n"
  "\n"
  "—— 结束 ——";

/* ---------- LVGL display flush ---------- */
void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p)
{
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t *)&color_p->full, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(disp);
}

/* ---------- touch ---------- */
static unsigned long g_vibUntil = 0;
static unsigned long g_vibLastMs = 0;
static void vib_trigger(int ms) {
  if (g_sleeping) return;
  if (inDrawScreen()) return;
  if (inBreakoutScreen()) return;
  if (g_battMv > 0 && g_battMv < 3600) return;
  if (millis() - g_vibLastMs < 300) return;
  g_vibLastMs = millis();
  ledcWrite(1, 40);
  g_vibUntil = millis() + ms;
}

void my_touchpad_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data)
{
  static uint16_t last_x = 0, last_y = 0;
  if (g_ignoreTouch) {
    if (!touch.Pressed()) g_ignoreTouch = false;
    data->state = LV_INDEV_STATE_REL;
    data->point.x = last_x; data->point.y = last_y;
    return;
  }
  static bool vibLastPressed = false;
  bool vibP = touch.Pressed();
  if (vibP && !vibLastPressed) vib_trigger(20);
  vibLastPressed = vibP;
  if (vibP) {
    if (g_sleepStage == 1) { g_sleepStage = 0; ledcWrite(0, g_curBright); Serial.println("screen undim"); }
    g_lastAct = millis();
    uint16_t tx = touch.X();
    uint16_t ty = touch.Y();
    int px = 239 - ty;
    int py = tx;
    if (px < 0) px = 0; if (px > 239) px = 239;
    if (py < 0) py = 0; if (py > 319) py = 319;
    last_x = px; last_y = py;
    data->state = LV_INDEV_STATE_PR;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
  data->point.x = last_x;
  data->point.y = last_y;
}

/* ---------- helpers ---------- */
static void apply_font(lv_obj_t *o) {
  lv_obj_set_style_text_font(o, &font_multi16, 0);
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) apply_font(lv_obj_get_child(o, i));
}

static lv_obj_t *mk_label(lv_obj_t *p, const char *t, const lv_font_t *f, uint32_t color, int x, int y) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, t);
  if (f) lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_obj_set_pos(l, x, y);
  return l;
}

static int battPercent(int mv);

static lv_obj_t *clk_owner[24];
static lv_obj_t *batt_owner[24];

static void purge_status(lv_obj_t *scr) {
  for (int i = 0; i < n_clock; ) {
    if (clk_owner[i] == scr) { for (int k=i;k<n_clock-1;k++){ lbl_clock[k]=lbl_clock[k+1]; clk_owner[k]=clk_owner[k+1]; } n_clock--; }
    else i++;
  }
  for (int i = 0; i < n_batt; ) {
    if (batt_owner[i] == scr) { for (int k=i;k<n_batt-1;k++){ lbl_batt[k]=lbl_batt[k+1]; lbl_battpct[k]=lbl_battpct[k+1]; batt_owner[k]=batt_owner[k+1]; } n_batt--; }
    else i++;
  }
}

static void add_statusbar(lv_obj_t *scr) {
  lv_obj_t *clk = mk_label(scr, "--:--", &font_multi16, 0xFFFFFF, 4, 0);
  { time_t tn = time(nullptr);
    if (tn > 1700000000) { struct tm *tm2 = localtime(&tn); char tb0[8]; snprintf(tb0, sizeof(tb0), "%02d:%02d", tm2->tm_hour, tm2->tm_min); lv_label_set_text(clk, tb0); } }
  if (n_clock < 24) { lbl_clock[n_clock] = clk; clk_owner[n_clock] = scr; n_clock++; }
  mk_label(scr, LV_SYMBOL_WIFI, NULL, 0x5A6B7A, 168, 2);
  lv_obj_t *bat = mk_label(scr, LV_SYMBOL_BATTERY_FULL, NULL, 0x5A6B7A, 186, 2);
  lv_obj_t *bp = mk_label(scr, "--%", NULL, 0x9FB0C0, 206, 3);
  if (n_batt < 24) { lbl_batt[n_batt] = bat; lbl_battpct[n_batt] = bp; batt_owner[n_batt] = scr; n_batt++; }
}

static int battPercent(int mv) {
  static const int vt[] = {4200, 4000, 3900, 3800, 3700, 3600, 3500, 3300};
  static const int pc[] = {100, 80, 65, 50, 30, 15, 5, 0};
  if (mv >= vt[0]) return 100;
  if (mv <= vt[7]) return 0;
  for (int i = 0; i < 7; i++) {
    if (mv >= vt[i + 1]) {
      int d = vt[i] - vt[i + 1];
      int pp = pc[i] - pc[i + 1];
      return pc[i + 1] + (mv - vt[i + 1]) * pp / d;
    }
  }
  return 0;
}

static void updateBattUi(int pct) {
  const char *sym = LV_SYMBOL_BATTERY_FULL;
  if (pct < 10) sym = LV_SYMBOL_BATTERY_EMPTY;
  else if (pct < 30) sym = LV_SYMBOL_BATTERY_1;
  else if (pct < 60) sym = LV_SYMBOL_BATTERY_2;
  else if (pct < 85) sym = LV_SYMBOL_BATTERY_3;
  char b[8]; snprintf(b, sizeof(b), "%d%%", pct);
  if (g_usbPow) sym = LV_SYMBOL_CHARGE;
  for (int i = 0; i < n_batt; i++) {
    lv_label_set_text(lbl_batt[i], sym);
    lv_obj_set_style_text_color(lbl_batt[i], lv_color_hex(0x9FD6A0), 0);
    lv_label_set_text(lbl_battpct[i], b);
  }
}

/* ---------- screen switching ---------- */
static void scr_home_cb(lv_event_t *e) { lv_scr_load(scr_home); }
static void home_novel_cb(lv_event_t *e) {
  if (g_pathCount <= 1) open_book(g_pathCount ? 0 : -1);
  else { build_booklist(); lv_scr_load(scr_booklist); }
}
static void home_settings_cb(lv_event_t *e) { lv_scr_load(scr_settings); }

static void show_placeholder(const char *txt) {
  if (lbl_placeholder_msg) lv_label_set_text(lbl_placeholder_msg, txt);
  lv_scr_load(scr_placeholder);
}
static void home_comic_cb(lv_event_t *e) { scanComics(); build_comiclist(); lv_scr_load(scr_comiclist); }
static void fmt_placeholder_cb(lv_event_t *e) { lv_scr_load(scr_fmt); }

/* ---------- brightness ---------- */
static void sync_brightness_ui(int v100) {
  g_sliderLock = true;
  if (slider_bright) lv_slider_set_value(slider_bright, v100, LV_ANIM_OFF);
  if (slider_set) lv_slider_set_value(slider_set, v100, LV_ANIM_OFF);
  if (slider_reader) lv_slider_set_value(slider_reader, v100, LV_ANIM_OFF);
  if (slider_comic) lv_slider_set_value(slider_comic, v100, LV_ANIM_OFF);
  g_sliderLock = false;
  char b[16]; snprintf(b, sizeof(b), "%d%%", v100);
  if (lbl_pct) lv_label_set_text(lbl_pct, b);
  if (lbl_pct_set) lv_label_set_text(lbl_pct_set, b);
  if (sw_auto) {
    if (g_autoBright) lv_obj_add_state(sw_auto, LV_STATE_CHECKED);
    else lv_obj_clear_state(sw_auto, LV_STATE_CHECKED);
  }
}

static void slider_event_cb(lv_event_t *e) {
  if (g_sliderLock) return;
  lv_obj_t *s = (lv_obj_t *)lv_event_get_target(e);
  int v = (int)lv_slider_get_value(s);
  g_autoBright = false;
  g_manualLevel = v * 255 / 100;
  bright_apply(g_manualLevel);
  sync_brightness_ui(v);
}

static void sw_auto_cb(lv_event_t *e) {
  g_autoBright = lv_obj_has_state(sw_auto, LV_STATE_CHECKED);
  if (!g_autoBright) bright_apply(g_manualLevel); else g_ldrSmooth = -1;
  Serial.print("auto bright = "); Serial.println(g_autoBright ? 1 : 0);
}

static void sleep_label_update() {
  if (!lbl_sleep) return;
  char b[40];
  if (g_sleepSec >= 60) snprintf(b, sizeof(b), "%d分钟", g_sleepSec / 60);
  else snprintf(b, sizeof(b), "%d秒", g_sleepSec);
  lv_label_set_text(lbl_sleep, b);
}

static void sleep_cycle_cb(lv_event_t *e) {
  g_sleepSec = (g_sleepSec == 10) ? 30 : (g_sleepSec == 30 ? 60 : 10);
  sleep_label_update();
  g_prefs.begin("app", false); g_prefs.putInt("sleep", g_sleepSec); g_prefs.end();
  g_lastAct = millis();
  Serial.print("sleep timeout="); Serial.println(g_sleepSec);
}

static void go_sleep() {
  g_sleeping = true; g_sleepStage = 2; g_wakeTouch = false; g_lastTap = 0;
  ledcWrite(0, 0);
  ledcWrite(1, 0); g_vibUntil = 0;
  Serial.println("screen sleep");
}

static unsigned long g_wakeDownAt = 0;
static void wake_check() {
  if (touch.Pressed()) {
    if (!g_wakeTouch) { g_wakeTouch = true; g_wakeDownAt = millis(); }
  } else if (g_wakeTouch) {
    g_wakeTouch = false;
    unsigned long now = millis();
    unsigned long dur = now - g_wakeDownAt;
    if (dur < 15 || dur > 1200) { g_lastTap = 0; return; }
    if (g_lastTap && now - g_lastTap >= 40 && now - g_lastTap < 900) {
      g_sleeping = false; g_sleepStage = 0; g_lastTap = 0; g_lastAct = now;
      g_ignoreTouch = true;
      ledcWrite(0, g_curBright);
      Serial.println("screen wake");
    } else g_lastTap = now;
  }
}

/* ---------- mode cards / home ---------- */
static void build_mode_card(lv_obj_t *parent, int y, uint32_t accent, const char *sym,
                            const char *name, const char *desc, lv_event_cb_t cb) {
  lv_obj_t *card = lv_obj_create(parent);
  lv_obj_set_size(card, 228, 82);
  lv_obj_set_pos(card, 6, y);
  lv_obj_set_style_radius(card, 14, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(card, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(card, 2, 0);
  lv_obj_set_style_pad_all(card, 0, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(card, cb, LV_EVENT_CLICKED, NULL);

  lv_obj_t *circ = lv_obj_create(card);
  lv_obj_set_size(circ, 52, 52);
  lv_obj_set_pos(circ, 14, 15);
  lv_obj_set_style_radius(circ, 26, 0);
  lv_obj_set_style_bg_color(circ, lv_color_hex(accent), 0);
  lv_obj_set_style_border_width(circ, 0, 0);
  lv_obj_set_style_pad_all(circ, 0, 0);
  lv_obj_clear_flag(circ, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(circ, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t *ic = lv_label_create(circ);
  lv_label_set_text(ic, sym);
  lv_obj_center(ic);
  lv_obj_set_style_text_color(ic, lv_color_hex(0xFFFFFF), 0);

  mk_label(card, name, &font_ui22, 0xFFFFFF, 78, 10);
  mk_label(card, desc, &font_multi16, 0x9FB0C0, 78, 48);
  mk_label(card, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 202, 30);
}

static void mk_tool_btn(lv_obj_t *p, int x, int w, const char *sym, const char *txt, lv_event_cb_t cb) {
  lv_obj_t *db = lv_btn_create(p);
  lv_obj_set_pos(db, x, 250);
  lv_obj_set_size(db, w, 34);
  lv_obj_set_style_bg_color(db, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_radius(db, 10, 0);
  lv_obj_set_style_border_color(db, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(db, 2, 0);
  lv_obj_set_style_shadow_width(db, 0, 0);
  lv_obj_set_style_pad_all(db, 0, 0);
  lv_obj_add_event_cb(db, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *dc = lv_obj_create(db);
  lv_obj_set_size(dc, 24, 24);
  lv_obj_set_pos(dc, 6, 5);
  lv_obj_set_style_radius(dc, 12, 0);
  lv_obj_set_style_bg_color(dc, lv_color_hex(0x2F9BFF), 0);
  lv_obj_set_style_border_width(dc, 0, 0);
  lv_obj_set_style_pad_all(dc, 0, 0);
  lv_obj_clear_flag(dc, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(dc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *di = lv_label_create(dc);
  lv_label_set_text(di, sym);
  lv_obj_center(di);
  lv_obj_set_style_text_color(di, lv_color_hex(0xFFFFFF), 0);
  mk_label(db, txt, &font_multi16, 0xFFFFFF, 34, 8);
  mk_label(db, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, w - 22, 10);
}

static void build_home() {
  scr_home = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_home, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_home, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_home);
  mk_label(scr_home, "请选择阅读模式", &font_ui22, 0xFFFFFF, 44, 30);

  build_mode_card(scr_home, 70, 0x2F9BFF, LV_SYMBOL_FILE, "小说模式", "沉浸阅读，护眼体验", home_novel_cb);
  build_mode_card(scr_home, 162, 0xF5A623, LV_SYMBOL_IMAGE, "漫画模式", "漫滑画质，流畅翻页", home_comic_cb);

  mk_tool_btn(scr_home, 6, 112, LV_SYMBOL_EDIT, "画图", home_draw_cb);
  mk_tool_btn(scr_home, 122, 112, LV_SYMBOL_PLAY, "游戏", home_games_cb);


  mk_label(scr_home, "亮度", &font_multi16, 0xFFFFFF, 4, 296);
  slider_bright = lv_slider_create(scr_home);
  lv_obj_set_size(slider_bright, 80, 10);
  lv_obj_set_pos(slider_bright, 42, 302);
  lv_slider_set_range(slider_bright, 0, 100);
  lv_slider_set_value(slider_bright, g_manualLevel * 100 / 255, LV_ANIM_OFF);
  lv_obj_add_event_cb(slider_bright, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
  char b[16]; snprintf(b, sizeof(b), "%d%%", g_manualLevel * 100 / 255);
  lbl_pct = mk_label(scr_home, b, &font_multi16, 0xFFFFFF, 126, 296);

  lv_obj_t *st = mk_label(scr_home, "设置", &font_multi16, 0x40C0FF, 198, 296);
  lv_obj_add_flag(st, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(st, home_settings_cb, LV_EVENT_CLICKED, NULL);
}

/* ---------- settings screen ---------- */
static lv_obj_t *setting_row(int y) {
  lv_obj_t *c = lv_obj_create(scr_settings);
  lv_obj_set_size(c, 232, 42);
  lv_obj_set_pos(c, 4, y);
  lv_obj_set_style_radius(c, 10, 0);
  lv_obj_set_style_bg_color(c, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(c, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(c, 2, 0);
  lv_obj_set_style_pad_all(c, 0, 0);
  lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  return c;
}

static void setting_icon(lv_obj_t *row, uint32_t bg, const char *sym) {
  lv_obj_t *circ = lv_obj_create(row);
  lv_obj_set_size(circ, 30, 30);
  lv_obj_set_pos(circ, 8, 8);
  lv_obj_set_style_radius(circ, 15, 0);
  lv_obj_set_style_bg_color(circ, lv_color_hex(bg), 0);
  lv_obj_set_style_border_width(circ, 0, 0);
  lv_obj_set_style_pad_all(circ, 0, 0);
  lv_obj_clear_flag(circ, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(circ, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *ic = lv_label_create(circ);
  lv_label_set_text(ic, sym);
  lv_obj_center(ic);
  lv_obj_set_style_text_color(ic, lv_color_hex(0xFFFFFF), 0);
}

static void wifi_row_cb(lv_event_t *e) { show_wifi(); }

static void build_settings() {
  scr_settings = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_settings, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_settings, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_settings);
  mk_label(scr_settings, "设置", &font_ui22, 0xFFFFFF, 92, 24);
  lv_obj_t *back = mk_label(scr_settings, LV_SYMBOL_LEFT, NULL, 0xFFFFFF, 8, 30);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, scr_home_cb, LV_EVENT_CLICKED, NULL);

  // 1 网络连接
  lv_obj_t *r1 = setting_row(48);
  lv_obj_add_flag(r1, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(r1, wifi_row_cb, LV_EVENT_CLICKED, NULL);
  setting_icon(r1, 0x2F9BFF, LV_SYMBOL_WIFI);
  mk_label(r1, "网络连接", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r1, "连接Wi-Fi网络", &font_multi16, 0x9FB0C0, 44, 21);
  mk_label(r1, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 214, 12);

  // 3 亮度调节
  lv_obj_t *r3 = setting_row(92);
  setting_icon(r3, 0xF5C518, LV_SYMBOL_EYE_OPEN);
  mk_label(r3, "亮度调节", &font_multi16, 0xFFFFFF, 44, 10);
  slider_set = lv_slider_create(r3);
  lv_obj_set_size(slider_set, 80, 10);
  lv_obj_set_pos(slider_set, 108, 16);
  lv_slider_set_range(slider_set, 0, 100);
  lv_slider_set_value(slider_set, g_manualLevel * 100 / 255, LV_ANIM_OFF);
  lv_obj_add_event_cb(slider_set, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
  char b[16]; snprintf(b, sizeof(b), "%d%%", g_manualLevel * 100 / 255);
  lbl_pct_set = mk_label(r3, b, &font_multi16, 0xFFFFFF, 196, 10);

  // 4 自动亮度
  lv_obj_t *r4 = setting_row(136);
  setting_icon(r4, 0x8899AA, LV_SYMBOL_EYE_OPEN);
  mk_label(r4, "自动亮度", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r4, "根据环境自动调节", &font_multi16, 0x9FB0C0, 44, 21);
  sw_auto = lv_switch_create(r4);
  lv_obj_set_size(sw_auto, 44, 22);
  lv_obj_set_pos(sw_auto, 184, 10);
  if (g_autoBright) lv_obj_add_state(sw_auto, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw_auto, sw_auto_cb, LV_EVENT_VALUE_CHANGED, NULL);

  // 5 格式化TF卡
  lv_obj_t *r5 = setting_row(224);
  lv_obj_set_style_border_color(r5, lv_color_hex(0xE04848), 0);
  lv_obj_add_flag(r5, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(r5, fmt_placeholder_cb, LV_EVENT_CLICKED, NULL);
  setting_icon(r5, 0xE04848, LV_SYMBOL_WARNING);
  mk_label(r5, "格式化TF卡", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r5, "清除卡中所有数据", &font_multi16, 0x9FB0C0, 44, 21);
  mk_label(r5, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 214, 12);

  // 6 定时息屏
  lv_obj_t *r6 = setting_row(180);
  lv_obj_add_flag(r6, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(r6, sleep_sel_open_cb, LV_EVENT_CLICKED, NULL);
  setting_icon(r6, 0x8E7CFF, LV_SYMBOL_POWER);
  mk_label(r6, "定时息屏", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r6, "点按切换", &font_multi16, 0x9FB0C0, 44, 21);
  lbl_sleep = mk_label(r6, "", &font_multi16, 0x7FD0FF, 150, 10);
  lv_obj_align(lbl_sleep, LV_ALIGN_RIGHT_MID, -26, 0);
  mk_label(r6, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 214, 12);
  sleep_label_update();
}

/* ---------- WiFi ---------- */
static void wifi_back_cb(lv_event_t *e) { lv_scr_load(scr_settings); }
static void wifi_refresh_cb(lv_event_t *e) { show_wifi(); }
static void wifi_btn_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i < 0 || i >= g_wifiCount) return;
  show_pass_screen(g_wifiSSIDs[i]);
}

static void wifi_scan_fill() {
  lv_obj_clean(wifi_list_box);
  g_wifiCount = 0;
  WiFi.mode(WIFI_STA);
  lv_label_set_text(wifi_status_lbl, "正在扫描...");
  lv_refr_now(NULL);
  int n = WiFi.scanNetworks();
  Serial.print("wifi scan n="); Serial.println(n);
  if (n <= 0) {
    lv_obj_t *t = lv_list_add_text(wifi_list_box, "未找到网络");
    lv_obj_set_style_text_font(t, &font_multi16, 0);
  } else {
    for (int i = 0; i < n && g_wifiCount < 12; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      g_wifiSSIDs[g_wifiCount] = ssid;
      char b[80];
      snprintf(b, sizeof(b), "%s   %d", ssid.c_str(), (int)WiFi.RSSI(i));
      lv_obj_t *btn = lv_list_add_btn(wifi_list_box, NULL, b);
      lv_obj_set_style_text_font(btn, &font_multi16, 0);
      lv_obj_t *lb = lv_obj_get_child(btn, 0);
      if (lb) lv_obj_set_style_text_font(lb, &font_multi16, 0);
      lv_obj_add_event_cb(btn, wifi_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)g_wifiCount);
      g_wifiCount++;
    }
  }
  char st[64];
  snprintf(st, sizeof(st), "Wi-Fi 已开启  找到 %d 个", n);
  lv_label_set_text(wifi_status_lbl, st);
}

static void show_wifi() {
  g_wifiOff = false; g_ntpOkAt = 0;
  lv_scr_load(scr_wifi);
  wifi_scan_fill();
}

static void build_wifi() {
  scr_wifi = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_wifi, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_wifi, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_wifi);
  mk_label(scr_wifi, "选择网络", &font_ui22, 0xFFFFFF, 74, 24);
  lv_obj_t *back = mk_label(scr_wifi, LV_SYMBOL_LEFT, NULL, 0xFFFFFF, 8, 30);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, wifi_back_cb, LV_EVENT_CLICKED, NULL);

  wifi_status_lbl = mk_label(scr_wifi, "Wi-Fi 已开启", &font_multi16, 0xFFFFFF, 8, 54);

  wifi_list_box = lv_list_create(scr_wifi);
  lv_obj_set_size(wifi_list_box, 232, 200);
  lv_obj_set_pos(wifi_list_box, 4, 76);
  lv_obj_set_style_bg_color(wifi_list_box, lv_color_hex(0x111111), 0);

  lv_obj_t *rf = mk_label(scr_wifi, "刷新", &font_multi16, 0x40C0FF, 100, 284);
  lv_obj_add_flag(rf, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(rf, wifi_refresh_cb, LV_EVENT_CLICKED, NULL);
}

/* ---------- password screen ---------- */
static void kb_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_READY) {
    String pwd = lv_textarea_get_text(ta_pass);
    do_wifi_connect(pwd.c_str());
  } else if (code == LV_EVENT_CANCEL) {
    lv_scr_load(scr_wifi);
  }
}

static void show_pass_screen(const String &ssid) {
  g_wifiSSID = ssid;
  if (scr_pass) { lv_obj_del(scr_pass); scr_pass = NULL; }
  scr_pass = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_pass, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_pass, lv_color_hex(0x1C2430), 0);
  char h[80]; snprintf(h, sizeof(h), "连接: %s", ssid.c_str());
  mk_label(scr_pass, h, &font_multi16, 0xFFFFFF, 4, 2);
  mk_label(scr_pass, "输入密码 (回车键确认)", &font_multi16, 0x9FB0C0, 4, 22);

  ta_pass = lv_textarea_create(scr_pass);
  lv_obj_set_size(ta_pass, 232, 36);
  lv_obj_set_pos(ta_pass, 4, 42);
  lv_textarea_set_password_mode(ta_pass, true);
  lv_textarea_set_one_line(ta_pass, true);
  lv_textarea_set_max_length(ta_pass, 63);

  kb_pass = lv_keyboard_create(scr_pass);
  lv_obj_set_size(kb_pass, 240, 165);
  lv_obj_align(kb_pass, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_keyboard_set_textarea(kb_pass, ta_pass);
  lv_obj_add_event_cb(kb_pass, kb_event_cb, LV_EVENT_ALL, NULL);
  lv_scr_load(scr_pass);
}

static void do_wifi_connect(const char *pwd) {
  Serial.print("connecting "); Serial.println(g_wifiSSID);
  WiFi.begin(g_wifiSSID.c_str(), pwd);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    lv_timer_handler();
    delay(20);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi connected, IP="); Serial.println(WiFi.localIP());
    configTzTime("CST-8", "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    g_ntpStarted = true;
    g_savedSSID = g_wifiSSID; g_savedPWD = pwd;
    g_prefs.begin("wifi", false); g_prefs.putString("ssid", g_savedSSID); g_prefs.putString("pwd", g_savedPWD); g_prefs.end();
    lv_scr_load(scr_settings);
  } else {
    Serial.println("WiFi fail");
    lv_label_set_text(wifi_status_lbl, "连接失败，再试一次");
    lv_scr_load(scr_wifi);
  }
}

/* ---------- format TF card ---------- */
static int wipe_dir(const String &path) {
  int n = 0;
  File dir = SD.open(path);
  if (!dir) return 0;
  File f = dir.openNextFile();
  while (f) {
    String fp = f.name();
    bool isdir = f.isDirectory();
    f.close();
    if (isdir) { n += wipe_dir(fp); if (SD.rmdir(fp)) n++; }
    else { if (SD.remove(fp)) n++; }
    f = dir.openNextFile();
  }
  dir.close();
  return n;
}

static bool format_sd() {
  int n = wipe_dir("/");
  Serial.print("wipe count="); Serial.println(n);
  SD.mkdir("/novels"); SD.mkdir("/comics"); SD.mkdir("/music");
  return true;
}

static void fmt_cancel_cb(lv_event_t *e) { lv_scr_load(scr_settings); }

static void fmt_confirm_cb(lv_event_t *e) {
  if (lbl_fmt_msg) lv_label_set_text(lbl_fmt_msg, "正在格式化...");
  lv_refr_now(NULL);
  bool ok = format_sd();
  Serial.print("format result="); Serial.println(ok);
  if (lbl_fmt_msg) lv_label_set_text(lbl_fmt_msg, ok ? "格式化成功" : "格式化失败");
  lv_refr_now(NULL);
  if (ok) { delay(1200); ESP.restart(); }
}

static lv_obj_t *mk_fmt_btn(lv_obj_t *p, int x, int y, int w, int h, uint32_t bg, const char *t, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, t);
  lv_obj_set_style_text_font(l, &font_multi16, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  lv_obj_center(l);
  return b;
}

static void build_fmt() {
  scr_fmt = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_fmt, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_fmt, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_fmt);
  lv_obj_t *back = mk_label(scr_fmt, LV_SYMBOL_LEFT, NULL, 0xFFFFFF, 8, 30);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, fmt_cancel_cb, LV_EVENT_CLICKED, NULL);
  mk_label(scr_fmt, "格式化TF卡", &font_ui22, 0xFFFFFF, 54, 24);

  lv_obj_t *card = lv_obj_create(scr_fmt);
  lv_obj_set_size(card, 232, 188);
  lv_obj_set_pos(card, 4, 58);
  lv_obj_set_style_radius(card, 12, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(card, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(card, 2, 0);
  lv_obj_set_style_pad_all(card, 0, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *wi = lv_label_create(card);
  lv_label_set_text(wi, LV_SYMBOL_WARNING);
  lv_obj_set_style_text_font(wi, &lv_font_montserrat_40, 0);
  lv_obj_set_style_text_color(wi, lv_color_hex(0xE04848), 0);
  lv_obj_align(wi, LV_ALIGN_TOP_MID, 0, 6);

  lv_obj_t *q = lv_label_create(card);
  lv_label_set_text(q, "确定要格式化TF卡吗？");
  lv_obj_set_style_text_font(q, &font_ui22, 0);
  lv_obj_set_style_text_color(q, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_width(q, 224);
  lv_obj_set_style_text_align(q, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(q, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(q, 4, 68);

  lbl_fmt_msg = lv_label_create(card);
  lv_label_set_text(lbl_fmt_msg, "格式化后，TF卡中的所有数据\n将被永久删除！");
  lv_obj_set_style_text_font(lbl_fmt_msg, &font_multi16, 0);
  lv_obj_set_style_text_color(lbl_fmt_msg, lv_color_hex(0x9FB0C0), 0);
  lv_obj_set_width(lbl_fmt_msg, 224);
  lv_obj_set_style_text_align(lbl_fmt_msg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(lbl_fmt_msg, 4, 132);

  mk_fmt_btn(scr_fmt, 6, 256, 108, 40, 0x33414F, "取消", fmt_cancel_cb);
  mk_fmt_btn(scr_fmt, 120, 256, 114, 40, 0xE04848, "确认格式化", fmt_confirm_cb);
}
/* ---------- placeholder ---------- */
static void build_placeholder() {
  scr_placeholder = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_placeholder, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_placeholder, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_placeholder);
  lbl_placeholder_msg = mk_label(scr_placeholder, "开发中", &font_ui22, 0xFFFFFF, 20, 120);
  lv_obj_t *back = mk_label(scr_placeholder, "< 返回", &font_multi16, 0x40C0FF, 4, 36);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, scr_home_cb, LV_EVENT_CLICKED, NULL);
}

/* ---------- utf8 / pagination ---------- */
static int utf8_len(unsigned char c) {
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}

static void paginate(const String &t, std::vector<String> &pages) {
  pages.clear();
  String page, line;
  page.reserve(1200);
  line.reserve(300);
  int u = 0, lines = 0;
  auto pushLine = [&]() {
    page += line; page += "\n"; line = ""; u = 0; lines++;
    if (lines >= MAXL) { pages.push_back(page); page = ""; lines = 0; }
  };
  int i = 0;
  const char *ts = t.c_str();
  while (i < (int)t.length()) {
    unsigned char c = (unsigned char)t[i];
    int n = utf8_len(c);
    if (c == '\r') { i++; continue; }
    if (c == '\n') { pushLine(); i++; continue; }
    int w = (c < 0x80) ? 1 : 2;
    if (u + w > MAXU) pushLine();
    { char cb[5]; memcpy(cb, ts + i, n); cb[n] = 0; line += cb; }
    u += w;
    i += n;
  }
  if (line.length()) pushLine();
  if (page.length()) pages.push_back(page);
  if (pages.empty()) pages.push_back(String("(空)"));
}

/* ---------- chapters & new reader UI ---------- */
struct Chapter { String title; String body; };
static std::vector<Chapter> g_chapters;
static int g_chapter = 0;
static int g_chapterTop = 0;
static int g_loadedChapter = 0;
static int g_loadedPage = 0;
static int g_winNext = 0;
static bool g_winMore = false;
static int g_winStart = 0;
static int g_winFileSize = 0;
static std::vector<int> g_winStarts;
static int g_bookIdx = -1;

static void gotoChapter(int ci, int pg);
static void build_reader_screen();
static void build_chapter_screen();
static void build_booklist();

static bool isChapterHeading(const String &line) {
  if (line.length() < 3 || line.length() > 40) return false;
  if (!line.startsWith("第")) return false;
  return line.indexOf("章") > 0 || line.indexOf("节") > 0 || line.indexOf("回") > 0;
}

static void splitChapters(const String &t) {
  g_chapters.clear();
  int n = t.length();
  int curStart = 0;
  String curTitle = "";
  int i = 0;
  while (i <= n) {
    int nl = t.indexOf('\n', i);
    if (nl < 0) nl = n;
    String line = t.substring(i, nl);
    line.trim();
    if (isChapterHeading(line)) {
      if (curTitle.length() == 0) {
        String pre = t.substring(curStart, i); pre.trim();
        if (pre.length() > 0) { Chapter c; c.title = "前 言"; c.body = pre; g_chapters.push_back(c); }
      } else {
        Chapter c; c.title = curTitle; c.body = t.substring(curStart, i); g_chapters.push_back(c);
      }
      curStart = i; curTitle = line;
    }
    i = nl + 1;
    if (nl == n) break;
  }
  if (curTitle.length()) { Chapter c; c.title = curTitle; c.body = t.substring(curStart); g_chapters.push_back(c); }
  if (g_chapters.empty()) { Chapter c; c.title = "全 文"; c.body = t; g_chapters.push_back(c); }
}

static bool load_window(int idx, int start, String &content) {
  content = "";
  File f = SD.open(g_paths[idx]);
    if (!f) return false;
  int fsz = (int)f.size();
  if (start < 0) start = 0;
  if (start >= fsz) { f.close(); return false; }
  g_winStart = start;
  g_winFileSize = fsz;
  int want = fsz - start; if (want > 8000) want = 8000;
  f.seek(start);
  content.reserve(want + 16);
  uint8_t rb[1025];
  int n = 0;
  while (n < want) {
    int w = want - n; if (w > 1023) w = 1023;
    int r = f.read(rb, w);
    if (r <= 0) break;
    rb[r] = 0;
    content += (const char *)rb;
    n += r;
  }
  f.close();
  int consumed = n;
  bool atEnd = (start + n >= fsz);
  if (!atEnd) {
    int cut = content.lastIndexOf('\n');
    if (cut > 0 && cut + 1 < consumed) consumed = cut + 1;
  }
  g_winNext = start + consumed;
  g_winMore = !atEnd;
  if (consumed < (int)content.length()) content = content.substring(0, consumed);
  if (start == 0 && content.length() >= 3 && (unsigned char)content[0] == 0xEF) content = content.substring(3);
  return true;
}

static bool load_next_window() {
  if (g_bookIdx < 0 || !g_winMore) return false;
  g_pages.clear(); g_pages.shrink_to_fit();
  g_chapters.clear(); g_chapters.shrink_to_fit();
  String content;
  if (!load_window(g_bookIdx, g_winNext, content)) return false;
  splitChapters(content);
  content = String();
  if (g_winStarts.empty() || g_winStarts.back() != g_winStart) g_winStarts.push_back(g_winStart);
  g_chapter = 0; g_chapterTop = 0;
  gotoChapter(0, 0);
  return true;
}

static bool load_prev_window() {
  if (g_bookIdx < 0 || g_winStarts.size() < 2) return false;
  int st = g_winStarts[g_winStarts.size() - 2];
  g_pages.clear(); g_pages.shrink_to_fit();
  g_chapters.clear(); g_chapters.shrink_to_fit();
  String content;
  if (!load_window(g_bookIdx, st, content)) return false;
  splitChapters(content);
  content = String();
  g_winStarts.pop_back();
  g_chapter = 0; g_chapterTop = 0;
  gotoChapter(0, 9999);
  return true;
}

/* ---------- reading progress (stored on SD as /progress.txt) ---------- */
static bool load_progress(const String &path, int &page) {
  File f = SD.open("/progress.txt");
  if (!f) return false;
  bool found = false; int pg = 0;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    int bar = line.lastIndexOf('|');
    if (bar > 0) {
      if (line.substring(0, bar) == path) { pg = line.substring(bar + 1).toInt(); found = true; }
    }
  }
  f.close();
  if (found) page = pg;
  return found;
}

static void save_progress(const String &path, int page) {
  String keys[40]; int vals[40]; int n = 0;
  File f = SD.open("/progress.txt");
  if (f) {
    while (f.available() && n < 40) {
      String line = f.readStringUntil('\n'); line.trim();
      int bar = line.lastIndexOf('|');
      if (bar > 0) { keys[n] = line.substring(0, bar); vals[n] = line.substring(bar + 1).toInt(); n++; }
    }
    f.close();
  }
  bool found = false;
  for (int i = 0; i < n; i++) if (keys[i] == path) { vals[i] = page; found = true; }
  if (!found && n < 40) { keys[n] = path; vals[n] = page; n++; }
  File w = SD.open("/progress.txt", FILE_WRITE);
  if (w) {
    for (int i = 0; i < n; i++) { w.print(keys[i]); w.print("|"); w.println(vals[i]); }
    w.close();
  }
}

static void show_page() {
  if (g_page < 0) g_page = 0;
  if (g_page >= (int)g_pages.size()) g_page = (int)g_pages.size() - 1;
  lv_label_set_text(lbl_text, g_pages[g_page].c_str());
  if (lbl_chapter) lv_label_set_text(lbl_chapter, g_chapters[g_chapter].title.c_str());
  if (lbl_pageind) {
    char st[48];
    if (g_winFileSize > 0 && g_winNext > g_winStart) {
      int winb = g_winNext - g_winStart;
      int total = (int)((long long)g_winFileSize * (int)g_pages.size() / winb);
      if (total < (int)g_pages.size()) total = (int)g_pages.size();
      int cur = (int)((long long)g_winStart * total / g_winFileSize) + g_page + 1;
      if (cur > total) cur = total;
      snprintf(st, sizeof(st), "约第 %d / %d 页", cur, total);
    } else {
      snprintf(st, sizeof(st), "%d / %d", g_page + 1, (int)g_pages.size());
    }
    lv_label_set_text(lbl_pageind, st);
  }
  if (g_bookPath.length()) save_progress(g_bookPath, g_chapter * 1000 + g_page);
}

static void reader_box_click_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt;
  lv_indev_get_point(indev, &pt);
  if (pt.x < screenWidth / 2) {
    if (g_page > 0) { g_page--; show_page(); }
    else if (g_chapter > 0) gotoChapter(g_chapter - 1, 9999);
    else load_prev_window();
  } else {
    if (g_page < (int)g_pages.size() - 1) { g_page++; show_page(); }
    else if (g_chapter < (int)g_chapters.size() - 1) gotoChapter(g_chapter + 1, 0);
    else load_next_window();
  }
}

static void reader_prev_page_cb(lv_event_t *e) {
  if (g_page > 0) { g_page--; show_page(); }
  else if (g_chapter > 0) gotoChapter(g_chapter - 1, 9999);
  else load_prev_window();
}
static void reader_next_page_cb(lv_event_t *e) {
  if (g_page < (int)g_pages.size() - 1) { g_page++; show_page(); }
  else if (g_chapter < (int)g_chapters.size() - 1) gotoChapter(g_chapter + 1, 0);
  else load_next_window();
}
static void reader_load_chapter_cb(lv_event_t *e) { gotoChapter(g_chapter, 0); }

static void reader_exit_cb(lv_event_t *e) {
  g_loadedChapter = g_chapter; g_loadedPage = g_page;
  if (g_pathCount > 1) { build_booklist(); lv_scr_load(scr_booklist); }
  else lv_scr_load(scr_home);
  if (scr_reader) { purge_status(scr_reader); lv_obj_del(scr_reader); scr_reader = NULL; lbl_text = NULL; lbl_chapter = NULL; lbl_pageind = NULL; slider_reader = NULL; }
  g_pages.clear(); g_pages.shrink_to_fit();
  g_chapters.clear(); g_chapters.shrink_to_fit();
}
static void reader_settings_cb(lv_event_t *e) { lv_scr_load(scr_settings); }

static lv_obj_t *g_oldReaderScr = NULL;

static void gotoChapter(int ci, int pg) {
  if (ci < 0) ci = 0;
  if (ci >= (int)g_chapters.size()) ci = (int)g_chapters.size() - 1;
  g_chapter = ci;
  paginate(g_chapters[ci].body, g_pages);
  if (pg == 9999) g_page = (int)g_pages.size() - 1;
  else g_page = pg;
  if (g_page < 0) g_page = 0;
  if (g_page >= (int)g_pages.size()) g_page = (int)g_pages.size() - 1;
  build_reader_screen();
  show_page();
  lv_scr_load(scr_reader);
  if (g_oldReaderScr) { lv_obj_del(g_oldReaderScr); g_oldReaderScr = NULL; }
}

static lv_obj_t *mk_nav_btn(lv_obj_t *p, int x, int y, int w, int h, bool arrowLeft, const char *txt, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x2F9BFF), 0);
  lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *sy = lv_label_create(b);
  lv_label_set_text(sy, arrowLeft ? LV_SYMBOL_LEFT : LV_SYMBOL_RIGHT);
  lv_obj_set_style_text_color(sy, lv_color_hex(0xFFFFFF), 0);
  lv_obj_align(sy, arrowLeft ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, arrowLeft ? 4 : -4, 0);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, &font_multi16, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  lv_obj_align(l, LV_ALIGN_CENTER, arrowLeft ? 5 : -5, 0);
  return b;
}

static void build_reader_screen() {
  if (scr_reader) { purge_status(scr_reader); g_oldReaderScr = scr_reader; scr_reader = NULL; }
  scr_reader = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_reader, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_reader, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_reader);

  mk_nav_btn(scr_reader, 2, 22, 70, 28, true, "上一页", reader_prev_page_cb);
  mk_nav_btn(scr_reader, 168, 22, 70, 28, false, "下一页", reader_next_page_cb);
  lbl_chapter = mk_label(scr_reader, "", &font_multi16, 0xFFFFFF, 72, 26);
  lv_obj_set_width(lbl_chapter, 96);
  lv_obj_set_style_text_align(lbl_chapter, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *box = lv_obj_create(scr_reader);
  lv_obj_set_size(box, 232, 214);
  lv_obj_set_pos(box, 4, 52);
  lv_obj_set_style_radius(box, 10, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(0x1E2837), 0);
  lv_obj_set_style_border_color(box, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(box, 2, 0);
  lv_obj_set_style_pad_all(box, 0, 0);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(box, reader_box_click_cb, LV_EVENT_CLICKED, NULL);

  lbl_text = lv_label_create(box);
  lv_obj_set_style_text_font(lbl_text, &font_multi16, 0);
  lv_obj_set_style_text_color(lbl_text, lv_color_hex(0xE8E8E8), 0);
  lv_label_set_long_mode(lbl_text, LV_LABEL_LONG_CLIP);
  lv_obj_set_pos(lbl_text, 6, 6);
  lv_obj_set_size(lbl_text, 220, 172);

  lbl_pageind = mk_label(box, "", &font_multi16, 0x9FB0C0, 0, 186);
  lv_obj_set_width(lbl_pageind, 232);
  lv_obj_set_style_text_align(lbl_pageind, LV_TEXT_ALIGN_CENTER, 0);

  mk_fmt_btn(scr_reader, 4, 272, 50, 36, 0x26313E, "退出", reader_exit_cb);
  slider_reader = lv_slider_create(scr_reader);
  lv_obj_set_size(slider_reader, 84, 10);
  lv_obj_set_pos(slider_reader, 62, 286);
  lv_slider_set_range(slider_reader, 0, 100);
  lv_slider_set_value(slider_reader, g_manualLevel * 100 / 255, LV_ANIM_OFF);
  lv_obj_add_event_cb(slider_reader, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
  mk_fmt_btn(scr_reader, 178, 272, 58, 36, 0x26313E, "设置", reader_settings_cb);
}

/* ---------- chapter select screen (scr_list) ---------- */
static void chapter_row_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  int pg = (i == g_loadedChapter) ? g_loadedPage : 0;
  gotoChapter(i, pg);
}
static void chapter_refresh_async(void *p) { build_chapter_screen(); lv_scr_load(scr_list); }
static void chapter_up_cb(lv_event_t *e) { g_chapterTop -= 5; if (g_chapterTop < 0) g_chapterTop = 0; lv_async_call(chapter_refresh_async, NULL); }
static void chapter_down_cb(lv_event_t *e) { if (g_chapterTop + 5 < (int)g_chapters.size()) { g_chapterTop += 5; lv_async_call(chapter_refresh_async, NULL); } }
static void chapter_exit_cb(lv_event_t *e) { lv_scr_load(scr_home); }
static void chapter_book_cb(lv_event_t *e) { if (g_pathCount > 1) build_booklist(); lv_scr_load(scr_booklist); }

static lv_obj_t *mk_chapter_row(int posY, int idx) {
  lv_obj_t *btn = lv_btn_create(scr_list);
  lv_obj_set_pos(btn, 6, posY);
  lv_obj_set_size(btn, 228, 34);
  lv_obj_set_style_bg_color(btn, idx == g_chapter ? lv_color_hex(0x22384E) : lv_color_hex(0x26313E), 0);
  lv_obj_set_style_radius(btn, 8, 0);
  lv_obj_set_style_border_color(btn, lv_color_hex(0x3FA9FF), 0);
  lv_obj_set_style_border_width(btn, idx == g_chapter ? 2 : 0, 0);
  lv_obj_set_style_shadow_width(btn, 0, 0);
  lv_obj_set_style_pad_all(btn, 0, 0);
  lv_obj_add_event_cb(btn, chapter_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);

  lv_obj_t *l = lv_label_create(btn);
  lv_label_set_text(l, g_chapters[idx].title.c_str());
  lv_obj_set_style_text_font(l, &font_multi16, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(0xE8E8E8), 0);
  lv_obj_set_pos(l, 10, 7);
  lv_obj_set_width(l, 190);
  lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);

  lv_obj_t *mk = lv_label_create(btn);
  lv_label_set_text(mk, idx == g_chapter ? LV_SYMBOL_OK : LV_SYMBOL_RIGHT);
  lv_obj_set_style_text_color(mk, lv_color_hex(0xE8E8E8), 0);
  lv_obj_set_pos(mk, 206, 8);
  return btn;
}

static void build_chapter_screen() {
  if (scr_list) { purge_status(scr_list); lv_obj_del(scr_list); scr_list = NULL; }
  scr_list = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_list, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_list);

  char hb[48]; snprintf(hb, sizeof(hb), "第%d/%d章", g_chapter + 1, (int)g_chapters.size());
  mk_nav_btn(scr_list, 2, 22, 66, 28, true, "上页", chapter_up_cb);
  lv_obj_t *hl = mk_label(scr_list, hb, &font_multi16, 0xFFFFFF, 70, 26);
  lv_obj_set_width(hl, 100); lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, 0);
  mk_nav_btn(scr_list, 170, 22, 66, 28, false, "下页", chapter_down_cb);

  lv_obj_t *card = lv_obj_create(scr_list);
  lv_obj_set_size(card, 232, 46);
  lv_obj_set_pos(card, 4, 52);
  lv_obj_set_style_radius(card, 8, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(card, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(card, 2, 0);
  lv_obj_set_style_pad_all(card, 0, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(card, chapter_book_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *fic = lv_label_create(card);
  lv_label_set_text(fic, LV_SYMBOL_FILE);
  lv_obj_set_style_text_color(fic, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_pos(fic, 10, 12);
  mk_label(card, "小说阅读", &font_ui22, 0xFFFFFF, 40, 2);
  String fn = g_title; int dt = fn.lastIndexOf('.'); if (dt > 0) fn = fn.substring(0, dt); if (fn.length() > 20) fn = fn.substring(0, 20);
  mk_label(card, fn.c_str(), &font_multi16, 0x9FB0C0, 40, 25);

  int top = g_chapterTop;
  for (int j = 0; j < 5; j++) {
    int idx = top + j;
    if (idx >= (int)g_chapters.size()) break;
    mk_chapter_row(102 + j * 37, idx);
  }

  mk_fmt_btn(scr_list, 4, 290, 70, 26, 0x26313E, "退出", chapter_exit_cb);
}

/* ---------- simple book list screen ---------- */
static void book_click_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  Serial.printf("[book] click i=%d\n", i);
  open_book(i);
}

static void booklist_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_home);
  if (scr_booklist) { purge_status(scr_booklist); lv_obj_del(scr_booklist); scr_booklist = NULL; }
}

static void build_booklist() {
  if (scr_booklist) { purge_status(scr_booklist); lv_obj_del(scr_booklist); scr_booklist = NULL; }
  scr_booklist = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_booklist, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_booklist, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_booklist);
  mk_label(scr_booklist, "选择书籍", &font_ui22, 0xFFFFFF, 76, 24);
  for (int i = 0; i < g_pathCount && i < 5; i++) {
    lv_obj_t *btn = lv_btn_create(scr_booklist);
    lv_obj_set_pos(btn, 4, 52 + i * 46);
    lv_obj_set_size(btn, 232, 42);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, book_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    String nm = g_paths[i];
    int sl = nm.lastIndexOf('/'); if (sl >= 0) nm = nm.substring(sl + 1);
    int dot = nm.lastIndexOf('.'); if (dot > 0) nm = nm.substring(0, dot);
    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, nm.c_str());
    lv_obj_set_style_text_font(l, &font_multi16, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(l, 12, 10);
    lv_obj_set_width(l, 190);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_t *ar = lv_label_create(btn);
    lv_label_set_text(ar, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(ar, lv_color_hex(0x9FB0C0), 0);
    lv_obj_set_pos(ar, 206, 14);
  }
  mk_fmt_btn(scr_booklist, 4, 290, 70, 26, 0x26313E, "退出", booklist_exit_cb);
}

static void open_book(int idx) {
  String content;
  if (idx < 0) {
    content = SAMPLE_TEXT;
    g_title = "样本";
  } else {
    if (!load_window(idx, 0, content)) return;
    g_winStarts.clear(); g_winStarts.push_back(0);
    g_bookIdx = idx;
    g_title = g_paths[idx];
    int slash = g_title.lastIndexOf('/');
    if (slash >= 0) g_title = g_title.substring(slash + 1);
  }
  if (idx < 0) { g_bookIdx = -1; g_winMore = false; g_winNext = 0; g_winFileSize = 0; }
  if (idx < 0) g_winStarts.clear();
  g_bookPath = (idx >= 0) ? g_paths[idx] : String("");
  splitChapters(content);
  content = String();
  g_loadedChapter = 0; g_loadedPage = 0;
  int saved = 0;
  if (g_bookPath.length() && load_progress(g_bookPath, saved)) {
    g_loadedChapter = saved / 1000;
    g_loadedPage = saved % 1000;
  }
  if (g_loadedChapter >= (int)g_chapters.size()) g_loadedChapter = 0;
  g_chapter = g_loadedChapter;
  g_chapterTop = (g_chapter / 5) * 5;
  gotoChapter(g_loadedChapter, g_loadedPage);
}

/* ---------- comics ---------- */
static bool isImgFile(const String &nm) {
  String l = nm; l.toLowerCase();
  return l.endsWith(".jpg") || l.endsWith(".jpeg");
}
static String baseName(const String &p) { int i = p.lastIndexOf('/'); return i >= 0 ? p.substring(i + 1) : p; }

static void scanComics() {
  g_comics.clear();
  File root = SD.open("/comics");
  if (!root) { Serial.println("scanComics: open /comics FAIL"); return; }
  File f = root.openNextFile();
  while (f) {
    Serial.print("scanComics entry: "); Serial.print(f.name()); Serial.print(" dir="); Serial.println(f.isDirectory() ? 1 : 0);
    if (f.isDirectory()) {
      Comic c;
      c.path = f.name();
      c.name = baseName(c.path);
      c.pages = 0;
      File df = SD.open(c.path);
      if (df) {
        File g = df.openNextFile();
        while (g) { if (!g.isDirectory() && isImgFile(g.name())) c.pages++; g.close(); g = df.openNextFile(); }
        df.close();
      }
      g_comics.push_back(c);
    }
    f.close();
    f = root.openNextFile();
  }
  root.close();
  Serial.print("scanComics count="); Serial.println((int)g_comics.size());
}

static bool tft_output(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap) {
  if (y >= tft.height()) return 0;
  tft.pushImage(x, y, w, h, bitmap);
  return 1;
}

static void drawComicPage();
static void comicNext();
static void comicPrev();
static void exitComic();

static lv_obj_t *scr_comicreader = NULL;
static lv_obj_t *comic_img = NULL;
static lv_obj_t *lbl_comicpage = NULL;
static uint16_t *g_comicBuf = NULL;
static int g_cbufW = 0, g_cbufH = 0;
static lv_img_dsc_t g_comicDsc;
static lv_obj_t *comic_view = NULL;
static int g_comicSh = 0;
static int g_comicScroll = 0;
static unsigned long g_comicLastDrag = 0;

static bool comicBufOut(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap) {
  if (!g_comicBuf) return 0;
  for (int r = 0; r < (int)h; r++) {
    int yy = y + r;
    if (yy >= g_cbufH) break;
    int ww = w;
    if (x + ww > g_cbufW) ww = g_cbufW - x;
    if (ww <= 0) continue;
    memcpy(g_comicBuf + yy * g_cbufW + x, bitmap + r * w, ww * 2);
  }
  return 1;
}

static void comic_view_drag_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t v; lv_indev_get_vect(indev, &v);
  if (v.y == 0) return;
  int maxs = g_comicSh - 216;
  if (maxs < 0) maxs = 0;
  g_comicLastDrag = millis();
  g_comicScroll -= v.y;
  if (g_comicScroll < 0) g_comicScroll = 0;
  if (g_comicScroll > maxs) g_comicScroll = maxs;
  lv_obj_set_y(comic_img, g_comicSh / 2 - lv_obj_get_height(comic_img) / 2 - g_comicScroll);
}

static void showComicPage();

static void comic_prev_page_cb(lv_event_t *e) { if (millis() - g_comicLastDrag < 400) return; if (g_comicPage > 0) { g_comicPage--; showComicPage(); } }
static void comic_next_page_cb(lv_event_t *e) { if (millis() - g_comicLastDrag < 400) return; if (g_comicPage < (int)g_comicPages.size() - 1) { g_comicPage++; showComicPage(); } }
static void comic_reader_exit_cb(lv_event_t *e) { build_comiclist(); lv_scr_load(scr_comiclist); }

static void build_comic_reader_screen() {
  if (scr_comicreader) { purge_status(scr_comicreader); lv_obj_del(scr_comicreader); scr_comicreader = NULL; }
  scr_comicreader = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_comicreader, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_comicreader, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_comicreader);
  mk_nav_btn(scr_comicreader, 2, 22, 70, 28, true, "上一页", comic_prev_page_cb);
  mk_nav_btn(scr_comicreader, 168, 22, 70, 28, false, "下一页", comic_next_page_cb);
  lbl_comicpage = mk_label(scr_comicreader, "", &font_multi16, 0xFFFFFF, 72, 26);
  lv_obj_set_width(lbl_comicpage, 96);
  lv_obj_set_style_text_align(lbl_comicpage, LV_TEXT_ALIGN_CENTER, 0);

  comic_view = lv_obj_create(scr_comicreader);
  lv_obj_set_pos(comic_view, 0, 52);
  lv_obj_set_size(comic_view, 240, 216);
  lv_obj_set_style_pad_all(comic_view, 0, 0);
  lv_obj_set_style_border_width(comic_view, 0, 0);
  lv_obj_set_style_radius(comic_view, 0, 0);
  lv_obj_set_style_bg_opa(comic_view, 0, 0);
  lv_obj_clear_flag(comic_view, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(comic_view, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(comic_view, comic_view_drag_cb, LV_EVENT_PRESSING, NULL);
  comic_img = lv_img_create(comic_view);

  mk_fmt_btn(scr_comicreader, 4, 272, 50, 36, 0x26313E, "退出", comic_reader_exit_cb);
  slider_comic = lv_slider_create(scr_comicreader);
  lv_obj_set_size(slider_comic, 84, 10);
  lv_obj_set_pos(slider_comic, 62, 286);
  lv_slider_set_range(slider_comic, 0, 100);
  lv_slider_set_value(slider_comic, g_manualLevel * 100 / 255, LV_ANIM_OFF);
  lv_obj_add_event_cb(slider_comic, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
  mk_fmt_btn(scr_comicreader, 178, 272, 58, 36, 0x26313E, "设置", reader_settings_cb);
}

static void showComicPage() {
  if (g_comicPages.empty()) return;
  char pb[32]; snprintf(pb, sizeof(pb), "第 %d / %d 页", g_comicPage + 1, (int)g_comicPages.size());
  lv_label_set_text(lbl_comicpage, pb);
  String path = g_comicPages[g_comicPage];
  uint16_t w = 0, h = 0;
  if (!jpgSizeFromSd(path, &w, &h) || w == 0 || h == 0) { w = 240; h = 320; }
  uint8_t sc = 1;
  if (g_comicBuf) { free(g_comicBuf); g_comicBuf = NULL; }
  int cw = w, chh = h;
  g_comicBuf = (uint16_t *)malloc((size_t)cw * chh * 2);
  if (!g_comicBuf) {
    while (sc < 8 && (w / sc > 240 || h / sc > 216)) sc *= 2;
    cw = w / sc; chh = h / sc;
    g_comicBuf = (uint16_t *)malloc((size_t)cw * chh * 2);
  }
  if (!g_comicBuf) { Serial.println("comic buf malloc fail"); return; }
  Serial.print("comic heap="); Serial.println(ESP.getFreeHeap());
  g_cbufW = cw; g_cbufH = chh;
  TJpgDec.setCallback(comicBufOut);
  TJpgDec.setJpgScale(sc);
  TJpgDec.drawSdJpg(0, 0, path);

  int z = (int)(256.0f * 240.0f / cw);
  if (z < 32) z = 32;
  g_comicDsc.header.always_zero = 0;
  g_comicDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  g_comicDsc.header.w = cw;
  g_comicDsc.header.h = chh;
  g_comicDsc.data_size = cw * chh * 2;
  g_comicDsc.data = (const uint8_t *)g_comicBuf;
  lv_img_set_src(comic_img, &g_comicDsc);
  lv_img_set_zoom(comic_img, z);
  g_comicSh = (int)((long)chh * z / 256);
  g_comicScroll = 0;
  lv_obj_set_pos(comic_img, (240 - cw) / 2, g_comicSh / 2 - chh / 2);
  Serial.print("comic show "); Serial.print(path); Serial.print(" w="); Serial.print(w); Serial.print(" h="); Serial.print(h);
  Serial.print(" sc="); Serial.print(sc); Serial.print(" zoom="); Serial.println(z);
}

static void openComic(int i) {
  if (i < 0 || i >= (int)g_comics.size()) return;
  g_comicIdx = i;
  g_comicPages.clear();
  File d = SD.open(g_comics[i].path);
  if (d) {
    File f = d.openNextFile();
    while (f) {
      if (!f.isDirectory() && isImgFile(f.name())) g_comicPages.push_back(String(f.name()));
      f.close();
      f = d.openNextFile();
    }
    d.close();
  }
  std::sort(g_comicPages.begin(), g_comicPages.end());
  g_comicPage = 0;
  if (g_comicPages.empty()) return;
  build_comic_reader_screen();
  showComicPage();
  lv_scr_load(scr_comicreader);
}

static bool jpgSizeFromSd(const String &path, uint16_t *ow, uint16_t *oh) {
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  f.seek(2);
  while (f.available()) {
    int c = f.read();
    if (c != 0xFF) continue;
    int m = f.read();
    while (m == 0xFF && f.available()) m = f.read();
    if (m == 0xD8 || (m >= 0xD0 && m <= 0xD7)) continue;
    if (m == 0xD9) break;
    if (m == 0x01) continue;
    int hi = f.read(), lo = f.read();
    if (hi < 0 || lo < 0) break;
    int len = (hi << 8) | lo;
    if (m >= 0xC0 && m <= 0xC3) {
      f.read();
      int h1 = f.read(), h2 = f.read(), w1 = f.read(), w2 = f.read();
      *oh = (h1 << 8) | h2;
      *ow = (w1 << 8) | w2;
      f.close();
      return true;
    }
    f.seek(f.position() + len - 2);
  }
  f.close();
  return false;
}

static void drawComicPage() {
  if (g_comicPages.empty()) return;
  String path = g_comicPages[g_comicPage];
  uint16_t w = 0, h = 0;
  bool ok = jpgSizeFromSd(path, &w, &h);
  uint8_t scale = 1;
  if (!ok || w == 0 || h == 0) { w = 240; h = 320; }
  while (scale < 8 && (w / scale > 240 || h / scale > 320)) scale *= 2;
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);
  TJpgDec.setJpgScale(scale);
  int sw = w / scale, sh = h / scale;
  int dx = (240 - sw) / 2, dy = (320 - sh) / 2;
  Serial.print("comic ok="); Serial.print(ok); Serial.print(" w="); Serial.print(w); Serial.print(" h="); Serial.print(h); Serial.print(" scale="); Serial.print(scale); Serial.print(" dx="); Serial.print(dx); Serial.print(" dy="); Serial.println(dy);
  TJpgDec.drawSdJpg(dx, dy, path);
  char b[24]; snprintf(b, sizeof(b), "%d / %d", g_comicPage + 1, (int)g_comicPages.size());
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(BC_DATUM);
  tft.drawString(b, 120, 318);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("<", 4, 2);
  tft.setTextDatum(TL_DATUM);
}

static void comicNext() { if (g_comicPage < (int)g_comicPages.size() - 1) { g_comicPage++; drawComicPage(); } }
static void comicPrev() { if (g_comicPage > 0) { g_comicPage--; drawComicPage(); } }
static void exitComic() { g_comicMode = false; if (scr_comiclist) { lv_scr_load(scr_comiclist); lv_obj_invalidate(lv_scr_act()); } }

static void comicTouchLoop() {
  if (touch.Pressed()) {
    if (!g_comicTouched) {
      g_comicTouched = true;
      int px = 239 - (int)touch.Y();
      int py = (int)touch.X();
      if (py < 26) {
        if (px < 60) { exitComic(); return; }
        else if (px > 180) { comicNext(); return; }
      } else if (px < 120) comicPrev(); else comicNext();
    }
  } else g_comicTouched = false;
}

static void comic_row_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  openComic(i);
}
static void comic_exit_cb(lv_event_t *e) { lv_scr_load(scr_home); }

static void build_comiclist() {
  if (scr_comiclist) { purge_status(scr_comiclist); lv_obj_del(scr_comiclist); scr_comiclist = NULL; }
  scr_comiclist = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_comiclist, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_comiclist, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_comiclist);
  mk_label(scr_comiclist, "漫画选择", &font_ui22, 0xFFFFFF, 68, 24);
  if (g_comics.empty()) {
    mk_label(scr_comiclist, "暂无漫画", &font_multi16, 0x9FB0C0, 80, 130);
    mk_label(scr_comiclist, "把jpg放进 /comics/名字/", &font_multi16, 0x9FB0C0, 20, 160);
  }
  int n = (int)g_comics.size(); if (n > 5) n = 5;
  for (int j = 0; j < n; j++) {
    lv_obj_t *btn = lv_btn_create(scr_comiclist);
    lv_obj_set_pos(btn, 4, 52 + j * 46);
    lv_obj_set_size(btn, 232, 42);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, comic_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)j);
    lv_obj_t *ic = lv_label_create(btn);
    lv_label_set_text(ic, LV_SYMBOL_IMAGE);
    lv_obj_set_style_text_color(ic, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(ic, 10, 8);
    lv_obj_t *nm = lv_label_create(btn);
    lv_label_set_text(nm, g_comics[j].name.c_str());
    lv_obj_set_style_text_font(nm, &font_multi16, 0);
    lv_obj_set_style_text_color(nm, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(nm, 40, 3);
    lv_obj_set_width(nm, 150);
    lv_label_set_long_mode(nm, LV_LABEL_LONG_CLIP);
    char sub[32]; snprintf(sub, sizeof(sub), "共 %d 页", g_comics[j].pages);
    lv_obj_t *sj = lv_label_create(btn);
    lv_label_set_text(sj, sub);
    lv_obj_set_style_text_font(sj, &font_multi16, 0);
    lv_obj_set_style_text_color(sj, lv_color_hex(0x9FB0C0), 0);
    lv_obj_set_pos(sj, 40, 21);
    lv_obj_t *ar = lv_label_create(btn);
    lv_label_set_text(ar, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(ar, lv_color_hex(0x9FB0C0), 0);
    lv_obj_set_pos(ar, 206, 14);
  }
  mk_fmt_btn(scr_comiclist, 4, 290, 70, 26, 0x26313E, "退出", comic_exit_cb);
}


static void sleep_sel_open_cb(lv_event_t *e) { build_sleepsel(); lv_scr_load(scr_sleepsel); }
static void sleepsel_back_cb(lv_event_t *e) { lv_scr_load(scr_settings); }
static void sleepsel_click_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  static const int opts[3] = {10, 30, 60};
  g_sleepSec = opts[i];
  g_prefs.begin("app", false); g_prefs.putInt("sleep", g_sleepSec); g_prefs.end();
  sleep_label_update();
  g_lastAct = millis();
  Serial.print("sleep timeout="); Serial.println(g_sleepSec);
  lv_scr_load(scr_settings);
}
static void build_sleepsel() {
  if (scr_sleepsel) { purge_status(scr_sleepsel); lv_obj_del(scr_sleepsel); scr_sleepsel = NULL; }
  scr_sleepsel = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_sleepsel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_sleepsel, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_sleepsel);
  mk_label(scr_sleepsel, "定时息屏", &font_ui22, 0xFFFFFF, 76, 24);
  lv_obj_t *back = mk_label(scr_sleepsel, LV_SYMBOL_LEFT, NULL, 0xFFFFFF, 8, 30);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, sleepsel_back_cb, LV_EVENT_CLICKED, NULL);
  static const int opts[3] = {10, 30, 60};
  const char *txt[3] = {"10秒", "30秒", "1分钟"};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *b = lv_btn_create(scr_sleepsel);
    lv_obj_set_pos(b, 4, 62 + i * 48);
    lv_obj_set_size(b, 232, 42);
    bool cur = (g_sleepSec == opts[i]);
    lv_obj_set_style_bg_color(b, cur ? lv_color_hex(0x22384E) : lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x3FA9FF), 0);
    lv_obj_set_style_border_width(b, cur ? 2 : 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, sleepsel_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt[i]);
    lv_obj_set_style_text_font(l, &font_multi16, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(l, 14, 10);
    lv_obj_t *mk = lv_label_create(b);
    lv_label_set_text(mk, cur ? LV_SYMBOL_OK : LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(mk, lv_color_hex(0xE8E8E8), 0);
    lv_obj_set_pos(mk, 206, 12);
  }
  mk_fmt_btn(scr_sleepsel, 4, 290, 70, 26, 0x26313E, "退出", sleepsel_back_cb);
}

static bool sd_try_mount() {
  bool ok = SD.begin(5, SPI, 1000000);
  if (!ok) { delay(10); ok = SD.begin(5, SPI, 1000000); }
  if (ok) return true;
  uint8_t pd = sdcard_init(5, &SPI, 1000000);
  if (pd != 0xFF) sdcard_uninit(pd);
  return false;
}

static void sd_scan_novels() {
  g_pathCount = 0;
  File root = SD.open("/novels");
  if (!root) return;
  File f = root.openNextFile();
  while (f && g_pathCount < 20) {
    String nm = f.name();
    String lower = nm; lower.toLowerCase();
    if (!f.isDirectory() && lower.endsWith(".txt")) {
      String p = nm;
      if (!p.startsWith("/")) p = "/" + p;
      g_paths[g_pathCount++] = p;
      Serial.print("txt: "); Serial.println(p);
    }
    f.close();
    f = root.openNextFile();
  }
  root.close();
}

static void sd_on_mounted() {
  g_sdOk = true;
  SD.mkdir("/novels"); SD.mkdir("/comics"); SD.mkdir("/music");
  sd_scan_novels();
  if (SD.exists("/novels/hutao.txt")) { File hf = SD.open("/novels/hutao.txt"); int hs = hf ? hf.size() : -1; if (hf) hf.close(); if (hs == (int)strlen(HUTAO_TEXT)) SD.remove("/novels/hutao.txt"); }
  if (!SD.exists("/.sdchk")) { File sf = SD.open("/.sdchk", FILE_WRITE); if (sf) { sf.print("ok"); sf.close(); } }
  g_sampleOnly = false;
  Serial.println("SD mounted (hot)");
  sd_warn_hide();
}

static void sd_warn_hide() { if (sd_warnbox) { lv_obj_del(sd_warnbox); sd_warnbox = NULL; } }
static void sd_warn_close_cb(lv_event_t *e) { sd_warn_hide(); }

static void sd_warn_show() {
  if (sd_warnbox) return;
  Serial.println("sd_warn_show");
  sd_warnbox = lv_obj_create(lv_layer_top());
  lv_obj_set_size(sd_warnbox, 240, 320);
  lv_obj_set_pos(sd_warnbox, 0, 0);
  lv_obj_set_style_radius(sd_warnbox, 0, 0);
  lv_obj_set_style_bg_color(sd_warnbox, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(sd_warnbox, LV_OPA_60, 0);
  lv_obj_set_style_border_width(sd_warnbox, 0, 0);
  lv_obj_set_style_pad_all(sd_warnbox, 0, 0);
  lv_obj_clear_flag(sd_warnbox, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(sd_warnbox, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t *panel = lv_obj_create(sd_warnbox);
  lv_obj_set_size(panel, 210, 118);
  lv_obj_set_pos(panel, 15, 101);
  lv_obj_set_style_radius(panel, 12, 0);
  lv_obj_set_style_bg_color(panel, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(panel, lv_color_hex(0x3FA9FF), 0);
  lv_obj_set_style_border_width(panel, 2, 0);
  lv_obj_set_style_pad_all(panel, 0, 0);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  mk_label(panel, "未检测出TF卡", &font_multi16, 0xFFFFFF, 16, 8);
  mk_label(panel, "请插入TF卡", &font_multi16, 0x9FB0C0, 16, 32);
  mk_fmt_btn(panel, 60, 64, 90, 30, 0x2F9BFF, "知道了", sd_warn_close_cb);
}


/* ---------- drawing screen ---------- */
static lv_obj_t *scr_draw = NULL;
static bool inDrawScreen() { return scr_draw && lv_scr_act() == scr_draw; }
static lv_obj_t *cv_draw = NULL;
static uint16_t *g_drawBuf = NULL;
static uint32_t g_drawCol = 0xFFFFFF;
static int g_drawLastX = -1, g_drawLastY = -1;
static lv_obj_t *lbl_drawmsg = NULL;
static int g_drawH = 160;

static void draw_line_seg(int x0, int y0, int x1, int y1) {
  lv_point_t pts[2];
  pts[0].x = x0; pts[0].y = y0;
  pts[1].x = x1; pts[1].y = y1;
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = lv_color_hex(g_drawCol);
  dsc.width = 3;
  dsc.opa = LV_OPA_COVER;
  lv_canvas_draw_line(cv_draw, pts, 2, &dsc);
}

static void draw_press_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int x = pt.x, y = pt.y - 52;
  if (x < 0) x = 0; if (x >= 240) x = 239;
  if (y < 0) y = 0; if (y >= g_drawH) y = g_drawH - 1;
  g_drawLastX = x; g_drawLastY = y;
  draw_line_seg(x, y, x, y);
}

static void draw_press_move_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int x = pt.x, y = pt.y - 52;
  if (x < 0) x = 0; if (x >= 240) x = 239;
  if (y < 0) y = 0; if (y >= g_drawH) y = g_drawH - 1;
  if (g_drawLastX >= 0) draw_line_seg(g_drawLastX, g_drawLastY, x, y);
  g_drawLastX = x; g_drawLastY = y;
}

static void draw_release_cb(lv_event_t *e) { g_drawLastX = -1; g_drawLastY = -1; }

static void draw_clear_cb(lv_event_t *e) {
  if (cv_draw) lv_canvas_fill_bg(cv_draw, lv_color_hex(0x101820), LV_OPA_COVER);
}

static void draw_color_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  static const uint32_t cols[5] = {0xFFFFFF, 0xFF5050, 0x50FF70, 0x50A8FF, 0xFFD040};
  if (i >= 0 && i < 5) g_drawCol = cols[i];
}

static int draw_save() {
  if (!g_drawBuf) return 0;
  SD.mkdir("/drawings");
  char name[48];
  int idx = 1;
  for (; idx < 1000; idx++) {
    snprintf(name, sizeof(name), "/drawings/draw_%03d.bmp", idx);
    if (!SD.exists(name)) break;
  }
  File f = SD.open(name, FILE_WRITE);
  if (!f) return 0;
  const int W = 240, H = g_drawH;
  const int rowBytes = W * 3;
  uint32_t sz = 54 + rowBytes * H;
  uint8_t hd[54]; memset(hd, 0, 54);
  hd[0] = 'B'; hd[1] = 'M';
  memcpy(hd + 2, &sz, 4);
  uint32_t v54 = 54; memcpy(hd + 10, &v54, 4);
  uint32_t v40 = 40; memcpy(hd + 14, &v40, 4);
  int32_t ww = W; memcpy(hd + 18, &ww, 4);
  int32_t hh = H; memcpy(hd + 22, &hh, 4);
  uint16_t p1 = 1, p2 = 24; memcpy(hd + 26, &p1, 2); memcpy(hd + 28, &p2, 2);
  uint32_t isz = rowBytes * H; memcpy(hd + 34, &isz, 4);
  f.write(hd, 54);
  uint8_t row[240 * 3];
  for (int y = H - 1; y >= 0; y--) {
    for (int x = 0; x < W; x++) {
      uint16_t px = g_drawBuf[y * W + x];
      uint8_t r = ((px >> 11) & 0x1F) << 3;
      uint8_t g = ((px >> 5) & 0x3F) << 2;
      uint8_t b = (px & 0x1F) << 3;
      row[x * 3] = b; row[x * 3 + 1] = g; row[x * 3 + 2] = r;
    }
    f.write(row, rowBytes);
  }
  f.close();
  if (lbl_drawmsg) {
    char m[80]; snprintf(m, sizeof(m), "已保存 %s", name);
    lv_label_set_text(lbl_drawmsg, m);
  }
  Serial.print("draw saved "); Serial.println(name);
  return 1;
}

static void draw_save_cb(lv_event_t *e) { if (draw_save()) { } }

static void draw_cleanup_async(void *p) {
  if (scr_draw) { purge_status(scr_draw); lv_obj_del(scr_draw); scr_draw = NULL; cv_draw = NULL; lbl_drawmsg = NULL; }
  if (g_drawBuf) { free(g_drawBuf); g_drawBuf = NULL; }
}

static void draw_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_home);
  lv_async_call(draw_cleanup_async, NULL);
}

static bool build_draw_screen() {
  Serial.print("draw build heap="); Serial.println(ESP.getFreeHeap());
  if (scr_draw) { purge_status(scr_draw); lv_obj_del(scr_draw); scr_draw = NULL; }
  if (g_drawBuf) { free(g_drawBuf); g_drawBuf = NULL; }
  int mh = ESP.getMaxAllocHeap();
  Serial.print("maxalloc="); Serial.println(mh);
  g_drawH = 160;
  while (g_drawH > 60 && (long)240 * g_drawH * 2 > (long)mh - 2000) g_drawH -= 10;
  g_drawBuf = (uint16_t *)malloc(240 * g_drawH * 2);
  while (!g_drawBuf && g_drawH > 40) { g_drawH -= 10; g_drawBuf = (uint16_t *)malloc(240 * g_drawH * 2); }
  if (!g_drawBuf) { Serial.print("draw malloc FAIL heap="); Serial.println(ESP.getFreeHeap()); return false; }
  Serial.print("draw malloc ok h="); Serial.println(g_drawH);

  scr_draw = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_draw, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_draw, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_draw);
  mk_fmt_btn(scr_draw, 2, 22, 56, 26, 0x2F9BFF, "返回", draw_exit_cb);
  mk_label(scr_draw, "画图", &font_ui22, 0xFFFFFF, 96, 24);
  mk_fmt_btn(scr_draw, 178, 22, 60, 26, 0x2F9BFF, "保存", draw_save_cb);

  cv_draw = lv_canvas_create(scr_draw);
  lv_canvas_set_buffer(cv_draw, g_drawBuf, 240, g_drawH, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(cv_draw, 0, 52);
  lv_canvas_fill_bg(cv_draw, lv_color_hex(0x101820), LV_OPA_COVER);
  lv_obj_add_flag(cv_draw, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(cv_draw, draw_press_cb, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(cv_draw, draw_press_move_cb, LV_EVENT_PRESSING, NULL);
  lv_obj_add_event_cb(cv_draw, draw_release_cb, LV_EVENT_RELEASED, NULL);

  static const uint32_t cols[5] = {0xFFFFFF, 0xFF5050, 0x50FF70, 0x50A8FF, 0xFFD040};
  for (int i = 0; i < 5; i++) {
    lv_obj_t *b = lv_btn_create(scr_draw);
    lv_obj_set_pos(b, 4 + i * 24, 258);
    lv_obj_set_size(b, 22, 22);
    lv_obj_set_style_radius(b, 13, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(cols[i]), 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, draw_color_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  mk_fmt_btn(scr_draw, 126, 258, 50, 26, 0x26313E, "清空", draw_clear_cb);
  mk_fmt_btn(scr_draw, 180, 258, 56, 26, 0x26313E, "画作", draw_gallery_cb);
  lbl_drawmsg = mk_label(scr_draw, "", &font_multi16, 0x9FB0C0, 4, 292);
  lv_obj_set_width(lbl_drawmsg, 232);
  lv_obj_set_style_text_align(lbl_drawmsg, LV_TEXT_ALIGN_CENTER, 0);

  g_drawLastX = -1; g_drawLastY = -1;
  return true;
}

static void home_draw_cb(lv_event_t *e) {
  Serial.println("home_draw_cb");
  if (build_draw_screen()) lv_scr_load(scr_draw);
}


/* ---------- snake ---------- */
static lv_obj_t *scr_snake = NULL;
static lv_obj_t *snake_cv = NULL;
static uint16_t *g_snBuf = NULL;
static lv_obj_t *lbl_snScore = NULL;
static lv_obj_t *lbl_snMsg = NULL;
static lv_obj_t *lbl_snHigh = NULL;
static int g_snHigh = 0;
static bool g_snOn = false;
static int g_snX[64], g_snY[64], g_snLen = 3, g_snDir = 1, g_snScore = 0, g_snFoodX = 0, g_snFoodY = 0;
static unsigned long g_snLast = 0;

static void snake_draw() {
  if (!snake_cv) return;
  lv_canvas_fill_bg(snake_cv, lv_color_hex(0x101820), LV_OPA_COVER);
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.radius = 0;
  dsc.border_width = 0;
  dsc.bg_opa = LV_OPA_COVER;
  dsc.bg_color = lv_color_hex(0xFF6060);
  lv_canvas_draw_rect(snake_cv, g_snFoodX * 5, g_snFoodY * 5, 4, 4, &dsc);
  dsc.bg_color = lv_color_hex(0x60FF80);
  for (int i = 0; i < g_snLen; i++) lv_canvas_draw_rect(snake_cv, g_snX[i] * 5, g_snY[i] * 5, 4, 4, &dsc);
}

static void snake_ui_sync() {
  if (lbl_snScore) { char b[32]; snprintf(b, sizeof(b), "分数 %d", g_snScore); lv_label_set_text(lbl_snScore, b); }
  if (lbl_snHigh) { char b[32]; snprintf(b, sizeof(b), "最高纪录 %d", g_snHigh); lv_label_set_text(lbl_snHigh, b); }
}

static void snake_newfood() {
  for (;;) {
    int x = random(24), y = random(20);
    bool ok = true;
    for (int i = 0; i < g_snLen; i++) if (g_snX[i] == x && g_snY[i] == y) { ok = false; break; }
    if (ok) { g_snFoodX = x; g_snFoodY = y; break; }
  }
}

static void snake_gameover() {
  g_snOn = false;
  bool rec = (g_snScore > g_snHigh);
  if (rec) {
    g_snHigh = g_snScore;
    g_prefs.begin("app", false); g_prefs.putInt("snake_hi", g_snHigh); g_prefs.end();
  }
  snake_ui_sync();
  if (lbl_snMsg) {
    char m[64];
    if (rec) snprintf(m, sizeof(m), "新纪录！%d 分 点重玩再来", g_snScore);
    else snprintf(m, sizeof(m), "游戏结束！%d 分 点重玩再来", g_snScore);
    lv_label_set_text(lbl_snMsg, m);
    lv_obj_clear_flag(lbl_snMsg, LV_OBJ_FLAG_HIDDEN);
  }
}

static void snake_reset() {
  g_snLen = 3; g_snDir = 1; g_snScore = 0;
  g_snX[0] = 5; g_snY[0] = 10;
  g_snX[1] = 4; g_snY[1] = 10;
  g_snX[2] = 3; g_snY[2] = 10;
  snake_newfood();
  g_snOn = true; g_snLast = millis();
  if (lbl_snMsg) lv_obj_add_flag(lbl_snMsg, LV_OBJ_FLAG_HIDDEN);
  snake_ui_sync();
  snake_draw();
}

static void snake_step() {
  if (!g_snOn) return;
  int dx = 0, dy = 0;
  if (g_snDir == 0) dy = -1; else if (g_snDir == 1) dx = 1; else if (g_snDir == 2) dy = 1; else dx = -1;
  int nx = g_snX[0] + dx, ny = g_snY[0] + dy;
  if (nx < 0 || nx >= 24 || ny < 0 || ny >= 20) { snake_gameover(); return; }
  for (int i = 0; i < g_snLen; i++) if (g_snX[i] == nx && g_snY[i] == ny) { snake_gameover(); return; }
  bool eat = (nx == g_snFoodX && ny == g_snFoodY);
  int tx = g_snX[g_snLen - 1], ty = g_snY[g_snLen - 1];
  for (int i = g_snLen - 1; i > 0; i--) { g_snX[i] = g_snX[i - 1]; g_snY[i] = g_snY[i - 1]; }
  g_snX[0] = nx; g_snY[0] = ny;
  if (eat) {
    if (g_snLen < 64) { g_snX[g_snLen] = tx; g_snY[g_snLen] = ty; g_snLen++; }
    g_snScore++;
    snake_newfood();
    snake_ui_sync();
  }
  snake_draw();
}

static void snake_set_dir(int d) {
  if (d == g_snDir) return;
  if ((d + 2) % 4 == g_snDir) return;
  g_snDir = d;
}

static void snake_arrow_cb(lv_event_t *e) {
  int d = (int)(intptr_t)lv_event_get_user_data(e);
  snake_set_dir(d);
}

static void snake_restart_cb(lv_event_t *e) { snake_reset(); }

static void snake_exit_cb(lv_event_t *e) {
  g_snOn = false; lv_scr_load(scr_games);
  purge_status(scr_snake); lv_obj_del(scr_snake); scr_snake = NULL;
  snake_cv = NULL; lbl_snScore = NULL; lbl_snMsg = NULL; lbl_snHigh = NULL;
  free(g_snBuf); g_snBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_snake_screen() {
  if (scr_snake) return;
  g_snBuf = (uint16_t *)malloc(120 * 100 * 2);
  if (!g_snBuf) { Serial.println("snake malloc FAIL"); return; }
  scr_snake = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_snake, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_snake, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_snake);
  mk_fmt_btn(scr_snake, 2, 22, 56, 26, 0x2F9BFF, "返回", snake_exit_cb);
  mk_label(scr_snake, "贪吃蛇", &font_ui22, 0xFFFFFF, 78, 24);
  lbl_snScore = mk_label(scr_snake, "分数 0", &font_multi16, 0x9FB0C0, 168, 27);

  snake_cv = lv_canvas_create(scr_snake);
  lv_canvas_set_buffer(snake_cv, g_snBuf, 120, 100, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(snake_cv, 60, 102);
  lv_img_set_zoom(snake_cv, 512);
  lv_canvas_fill_bg(snake_cv, lv_color_hex(0x101820), LV_OPA_COVER);

  for (int k = 0; k < 4; k++) {
    static const char *syms[4] = {LV_SYMBOL_UP, LV_SYMBOL_RIGHT, LV_SYMBOL_DOWN, LV_SYMBOL_LEFT};
    int bx = (k == 1) ? 144 : (k == 3 ? 50 : 97);
    int by = (k == 0) ? 254 : 278;
    lv_obj_t *b = lv_btn_create(scr_snake);
    lv_obj_set_pos(b, bx, by);
    lv_obj_set_size(b, 44, 22);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(b, 6, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, snake_arrow_cb, LV_EVENT_CLICKED, (void *)(intptr_t)k);
    lv_obj_t *al = lv_label_create(b);
    lv_label_set_text(al, syms[k]);
    lv_obj_center(al);
  }
  mk_fmt_btn(scr_snake, 190, 258, 46, 26, 0x26313E, "重玩", snake_restart_cb);

  g_prefs.begin("app", true); g_snHigh = g_prefs.getInt("snake_hi", 0); g_prefs.end();
  lbl_snHigh = mk_label(scr_snake, "", &font_multi16, 0x9FB0C0, 4, 300);
  lbl_snMsg = mk_label(scr_snake, "", &font_multi16, 0xFFD040, 20, 140);
  lv_obj_set_width(lbl_snMsg, 200);
  lv_obj_set_style_text_align(lbl_snMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_snMsg, LV_OBJ_FLAG_HIDDEN);
}

static void home_snake_cb(lv_event_t *e) {
  if (!scr_snake) build_snake_screen();
  if (scr_snake) { snake_reset(); lv_scr_load(scr_snake); }
}



/* ---------- games menu (游戏) ---------- */
static void home_games_cb(lv_event_t *e) { lv_scr_load(scr_games); }
static void games_back_cb(lv_event_t *e) { lv_scr_load(scr_home); }

static lv_obj_t *game_menu_tile(lv_obj_t *p, int x, int y, int w, int h, const char *title, uint32_t accent, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_border_color(b, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *bar = lv_obj_create(b);
  lv_obj_set_size(bar, 5, h - 12);
  lv_obj_set_pos(bar, 6, 6);
  lv_obj_set_style_radius(bar, 2, 0);
  lv_obj_set_style_bg_color(bar, lv_color_hex(accent), 0);
  lv_obj_set_style_border_width(bar, 0, 0);
  lv_obj_set_style_pad_all(bar, 0, 0);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  mk_label(b, title, &font_multi16, 0xFFFFFF, 18, (h - 16) / 2);
  return b;
}

static void build_games() {
  scr_games = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_games, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_games, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_games);
  mk_fmt_btn(scr_games, 2, 22, 56, 26, 0x2F9BFF, "返回", games_back_cb);
  mk_label(scr_games, "游戏", &font_ui22, 0xFFFFFF, 78, 24);

  int tx = 4, ty = 56, tw = 110, th = 46;
  game_menu_tile(scr_games, tx, ty, tw, th, "贪吃蛇", 0x60FF80, home_snake_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty, tw, th, "五子棋", 0xFFD040, home_gomoku_cb);
  game_menu_tile(scr_games, tx, ty + 52, tw, th, "扫雷", 0xFF6060, home_mines_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 52, tw, th, "2048", 0x4CC9F0, home_2048_cb);
  game_menu_tile(scr_games, tx, ty + 104, tw, th, "俄罗斯方块", 0xB388FF, home_tetris_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 104, tw, th, "打砖块", 0xFF8C42, home_breakout_cb);
  game_menu_tile(scr_games, tx, ty + 156, tw, th, "推箱子", 0x4CD964, home_sokoban_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 156, tw, th, "井字棋", 0x4CC9F0, home_ttt_cb);
  game_menu_tile(scr_games, tx, ty + 208, tw, th, "记忆翻牌", 0x4CD964, home_mm_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 208, tw, th, "华容道", 0xFF8C42, home_kl_cb);
}

/* ---------- gomoku (五子棋) ---------- */
#define GOMOKU_N 11
#define GOMOKU_PX (GOMOKU_N * 10)
static lv_obj_t *scr_gm = NULL;
static lv_obj_t *gm_cv = NULL;
static uint16_t *g_gmBuf = NULL;
static lv_obj_t *lbl_gmStatus = NULL;
static lv_obj_t *lbl_gmMode = NULL;
static int8_t g_gmB[GOMOKU_N * GOMOKU_N];
static int8_t g_gmTurn = 1;
static bool g_gmOver = false;
static int g_gmMode = 0;
static int g_gmLast = -1;
static lv_timer_t *g_gmAiTimer = NULL;

static void gm_pixel(int x, int y, uint16_t c) {
  if (x < 0 || x >= GOMOKU_PX || y < 0 || y >= GOMOKU_PX) return;
  g_gmBuf[y * GOMOKU_PX + x] = c;
}

static void gm_disc(int cx, int cy, int r, uint16_t c) {
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r) gm_pixel(cx + dx, cy + dy, c);
}

static void gm_draw() {
  if (!gm_cv || !g_gmBuf) return;
  uint16_t bg = lv_color_hex(0xD9B36C).full;
  uint16_t ln = lv_color_hex(0x5A3A12).full;
  for (int i = 0; i < GOMOKU_PX * GOMOKU_PX; i++) g_gmBuf[i] = bg;
  for (int i = 0; i < GOMOKU_N; i++) {
    int p = 5 + i * 10;
    for (int k = 5; k <= 105; k++) { gm_pixel(k, p, ln); gm_pixel(p, k, ln); }
  }
  gm_disc(35, 35, 1, ln); gm_disc(75, 35, 1, ln);
  gm_disc(35, 75, 1, ln); gm_disc(75, 75, 1, ln); gm_disc(55, 55, 1, ln);
  for (int i = 0; i < GOMOKU_N * GOMOKU_N; i++) {
    if (!g_gmB[i]) continue;
    int cx = 5 + (i % GOMOKU_N) * 10, cy = 5 + (i / GOMOKU_N) * 10;
    if (g_gmB[i] == 1) gm_disc(cx, cy, 4, lv_color_hex(0x141414).full);
    else gm_disc(cx, cy, 4, lv_color_hex(0xF5F5F5).full);
  }
  if (g_gmLast >= 0 && g_gmB[g_gmLast])
    gm_disc(5 + (g_gmLast % GOMOKU_N) * 10, 5 + (g_gmLast / GOMOKU_N) * 10, 1, lv_color_hex(0xFF3030).full);
  lv_obj_invalidate(gm_cv);
}

static bool gm_win_at(int i, int who) {
  int x = i % GOMOKU_N, y = i / GOMOKU_N;
  static const int dx[4] = {1, 0, 1, 1};
  static const int dy[4] = {0, 1, 1, -1};
  for (int d = 0; d < 4; d++) {
    int c = 1;
    for (int s = -1; s <= 1; s += 2)
      for (int k = 1; k < GOMOKU_N; k++) {
        int nx = x + dx[d] * k * s, ny = y + dy[d] * k * s;
        if (nx < 0 || nx >= GOMOKU_N || ny < 0 || ny >= GOMOKU_N || g_gmB[ny * GOMOKU_N + nx] != who) break;
        c++;
      }
    if (c >= 5) return true;
  }
  return false;
}

static int gm_line_score(int x, int y, int dx, int dy, int col) {
  int cnt = 1, blocks = 0;
  for (int s = -1; s <= 1; s += 2) {
    for (int k = 1; k < 5; k++) {
      int nx = x + dx * k * s, ny = y + dy * k * s;
      if (nx < 0 || nx >= GOMOKU_N || ny < 0 || ny >= GOMOKU_N) { blocks++; break; }
      int v = g_gmB[ny * GOMOKU_N + nx];
      if (v == col) cnt++;
      else { if (v != 0) blocks++; break; }
    }
  }
  if (cnt >= 5) return 10000000;
  if (blocks == 0) return cnt == 4 ? 100000 : (cnt == 3 ? 10000 : (cnt == 2 ? 800 : 10));
  if (blocks == 1) return cnt == 4 ? 12000 : (cnt == 3 ? 1200 : (cnt == 2 ? 120 : 5));
  return 0;
}

static int gm_ai_pick() {
  static const int dx[4] = {1, 0, 1, 1};
  static const int dy[4] = {0, 1, 1, -1};
  int best = -1, bestScore = -1;
  for (int i = 0; i < GOMOKU_N * GOMOKU_N; i++) {
    if (g_gmB[i]) continue;
    int x = i % GOMOKU_N, y = i / GOMOKU_N;
    bool near = false;
    for (int yy = y - 2; yy <= y + 2 && !near; yy++)
      for (int xx = x - 2; xx <= x + 2; xx++)
        if (xx >= 0 && xx < GOMOKU_N && yy >= 0 && yy < GOMOKU_N && g_gmB[yy * GOMOKU_N + xx]) { near = true; break; }
    if (!near) continue;
    int a = 0, d = 0;
    for (int k = 0; k < 4; k++) {
      a += gm_line_score(x, y, dx[k], dy[k], 2);
      d += gm_line_score(x, y, dx[k], dy[k], 1);
    }
    int sc = a + d * 11 / 10;
    if (sc > bestScore) { bestScore = sc; best = i; }
  }
  if (best < 0) best = (GOMOKU_N * GOMOKU_N) / 2;
  return best;
}

static void gm_do_move(int i) {
  g_gmB[i] = g_gmTurn;
  g_gmLast = i;
  if (gm_win_at(i, g_gmTurn)) {
    g_gmOver = true;
    if (lbl_gmStatus) lv_label_set_text(lbl_gmStatus, g_gmTurn == 1 ? "黑棋胜！" : "白棋胜！");
    return;
  }
  int empties = 0;
  for (int k = 0; k < GOMOKU_N * GOMOKU_N; k++) if (!g_gmB[k]) empties++;
  if (empties == 0) {
    g_gmOver = true;
    if (lbl_gmStatus) lv_label_set_text(lbl_gmStatus, "平局");
    return;
  }
  g_gmTurn = 3 - g_gmTurn;
  if (lbl_gmStatus) lv_label_set_text(lbl_gmStatus, g_gmTurn == 1 ? "黑棋回合" : "白棋回合");
}

static void gm_ai_timer_cb(lv_timer_t *t) {
  g_gmAiTimer = NULL;
  if (g_gmMode != 1 || g_gmOver || g_gmTurn != 2) return;
  if (lv_scr_act() != scr_gm) return;
  int a = gm_ai_pick();
  if (a >= 0 && !g_gmB[a]) gm_do_move(a);
  gm_draw();
}

static void gm_user_click(int i) {
  if (g_gmOver || i < 0 || i >= GOMOKU_N * GOMOKU_N || g_gmB[i]) return;
  if (g_gmMode == 1 && g_gmTurn != 1) return;
  gm_do_move(i);
  if (!g_gmOver && g_gmMode == 1 && g_gmTurn == 2) {
    if (g_gmAiTimer) { lv_timer_del(g_gmAiTimer); g_gmAiTimer = NULL; }
    g_gmAiTimer = lv_timer_create(gm_ai_timer_cb, 500, NULL);
    lv_timer_set_repeat_count(g_gmAiTimer, 1);
  }
  gm_draw();
}

static void gm_reset() {
  if (g_gmAiTimer) { lv_timer_del(g_gmAiTimer); g_gmAiTimer = NULL; }
  memset(g_gmB, 0, sizeof(g_gmB));
  g_gmTurn = 1; g_gmOver = false; g_gmLast = -1;
  if (lbl_gmStatus) lv_label_set_text(lbl_gmStatus, "黑棋回合");
  if (lbl_gmMode) lv_label_set_text(lbl_gmMode, g_gmMode == 1 ? "模式:人机" : "模式:双人");
  gm_draw();
}

static void gm_click_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt;
  lv_indev_get_point(indev, &pt);
  int col = (pt.x - 10) / 20, row = (pt.y - 52) / 20;
  if (col < 0 || col >= GOMOKU_N || row < 0 || row >= GOMOKU_N) return;
  gm_user_click(row * GOMOKU_N + col);
}

static void gm_restart_cb(lv_event_t *e) { gm_reset(); }
static void gm_mode_cb(lv_event_t *e) { g_gmMode = 1 - g_gmMode; gm_reset(); }
static void gm_exit_cb(lv_event_t *e) {
  if (g_gmAiTimer) { lv_timer_del(g_gmAiTimer); g_gmAiTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_gm); lv_obj_del(scr_gm); scr_gm = NULL;
  gm_cv = NULL; lbl_gmStatus = NULL; lbl_gmMode = NULL;
  free(g_gmBuf); g_gmBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_gm_screen() {
  if (scr_gm) return;
  g_gmBuf = (uint16_t *)malloc(GOMOKU_PX * GOMOKU_PX * 2);
  if (!g_gmBuf) { Serial.println("gm malloc FAIL"); return; }
  scr_gm = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_gm, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_gm, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_gm);
  mk_fmt_btn(scr_gm, 2, 22, 56, 26, 0x2F9BFF, "返回", gm_exit_cb);
  mk_label(scr_gm, "五子棋", &font_ui22, 0xFFFFFF, 74, 24);
  mk_fmt_btn(scr_gm, 180, 22, 56, 26, 0x26313E, "重开", gm_restart_cb);

  gm_cv = lv_canvas_create(scr_gm);
  lv_canvas_set_buffer(gm_cv, g_gmBuf, GOMOKU_PX, GOMOKU_PX, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(gm_cv, 65, 107);   /* zoom pivot=center: 65+55=120, 107+55=162 -> 显示区 10..230 x 52..272 */
  lv_img_set_zoom(gm_cv, 512);
  lv_obj_t *ov = lv_obj_create(scr_gm);
  lv_obj_set_pos(ov, 10, 52);
  lv_obj_set_size(ov, 220, 220);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, gm_click_cb, LV_EVENT_CLICKED, NULL);

  lv_obj_t *bm = mk_fmt_btn(scr_gm, 2, 286, 110, 28, 0x26313E, "模式:双人", gm_mode_cb);
  lbl_gmMode = lv_obj_get_child(bm, 0);
  lbl_gmStatus = mk_label(scr_gm, "黑棋回合", &font_multi16, 0xFFD040, 118, 288);
}

static void home_gomoku_cb(lv_event_t *e) {
  if (!scr_gm) build_gm_screen();
  if (scr_gm) { gm_reset(); lv_scr_load(scr_gm); }
}

/* ---------- minesweeper (扫雷) ---------- */
#define MS_N 9
#define MS_MINES 10
#define MS_PX (MS_N * 10)
static lv_obj_t *scr_ms = NULL;
static lv_obj_t *ms_cv = NULL;
static uint16_t *g_msBuf = NULL;
static lv_obj_t *lbl_msStatus = NULL;
static lv_obj_t *lbl_msLeft = NULL;
static lv_obj_t *lbl_msFlag = NULL;
static uint8_t g_msMine[MS_N * MS_N];
static uint8_t g_msOpen[MS_N * MS_N];
static uint8_t g_msFlag[MS_N * MS_N];
static uint8_t g_msCnt[MS_N * MS_N];
static bool g_msOver = false;
static bool g_msInit = false;
static bool g_msFlagMode = false;
static int g_msFlags = 0;
static int g_msBoom = -1;

static const uint16_t MS_NUMCOL[9] = {0xFFFFFF, 0x6FA8FF, 0x60E060, 0xFF6060, 0xCF80FF, 0xFFC040, 0x40E0E0, 0xFFFFFF, 0xB0B0B0};
static const uint8_t MS_DIG[10][5] = {
  {0,0,0,0,0}, {2,2,2,2,2}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
  {7,4,7,1,7}, {7,4,7,5,7}, {7,1,1,1,1}, {7,5,7,5,7}, {7,5,7,1,7}
};

static void ms_pixel(int x, int y, uint16_t c) {
  if (x < 0 || x >= MS_PX || y < 0 || y >= MS_PX) return;
  g_msBuf[y * MS_PX + x] = c;
}
static void ms_fill(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) ms_pixel(x, y, c);
}
static void ms_disc(int cx, int cy, int r, uint16_t c) {
  for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++)
    if (dx * dx + dy * dy <= r * r) ms_pixel(cx + dx, cy + dy, c);
}

static void ms_draw() {
  if (!ms_cv || !g_msBuf) return;
  uint16_t opn = lv_color_hex(0x1E2B3A).full;
  uint16_t hid = lv_color_hex(0x46688C).full;
  uint16_t hi = lv_color_hex(0x7DA3C8).full;
  for (int i = 0; i < MS_PX * MS_PX; i++) g_msBuf[i] = opn;
  for (int r = 0; r < MS_N; r++) for (int c = 0; c < MS_N; c++) {
    int i = r * MS_N + c, x0 = c * 10, y0 = r * 10;
    if (!g_msOpen[i]) {
      ms_fill(x0 + 1, y0 + 1, 9, 9, hid);
      ms_fill(x0 + 1, y0 + 1, 9, 1, hi);
      ms_fill(x0 + 1, y0 + 1, 1, 9, hi);
      if (g_msFlag[i]) {
        ms_fill(x0 + 3, y0 + 2, 1, 6, 0xE0E0E0);
        ms_pixel(x0 + 4, y0 + 2, 0xFF5050); ms_pixel(x0 + 5, y0 + 2, 0xFF5050); ms_pixel(x0 + 6, y0 + 2, 0xFF5050);
        ms_pixel(x0 + 4, y0 + 3, 0xFF5050); ms_pixel(x0 + 5, y0 + 3, 0xFF5050);
        ms_pixel(x0 + 4, y0 + 4, 0xFF5050);
      }
    } else if (g_msMine[i]) {
      if (i == g_msBoom) ms_fill(x0 + 1, y0 + 1, 9, 9, 0xA03030);
      ms_disc(x0 + 5, y0 + 5, 3, 0x101010);
      ms_pixel(x0 + 5, y0 + 5, 0xB0B0B0);
    } else if (g_msCnt[i]) {
      const uint8_t *dg = MS_DIG[g_msCnt[i]];
      uint16_t col = lv_color_hex(MS_NUMCOL[g_msCnt[i]]).full;
      for (int yy = 0; yy < 5; yy++)
        for (int xx = 0; xx < 3; xx++)
          if ((dg[yy] >> (2 - xx)) & 1) ms_pixel(x0 + 4 + xx, y0 + 2 + yy, col);
    }
  }
  lv_obj_invalidate(ms_cv);
}

static int ms_neighbors(int i, int *out) {
  int x = i % MS_N, y = i / MS_N, n = 0;
  for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
    if (!dx && !dy) continue;
    int nx = x + dx, ny = y + dy;
    if (nx < 0 || nx >= MS_N || ny < 0 || ny >= MS_N) continue;
    out[n++] = ny * MS_N + nx;
  }
  return n;
}

static void ms_place_mines(int safe) {
  memset(g_msMine, 0, sizeof(g_msMine));
  int nb[8]; int nn = ms_neighbors(safe, nb);
  int placed = 0;
  while (placed < MS_MINES) {
    int i = random(MS_N * MS_N);
    if (i == safe || g_msMine[i]) continue;
    bool bad = false;
    for (int k = 0; k < nn; k++) if (nb[k] == i) { bad = true; break; }
    if (bad) continue;
    g_msMine[i] = 1; placed++;
  }
  for (int i = 0; i < MS_N * MS_N; i++) {
    int n = ms_neighbors(i, nb), cnt = 0;
    for (int k = 0; k < n; k++) if (g_msMine[nb[k]]) cnt++;
    g_msCnt[i] = cnt;
  }
  g_msInit = true;
  g_msBoom = -1;
}

static void ms_update() {
  if (lbl_msLeft) { char b[32]; snprintf(b, sizeof(b), "剩雷 %d", MS_MINES - g_msFlags); lv_label_set_text(lbl_msLeft, b); }
  if (lbl_msFlag) lv_label_set_text(lbl_msFlag, g_msFlagMode ? "标记:开" : "标记:关");
}

static void ms_reveal(int i) {
  if (g_msOver || g_msOpen[i] || g_msFlag[i]) return;
  if (!g_msInit) ms_place_mines(i);
  if (g_msMine[i]) {
    g_msOver = true; g_msBoom = i;
    for (int k = 0; k < MS_N * MS_N; k++) if (g_msMine[k]) g_msOpen[k] = 1;
    if (lbl_msStatus) lv_label_set_text(lbl_msStatus, "踩雷了！点重开再来");
    ms_draw(); ms_update();
    return;
  }
  static int q[MS_N * MS_N];
  int tail = 0;
  g_msOpen[i] = 1; q[tail++] = i;
  for (int h = 0; h < tail; h++) {
    int c = q[h];
    if (g_msCnt[c] != 0) continue;
    int nb[8]; int n = ms_neighbors(c, nb);
    for (int k = 0; k < n; k++) if (!g_msOpen[nb[k]] && !g_msFlag[nb[k]] && !g_msMine[nb[k]]) { g_msOpen[nb[k]] = 1; q[tail++] = nb[k]; }
  }
  int opened = 0;
  for (int k = 0; k < MS_N * MS_N; k++) if (g_msOpen[k]) opened++;
  if (opened == MS_N * MS_N - MS_MINES) {
    g_msOver = true;
    if (lbl_msStatus) lv_label_set_text(lbl_msStatus, "扫雷成功！");
  }
  ms_draw(); ms_update();
}

static void ms_flag_toggle(int i) {
  if (g_msOver || g_msOpen[i]) return;
  g_msFlag[i] = !g_msFlag[i];
  g_msFlags += g_msFlag[i] ? 1 : -1;
  ms_draw(); ms_update();
}

static void ms_click_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int col = (pt.x - 30) / 20, row = (pt.y - 52) / 20;
  if (col < 0 || col >= MS_N || row < 0 || row >= MS_N) return;
  int i = row * MS_N + col;
  if (g_msFlagMode) ms_flag_toggle(i);
  else ms_reveal(i);
}

static void ms_reset() {
  memset(g_msMine, 0, sizeof(g_msMine));
  memset(g_msOpen, 0, sizeof(g_msOpen));
  memset(g_msFlag, 0, sizeof(g_msFlag));
  memset(g_msCnt, 0, sizeof(g_msCnt));
  g_msOver = false; g_msInit = false; g_msFlags = 0; g_msBoom = -1;
  if (lbl_msStatus) lv_label_set_text(lbl_msStatus, "点格子开始");
  ms_update(); ms_draw();
}
static void ms_restart_cb(lv_event_t *e) { ms_reset(); }
static void ms_flagmode_cb(lv_event_t *e) { g_msFlagMode = !g_msFlagMode; ms_update(); }
static void ms_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_games);
  purge_status(scr_ms); lv_obj_del(scr_ms); scr_ms = NULL;
  ms_cv = NULL; lbl_msStatus = NULL; lbl_msLeft = NULL; lbl_msFlag = NULL;
  free(g_msBuf); g_msBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_ms_screen() {
  if (scr_ms) return;
  g_msBuf = (uint16_t *)malloc(MS_PX * MS_PX * 2);
  if (!g_msBuf) { Serial.println("ms malloc FAIL"); return; }
  scr_ms = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_ms, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_ms, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_ms);
  mk_fmt_btn(scr_ms, 2, 22, 56, 26, 0x2F9BFF, "返回", ms_exit_cb);
  mk_label(scr_ms, "扫雷", &font_ui22, 0xFFFFFF, 78, 24);
  mk_fmt_btn(scr_ms, 180, 22, 56, 26, 0x26313E, "重开", ms_restart_cb);
  ms_cv = lv_canvas_create(scr_ms);
  lv_canvas_set_buffer(ms_cv, g_msBuf, MS_PX, MS_PX, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(ms_cv, 75, 97);   /* zoom pivot=center: 75+45=120, 97+45=142 -> 显示区 30..210 x 52..232 */
  lv_img_set_zoom(ms_cv, 512);
  lv_obj_t *ov = lv_obj_create(scr_ms);
  lv_obj_set_pos(ov, 30, 52);
  lv_obj_set_size(ov, 180, 180);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, ms_click_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *bf = mk_fmt_btn(scr_ms, 2, 240, 84, 28, 0x26313E, "标记:关", ms_flagmode_cb);
  lbl_msFlag = lv_obj_get_child(bf, 0);
  lbl_msLeft = mk_label(scr_ms, "剩雷 10", &font_multi16, 0xFFD040, 100, 244);
  lbl_msStatus = mk_label(scr_ms, "点格子开始", &font_multi16, 0x9FB0C0, 4, 276);
}

static void home_mines_cb(lv_event_t *e) {
  if (!scr_ms) build_ms_screen();
  if (scr_ms) { ms_reset(); lv_scr_load(scr_ms); }
}


static lv_obj_t *mk_sym_btn(lv_obj_t *p, int x, int y, int w, int h, uint32_t bg, const char *sym, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, sym);
  lv_obj_center(l);
  return b;
}

/* ---------- 2048 ---------- */
static lv_obj_t *scr_g2 = NULL;
static lv_obj_t *g2_cv = NULL;
static uint16_t *g_g2Buf = NULL;
static lv_obj_t *lbl_g2Score = NULL;
static lv_obj_t *lbl_g2Msg = NULL;
static uint16_t g_g2B[16];
static int g_g2Score = 0;
static bool g_g2Over = false;

static const uint32_t G2_COL[13] = {0x3A3D4A, 0xEEE4DA, 0xEDE0C8, 0xF2B179, 0xF59563, 0xF67C5F, 0xF65E3B, 0xEDCF72, 0xEDCC61, 0xEDC850, 0xEDC53F, 0xEDC22E, 0x4A4030};

static int g2_log2(int v) { int i = 0; while (v > 1) { v >>= 1; i++; } return i; }

static void g2_fill(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++)
    if (x >= 0 && x < 112 && y >= 0 && y < 112) g_g2Buf[y * 112 + x] = c;
}

static void g2_bignum(int x0, int y0, int val, uint16_t col) {
  char s[8]; snprintf(s, sizeof(s), "%d", val);
  int n = strlen(s);
  int w = n * 6 + (n - 1);
  int x = x0 + (28 - w) / 2, y = y0 + (28 - 10) / 2;
  for (int i = 0; i < n; i++) {
    int d = s[i] - '0';
    for (int yy = 0; yy < 5; yy++) for (int xx = 0; xx < 3; xx++)
      if ((MS_DIG[d][yy] >> (2 - xx)) & 1) g2_fill(x + i * 7 + xx * 2, y + yy * 2, 2, 2, col);
  }
}

static void g2_draw() {
  if (!g2_cv || !g_g2Buf) return;
  uint16_t bg = lv_color_hex(0x2A2F3E).full;
  for (int i = 0; i < 112 * 112; i++) g_g2Buf[i] = bg;
  for (int i = 0; i < 16; i++) {
    int r = i / 4, c = i % 4;
    int x0 = c * 28 + 1, y0 = r * 28 + 1;
    int idx = g2_log2(g_g2B[i]); if (idx > 12) idx = 12;
    uint16_t tc = g_g2B[i] ? lv_color_hex(G2_COL[idx]).full : lv_color_hex(0x3A3D4A).full;
    g2_fill(x0, y0, 26, 26, tc);
    if (g_g2B[i]) g2_bignum(x0, y0, g_g2B[i], lv_color_hex(idx <= 2 ? 0x776E65 : 0xFFFFFF).full);
  }
  lv_obj_invalidate(g2_cv);
}

static void g2_spawn() {
  int e[16], n = 0;
  for (int i = 0; i < 16; i++) if (!g_g2B[i]) e[n++] = i;
  if (!n) return;
  g_g2B[e[random(n)]] = (random(10) == 0) ? 4 : 2;
}

static bool g2_canmove() {
  for (int i = 0; i < 16; i++) if (!g_g2B[i]) return true;
  for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
    if (c < 3 && g_g2B[r * 4 + c] == g_g2B[r * 4 + c + 1]) return true;
    if (r < 3 && g_g2B[r * 4 + c] == g_g2B[r * 4 + c + 4]) return true;
  }
  return false;
}

static void g2_score_sync() {
  if (lbl_g2Score) { char b[32]; snprintf(b, sizeof(b), "分数 %d", g_g2Score); lv_label_set_text(lbl_g2Score, b); }
}

static bool g2_move(int dir) {   /* 0 left 1 right 2 up 3 down */
  bool moved = false; int gained = 0;
  for (int line = 0; line < 4; line++) {
    int idx[4];
    for (int k = 0; k < 4; k++) {
      int r, c;
      if (dir == 0) { r = line; c = k; }
      else if (dir == 1) { r = line; c = 3 - k; }
      else if (dir == 2) { r = k; c = line; }
      else { r = 3 - k; c = line; }
      idx[k] = r * 4 + c;
    }
    int vals[4], n = 0;
    for (int k = 0; k < 4; k++) if (g_g2B[idx[k]]) vals[n++] = g_g2B[idx[k]];
    int out[4] = {0, 0, 0, 0}; int oi = 0;
    for (int i = 0; i < n; i++) {
      if (i + 1 < n && vals[i] == vals[i + 1]) { int v = vals[i] * 2; out[oi++] = v; gained += v; i++; }
      else out[oi++] = vals[i];
    }
    for (int k = 0; k < 4; k++) { if (g_g2B[idx[k]] != out[k]) moved = true; g_g2B[idx[k]] = out[k]; }
  }
  if (moved) {
    g_g2Score += gained;
    g2_spawn();
    if (!g2_canmove()) {
      g_g2Over = true;
      if (lbl_g2Msg) { lv_label_set_text(lbl_g2Msg, "游戏结束！"); lv_obj_clear_flag(lbl_g2Msg, LV_OBJ_FLAG_HIDDEN); }
    }
    g2_score_sync();
    g2_draw();
  }
  return moved;
}

static void g2_reset() {
  memset(g_g2B, 0, sizeof(g_g2B));
  g_g2Score = 0; g_g2Over = false;
  if (lbl_g2Msg) lv_obj_add_flag(lbl_g2Msg, LV_OBJ_FLAG_HIDDEN);
  g2_spawn(); g2_spawn();
  g2_score_sync();
  g2_draw();
}

static void g2_dir(int d) { if (!g_g2Over) g2_move(d); }
static void g2_up_cb(lv_event_t *e) { g2_dir(2); }
static void g2_down_cb(lv_event_t *e) { g2_dir(3); }
static void g2_left_cb(lv_event_t *e) { g2_dir(0); }
static void g2_right_cb(lv_event_t *e) { g2_dir(1); }
static void g2_restart_cb(lv_event_t *e) { g2_reset(); }
static void g2_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_games);
  purge_status(scr_g2); lv_obj_del(scr_g2); scr_g2 = NULL;
  g2_cv = NULL; lbl_g2Score = NULL; lbl_g2Msg = NULL;
  free(g_g2Buf); g_g2Buf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_g2_screen() {
  if (scr_g2) return;
  g_g2Buf = (uint16_t *)malloc(112 * 112 * 2);
  if (!g_g2Buf) { Serial.println("g2 malloc FAIL"); return; }
  scr_g2 = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_g2, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_g2, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_g2);
  mk_fmt_btn(scr_g2, 2, 22, 56, 26, 0x2F9BFF, "返回", g2_exit_cb);
  mk_label(scr_g2, "2048", &font_ui22, 0xFFFFFF, 64, 24);
  lbl_g2Score = mk_label(scr_g2, "分数 0", &font_multi16, 0x9FB0C0, 122, 26);
  mk_fmt_btn(scr_g2, 180, 22, 56, 26, 0x26313E, "重开", g2_restart_cb);

  g2_cv = lv_canvas_create(scr_g2);
  lv_canvas_set_buffer(g2_cv, g_g2Buf, 112, 112, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(g2_cv, 64, 106);   /* pivot (56,56) -> center (120,162) -> x8..232 y50..274 */
  lv_img_set_zoom(g2_cv, 512);

  static const char *syms[4] = {LV_SYMBOL_UP, LV_SYMBOL_LEFT, LV_SYMBOL_DOWN, LV_SYMBOL_RIGHT};
  lv_event_cb_t cbs[4] = {g2_up_cb, g2_left_cb, g2_down_cb, g2_right_cb};
  for (int k = 0; k < 4; k++) mk_sym_btn(scr_g2, 19 + k * 52, 279, 46, 27, 0x26313E, syms[k], cbs[k]);

  lbl_g2Msg = mk_label(scr_g2, "", &font_multi16, 0xFFD040, 20, 140);
  lv_obj_set_width(lbl_g2Msg, 200);
  lv_obj_set_style_text_align(lbl_g2Msg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_g2Msg, LV_OBJ_FLAG_HIDDEN);
}

static void home_2048_cb(lv_event_t *e) {
  if (!scr_g2) build_g2_screen();
  if (scr_g2) { g2_reset(); lv_scr_load(scr_g2); }
}

/* ---------- tetris (俄罗斯方块) ---------- */
#define TT_W 10
#define TT_H 20
#define TT_PXW 50
#define TT_PXH 100
static lv_obj_t *scr_tt = NULL;
static lv_obj_t *tt_cv = NULL;
static uint16_t *g_ttBuf = NULL;
static lv_obj_t *lbl_ttScore = NULL;
static lv_obj_t *lbl_ttLines = NULL;
static lv_obj_t *lbl_ttMsg = NULL;
static lv_timer_t *g_ttTimer = NULL;
static uint8_t g_ttB[TT_W * TT_H];
static int g_ttType = 0, g_ttRot = 0, g_ttX = 3, g_ttY = 0;
static int g_ttScore = 0, g_ttLines = 0;
static bool g_ttOver = false;

static const uint32_t TT_COL[8] = {0x101820, 0x39C5E0, 0xF0C03C, 0xB05CF0, 0x52D273, 0xF05050, 0x4A7BF0, 0xF28C28};
static const uint8_t TT_BASE[7][16] = {
  {0,0,0,0, 1,1,1,1, 0,0,0,0, 0,0,0,0},
  {0,0,0,0, 0,1,1,0, 0,1,1,0, 0,0,0,0},
  {0,0,0,0, 0,1,0,0, 1,1,1,0, 0,0,0,0},
  {0,0,0,0, 0,1,1,0, 1,1,0,0, 0,0,0,0},
  {0,0,0,0, 1,1,0,0, 0,1,1,0, 0,0,0,0},
  {0,0,0,0, 1,0,0,0, 1,1,1,0, 0,0,0,0},
  {0,0,0,0, 0,0,1,0, 1,1,1,0, 0,0,0,0},
};

static bool tt_bit(int type, int rot, int r, int c) {
  for (int k = 0; k < rot; k++) { int nr = c, nc = 3 - r; r = nr; c = nc; }
  return TT_BASE[type][r * 4 + c] != 0;
}

static bool tt_can(int type, int rot, int px, int py) {
  for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) if (tt_bit(type, rot, r, c)) {
    int x = px + c, y = py + r;
    if (x < 0 || x >= TT_W || y >= TT_H) return false;
    if (y >= 0 && g_ttB[y * TT_W + x]) return false;
  }
  return true;
}

static void tt_fillpx(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++)
    if (x >= 0 && x < TT_PXW && y >= 0 && y < TT_PXH) g_ttBuf[y * TT_PXW + x] = c;
}

static void tt_block(int bx, int by, uint16_t c) {
  tt_fillpx(bx * 5 + 1, by * 5 + 1, 4, 4, c);
}

static void tt_draw() {
  if (!tt_cv || !g_ttBuf) return;
  uint16_t bg = lv_color_hex(0x101820).full;
  for (int i = 0; i < TT_PXW * TT_PXH; i++) g_ttBuf[i] = bg;
  for (int y = 0; y < TT_H; y++) for (int x = 0; x < TT_W; x++) {
    uint8_t v = g_ttB[y * TT_W + x];
    if (v) tt_block(x, y, lv_color_hex(TT_COL[v]).full);
  }
  if (!g_ttOver) {
    uint16_t c2 = lv_color_hex(TT_COL[g_ttType + 1]).full;
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) if (tt_bit(g_ttType, g_ttRot, r, c)) {
      int bx = g_ttX + c, by = g_ttY + r;
      if (by >= 0 && bx >= 0 && bx < TT_W && by < TT_H) tt_block(bx, by, c2);
    }
  }
  lv_obj_invalidate(tt_cv);
}

static void tt_update() {
  if (lbl_ttScore) { char b[32]; snprintf(b, sizeof(b), "分数 %d", g_ttScore); lv_label_set_text(lbl_ttScore, b); }
  if (lbl_ttLines) { char b[32]; snprintf(b, sizeof(b), "行数 %d", g_ttLines); lv_label_set_text(lbl_ttLines, b); }
}

static void tt_spawn() {
  g_ttType = random(7); g_ttRot = 0; g_ttX = 3; g_ttY = 0;
  if (!tt_can(g_ttType, g_ttRot, g_ttX, g_ttY)) {
    g_ttOver = true;
    if (lbl_ttMsg) { lv_label_set_text(lbl_ttMsg, "游戏结束！"); lv_obj_clear_flag(lbl_ttMsg, LV_OBJ_FLAG_HIDDEN); }
  }
}

static void tt_lock() {
  int type = g_ttType, rot = g_ttRot, px = g_ttX, py = g_ttY;
  for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) if (tt_bit(type, rot, r, c)) {
    int x = px + c, y = py + r;
    if (y >= 0 && y < TT_H && x >= 0 && x < TT_W) g_ttB[y * TT_W + x] = type + 1;
  }
  int cleared = 0;
  for (int y = TT_H - 1; y >= 0; y--) {
    bool full = true;
    for (int x = 0; x < TT_W; x++) if (!g_ttB[y * TT_W + x]) { full = false; break; }
    if (full) {
      for (int yy = y; yy > 0; yy--) memcpy(&g_ttB[yy * TT_W], &g_ttB[(yy - 1) * TT_W], TT_W);
      memset(&g_ttB[0], 0, TT_W);
      cleared++;
      y++;
    }
  }
  if (cleared) { g_ttScore += cleared * cleared * 100; g_ttLines += cleared; }
  tt_spawn();
  tt_update();
}

static void tt_step() {
  if (g_ttOver) return;
  if (tt_can(g_ttType, g_ttRot, g_ttX, g_ttY + 1)) g_ttY++;
  else tt_lock();
  tt_draw();
}

static void tt_move(int dx) {
  if (!g_ttOver && tt_can(g_ttType, g_ttRot, g_ttX + dx, g_ttY)) { g_ttX += dx; tt_draw(); }
}

static void tt_rotate() {
  if (g_ttOver) return;
  int nr = (g_ttRot + 1) % 4;
  if (tt_can(g_ttType, nr, g_ttX, g_ttY)) { g_ttRot = nr; tt_draw(); }
}

static void tt_hard() {
  if (g_ttOver) return;
  while (tt_can(g_ttType, g_ttRot, g_ttX, g_ttY + 1)) g_ttY++;
  tt_lock();
  tt_draw();
}

static void tt_tick_cb(lv_timer_t *t) {
  if (lv_scr_act() != scr_tt || g_ttOver) return;
  tt_step();
}

static void tt_reset() {
  memset(g_ttB, 0, sizeof(g_ttB));
  g_ttScore = 0; g_ttLines = 0; g_ttOver = false;
  if (lbl_ttMsg) lv_obj_add_flag(lbl_ttMsg, LV_OBJ_FLAG_HIDDEN);
  tt_spawn(); tt_update(); tt_draw();
}

static void tt_left_cb(lv_event_t *e) { tt_move(-1); }
static void tt_right_cb(lv_event_t *e) { tt_move(1); }
static void tt_rot_cb(lv_event_t *e) { tt_rotate(); }
static void tt_down_cb(lv_event_t *e) { tt_step(); }
static void tt_hard_cb(lv_event_t *e) { tt_hard(); }
static void tt_restart_cb(lv_event_t *e) { tt_reset(); }
static void tt_exit_cb(lv_event_t *e) {
  if (g_ttTimer) { lv_timer_del(g_ttTimer); g_ttTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_tt); lv_obj_del(scr_tt); scr_tt = NULL;
  tt_cv = NULL; lbl_ttScore = NULL; lbl_ttLines = NULL; lbl_ttMsg = NULL;
  free(g_ttBuf); g_ttBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_tt_screen() {
  if (scr_tt) return;
  g_ttBuf = (uint16_t *)malloc(TT_PXW * TT_PXH * 2);
  if (!g_ttBuf) { Serial.println("tt malloc FAIL"); return; }
  scr_tt = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_tt, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_tt, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_tt);
  mk_fmt_btn(scr_tt, 2, 22, 56, 26, 0x2F9BFF, "返回", tt_exit_cb);
  mk_label(scr_tt, "俄罗斯方块", &font_ui22, 0xFFFFFF, 60, 24);
  mk_fmt_btn(scr_tt, 180, 22, 56, 26, 0x26313E, "重开", tt_restart_cb);

  tt_cv = lv_canvas_create(scr_tt);
  lv_canvas_set_buffer(tt_cv, g_ttBuf, TT_PXW, TT_PXH, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(tt_cv, 95, 100);   /* pivot (25,50) -> center (120,150) -> x70..170 y50..250 */
  lv_img_set_zoom(tt_cv, 512);

  lbl_ttScore = mk_label(scr_tt, "分数 0", &font_multi16, 0x9FB0C0, 174, 60);
  lbl_ttLines = mk_label(scr_tt, "行数 0", &font_multi16, 0x9FB0C0, 174, 84);

  mk_sym_btn(scr_tt, 6, 254, 70, 28, 0x26313E, LV_SYMBOL_LEFT, tt_left_cb);
  mk_fmt_btn(scr_tt, 85, 254, 70, 28, 0x26313E, "旋转", tt_rot_cb);
  mk_sym_btn(scr_tt, 164, 254, 70, 28, 0x26313E, LV_SYMBOL_RIGHT, tt_right_cb);
  mk_sym_btn(scr_tt, 6, 286, 70, 28, 0x26313E, LV_SYMBOL_DOWN, tt_down_cb);
  mk_fmt_btn(scr_tt, 85, 286, 70, 28, 0x26313E, "落底", tt_hard_cb);
  mk_fmt_btn(scr_tt, 164, 286, 70, 28, 0x26313E, "重开", tt_restart_cb);

  lbl_ttMsg = mk_label(scr_tt, "", &font_multi16, 0xFFD040, 70, 130);
  lv_obj_set_width(lbl_ttMsg, 100);
  lv_obj_set_style_text_align(lbl_ttMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_ttMsg, LV_OBJ_FLAG_HIDDEN);

  g_ttTimer = lv_timer_create(tt_tick_cb, 700, NULL);
}

static void home_tetris_cb(lv_event_t *e) {
  if (!scr_tt) build_tt_screen();
  if (scr_tt) { tt_reset(); lv_scr_load(scr_tt); }
}


/* ---------- breakout (打砖块) ---------- */
#define BK_W 120
#define BK_H 100
static lv_obj_t *scr_bk = NULL;
static bool inBreakoutScreen() { return scr_bk && lv_scr_act() == scr_bk; }
static lv_obj_t *bk_cv = NULL;
static uint16_t *g_bkBuf = NULL;
static lv_obj_t *lbl_bkScore = NULL;
static lv_obj_t *lbl_bkLives = NULL;
static lv_obj_t *lbl_bkMsg = NULL;
static lv_timer_t *g_bkTimer = NULL;
static uint8_t g_bkBrick[32];
static int g_bkScore = 0, g_bkLives = 3;
static float g_bkBx = 60.0f, g_bkBy = 80.0f, g_bkDx = 1.4f, g_bkDy = -1.6f;
static int g_bkPad = 48;
static bool g_bkOver = false;

static void bk_fill(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++)
    if (x >= 0 && x < BK_W && y >= 0 && y < BK_H) g_bkBuf[y * BK_W + x] = c;
}

static void bk_draw() {
  if (!bk_cv || !g_bkBuf) return;
  uint16_t bg = lv_color_hex(0x101820).full;
  for (int i = 0; i < BK_W * BK_H; i++) g_bkBuf[i] = bg;
  static const uint32_t bc[4] = {0xFF6B6B, 0xFFB84D, 0xFFE066, 0x7CE38B};
  for (int r = 0; r < 4; r++) for (int c = 0; c < 8; c++)
    if (g_bkBrick[r * 8 + c]) bk_fill(4 + c * 14, 6 + r * 6, 13, 5, lv_color_hex(bc[r]).full);
  bk_fill(g_bkPad, 94, 24, 3, lv_color_hex(0xE0E0E0).full);
  bk_fill((int)g_bkBx - 1, (int)g_bkBy - 1, 3, 3, lv_color_hex(0xFFFFFF).full);
  lv_obj_invalidate(bk_cv);
}

static void bk_update() {
  if (lbl_bkScore) { char b[32]; snprintf(b, sizeof(b), "分数 %d", g_bkScore); lv_label_set_text(lbl_bkScore, b); }
  if (lbl_bkLives) { char b[32]; snprintf(b, sizeof(b), "球 %d", g_bkLives); lv_label_set_text(lbl_bkLives, b); }
}

static void bk_reset_ball() {
  g_bkBx = 60.0f; g_bkBy = 80.0f;
  g_bkDx = random(2) ? 1.4f : -1.4f;
  g_bkDy = -1.6f;
}

static void bk_reset() {
  for (int i = 0; i < 32; i++) g_bkBrick[i] = 1;
  g_bkScore = 0; g_bkLives = 3; g_bkOver = false; g_bkPad = 48;
  if (lbl_bkMsg) lv_obj_add_flag(lbl_bkMsg, LV_OBJ_FLAG_HIDDEN);
  bk_reset_ball();
  bk_update(); bk_draw();
}

static void bk_tick_cb(lv_timer_t *t) {
  if (lv_scr_act() != scr_bk || g_bkOver) return;
  float ox = g_bkBx, oy = g_bkBy;
  g_bkBx += g_bkDx; g_bkBy += g_bkDy;
  if (g_bkBx < 1) { g_bkBx = 1; g_bkDx = -g_bkDx; }
  if (g_bkBx > BK_W - 2) { g_bkBx = BK_W - 2; g_bkDx = -g_bkDx; }
  if (g_bkBy < 1) { g_bkBy = 1; g_bkDy = -g_bkDy; }
  if (g_bkDy > 0 && g_bkBy >= 93 && g_bkBy <= 97 && g_bkBx >= g_bkPad - 1 && g_bkBx <= g_bkPad + 25) {
    g_bkBy = 93;
    g_bkDy = -g_bkDy;
    float off = (g_bkBx - (g_bkPad + 12.0f)) / 12.0f;
    g_bkDx += off * 0.8f;
    if (g_bkDx > 2.6f) g_bkDx = 2.6f;
    if (g_bkDx < -2.6f) g_bkDx = -2.6f;
  }
  if (g_bkBy > BK_H - 1) {
    g_bkLives--;
    if (g_bkLives <= 0) {
      g_bkOver = true;
      if (lbl_bkMsg) { lv_label_set_text(lbl_bkMsg, "游戏结束！"); lv_obj_clear_flag(lbl_bkMsg, LV_OBJ_FLAG_HIDDEN); }
    } else bk_reset_ball();
    bk_update();
    if (g_bkOver) { bk_draw(); return; }
  }
  int c = (int)((g_bkBx - 4) / 14);
  int r = (int)((g_bkBy - 6) / 6);
  if (c >= 0 && c < 8 && r >= 0 && r < 4 && g_bkBrick[r * 8 + c]) {
    g_bkBrick[r * 8 + c] = 0;
    g_bkScore += 10;
    g_bkBx = ox; g_bkBy = oy;
    g_bkDy = -g_bkDy;
    int left = 0;
    for (int i = 0; i < 32; i++) left += g_bkBrick[i];
    if (!left) {
      g_bkOver = true;
      if (lbl_bkMsg) { lv_label_set_text(lbl_bkMsg, "通关！点重开再来"); lv_obj_clear_flag(lbl_bkMsg, LV_OBJ_FLAG_HIDDEN); }
    }
    bk_update();
  }
  bk_draw();
}

static void bk_touch_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int x = pt.x / 2;
  g_bkPad = x - 12;
  if (g_bkPad < 0) g_bkPad = 0;
  if (g_bkPad > BK_W - 24) g_bkPad = BK_W - 24;
  bk_draw();
}

static void bk_restart_cb(lv_event_t *e) { bk_reset(); }
static void bk_exit_cb(lv_event_t *e) {
  if (g_bkTimer) { lv_timer_del(g_bkTimer); g_bkTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_bk); lv_obj_del(scr_bk); scr_bk = NULL;
  bk_cv = NULL; lbl_bkScore = NULL; lbl_bkLives = NULL; lbl_bkMsg = NULL;
  free(g_bkBuf); g_bkBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_bk_screen() {
  if (scr_bk) return;
  g_bkBuf = (uint16_t *)malloc(BK_W * BK_H * 2);
  if (!g_bkBuf) { Serial.println("bk malloc FAIL"); return; }
  scr_bk = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_bk, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_bk, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_bk);
  mk_fmt_btn(scr_bk, 2, 22, 56, 26, 0x2F9BFF, "返回", bk_exit_cb);
  mk_label(scr_bk, "打砖块", &font_ui22, 0xFFFFFF, 74, 24);
  mk_fmt_btn(scr_bk, 180, 22, 56, 26, 0x26313E, "重开", bk_restart_cb);

  bk_cv = lv_canvas_create(scr_bk);
  lv_canvas_set_buffer(bk_cv, g_bkBuf, BK_W, BK_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(bk_cv, 60, 100);   /* pivot (60,50) -> center (120,150) -> x0..240 y50..250 */
  lv_img_set_zoom(bk_cv, 512);

  lv_obj_t *ov = lv_obj_create(scr_bk);
  lv_obj_set_pos(ov, 0, 50);
  lv_obj_set_size(ov, 240, 200);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, bk_touch_cb, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(ov, bk_touch_cb, LV_EVENT_PRESSING, NULL);

  lbl_bkScore = mk_label(scr_bk, "分数 0", &font_multi16, 0x9FB0C0, 4, 258);
  lbl_bkLives = mk_label(scr_bk, "球 3", &font_multi16, 0x9FB0C0, 110, 258);
  mk_label(scr_bk, "点屏幕左右移动挡板", &font_multi16, 0x5A6B7A, 4, 282);

  lbl_bkMsg = mk_label(scr_bk, "", &font_multi16, 0xFFD040, 20, 140);
  lv_obj_set_width(lbl_bkMsg, 200);
  lv_obj_set_style_text_align(lbl_bkMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_bkMsg, LV_OBJ_FLAG_HIDDEN);

  g_bkTimer = lv_timer_create(bk_tick_cb, 20, NULL);
}

static void home_breakout_cb(lv_event_t *e) {
  if (!scr_bk) build_bk_screen();
  if (scr_bk) { bk_reset(); lv_scr_load(scr_bk); }
}

/* ---------- sokoban (推箱子) ---------- */
#define SK_W 9
#define SK_H 8
#define SK_PX (SK_W * 12)
#define SK_PY (SK_H * 12)
static lv_obj_t *scr_sk = NULL;
static lv_obj_t *sk_cv = NULL;
static uint16_t *g_skBuf = NULL;
static lv_obj_t *lbl_skInfo = NULL;
static lv_obj_t *lbl_skMsg = NULL;
static uint8_t g_skWall[SK_W * SK_H];
static uint8_t g_skGoal[SK_W * SK_H];
static uint8_t g_skBox[SK_W * SK_H];
static int g_skPX = 0, g_skPY = 0;
static int g_skLev = 0, g_skMoves = 0;
static bool g_skWon = false;

static const char *g_skLevels[] = {
  "#########\n#       #\n#   .   #\n#   $   #\n#   @   #\n#       #\n#       #\n#########\n",
  "#########\n#       #\n#  ..   #\n#  $$   #\n#  @    #\n#       #\n#       #\n#########\n",
  "#########\n#       #\n#  #    #\n#  $ .  #\n#  @    #\n#       #\n#       #\n#########\n",
  "#########\n#   #   #\n#   $   #\n# . $ . #\n#   @   #\n#   #   #\n#       #\n#########\n",
  "#########\n#  . .  #\n#  $$   #\n#   #   #\n#   @   #\n#       #\n#       #\n#########\n",
  "#########\n#  . .  #\n#  $ $  #\n#   #   #\n#  $ $  #\n#   @   #\n#  . .  #\n#########\n",
  "#########\n#       #\n#  #.#  #\n#  $ $  #\n#   @   #\n#  #.#  #\n#       #\n#########\n",
};
#define SK_NLEV ((int)(sizeof(g_skLevels) / sizeof(g_skLevels[0])))

static void sk_px(int x, int y, uint16_t c) {
  if (x < 0 || x >= SK_PX || y < 0 || y >= SK_PY) return;
  g_skBuf[y * SK_PX + x] = c;
}
static void sk_fill(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) sk_px(x, y, c);
}
static void sk_disc(int cx, int cy, int r, uint16_t c) {
  for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++)
    if (dx * dx + dy * dy <= r * r) sk_px(cx + dx, cy + dy, c);
}

static void sk_draw() {
  if (!sk_cv || !g_skBuf) return;
  for (int i = 0; i < SK_PX * SK_PY; i++) g_skBuf[i] = lv_color_hex(0x101820).full;
  for (int y = 0; y < SK_H; y++) for (int x = 0; x < SK_W; x++) {
    int i = y * SK_W + x, x0 = x * 12, y0 = y * 12;
    if (g_skWall[i]) {
      sk_fill(x0, y0, 12, 12, lv_color_hex(0x7A664C).full);
      sk_fill(x0, y0, 12, 1, lv_color_hex(0x9E8A6E).full);
    } else {
      sk_fill(x0, y0, 12, 12, lv_color_hex(0x28323F).full);
      if (g_skGoal[i]) sk_disc(x0 + 6, y0 + 6, 2, lv_color_hex(0xFFD040).full);
      if (g_skBox[i]) {
        sk_fill(x0 + 2, y0 + 2, 8, 8, lv_color_hex(g_skGoal[i] ? 0x50C060 : 0xE0A040).full);
        sk_fill(x0 + 3, y0 + 3, 6, 6, lv_color_hex(g_skGoal[i] ? 0x7CE0A0 : 0xF0C060).full);
      }
      if (x == g_skPX && y == g_skPY) sk_disc(x0 + 6, y0 + 6, 4, lv_color_hex(0x4CC9F0).full);
    }
  }
  lv_obj_invalidate(sk_cv);
}

static void sk_update() {
  if (lbl_skInfo) { char b[64]; snprintf(b, sizeof(b), "第 %d 关  步数 %d", g_skLev + 1, g_skMoves); lv_label_set_text(lbl_skInfo, b); }
}

static void sk_load(int lev) {
  if (lev < 0) lev = 0;
  if (lev >= SK_NLEV) lev = SK_NLEV - 1;
  g_skLev = lev; g_skMoves = 0; g_skWon = false;
  memset(g_skWall, 0, sizeof(g_skWall));
  memset(g_skGoal, 0, sizeof(g_skGoal));
  memset(g_skBox, 0, sizeof(g_skBox));
  const char *L = g_skLevels[lev];
  for (int y = 0; y < SK_H; y++) for (int x = 0; x < SK_W; x++) {
    char ch = L[y * (SK_W + 1) + x];
    int i = y * SK_W + x;
    g_skWall[i] = (ch == '#');
    g_skGoal[i] = (ch == '.' || ch == '*' || ch == '+');
    g_skBox[i] = (ch == '$' || ch == '*');
    if (ch == '@' || ch == '+') { g_skPX = x; g_skPY = y; }
  }
  if (lbl_skMsg) lv_obj_add_flag(lbl_skMsg, LV_OBJ_FLAG_HIDDEN);
  sk_update(); sk_draw();
}

static void sk_check() {
  bool win = true;
  for (int i = 0; i < SK_W * SK_H; i++) if (g_skBox[i] && !g_skGoal[i]) { win = false; break; }
  if (win) {
    g_skWon = true;
    if (lbl_skMsg) {
      lv_label_set_text(lbl_skMsg, g_skLev + 1 < SK_NLEV ? "过关！按方向键下一关" : "全部通关！");
      lv_obj_clear_flag(lbl_skMsg, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

static void sk_try(int dx, int dy) {
  if (g_skWon) {
    if (g_skLev + 1 < SK_NLEV) sk_load(g_skLev + 1);
    return;
  }
  int nx = g_skPX + dx, ny = g_skPY + dy;
  if (nx < 0 || nx >= SK_W || ny < 0 || ny >= SK_H) return;
  int ni = ny * SK_W + nx;
  if (g_skWall[ni]) return;
  if (g_skBox[ni]) {
    int bx = nx + dx, by = ny + dy;
    if (bx < 0 || bx >= SK_W || by < 0 || by >= SK_H) return;
    int bi = by * SK_W + bx;
    if (g_skWall[bi] || g_skBox[bi]) return;
    g_skBox[ni] = 0; g_skBox[bi] = 1;
  }
  g_skPX = nx; g_skPY = ny; g_skMoves++;
  sk_check(); sk_update(); sk_draw();
}

static void sk_up_cb(lv_event_t *e) { sk_try(0, -1); }
static void sk_down_cb(lv_event_t *e) { sk_try(0, 1); }
static void sk_left_cb(lv_event_t *e) { sk_try(-1, 0); }
static void sk_right_cb(lv_event_t *e) { sk_try(1, 0); }
static void sk_restart_cb(lv_event_t *e) { sk_load(g_skLev); }
static void sk_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_games);
  purge_status(scr_sk); lv_obj_del(scr_sk); scr_sk = NULL;
  sk_cv = NULL; lbl_skInfo = NULL; lbl_skMsg = NULL;
  free(g_skBuf); g_skBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static int g_skSwX = -1, g_skSwY = 0;
static void sk_swipe_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_PRESSED) { g_skSwX = pt.x; g_skSwY = pt.y; return; }
  if (g_skSwX < 0) return;
  int dx = pt.x - g_skSwX, dy = pt.y - g_skSwY;
  g_skSwX = -1;
  if (abs(dx) < 18 && abs(dy) < 18) return;
  if (abs(dx) > abs(dy)) sk_try(dx > 0 ? 1 : -1, 0);
  else sk_try(0, dy > 0 ? 1 : -1);
}

static void build_sk_screen() {
  if (scr_sk) return;
  g_skBuf = (uint16_t *)malloc(SK_PX * SK_PY * 2);
  if (!g_skBuf) { Serial.println("sk malloc FAIL"); return; }
  scr_sk = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_sk, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_sk, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_sk);
  mk_fmt_btn(scr_sk, 2, 22, 56, 26, 0x2F9BFF, "返回", sk_exit_cb);
  mk_label(scr_sk, "推箱子", &font_ui22, 0xFFFFFF, 74, 24);
  mk_fmt_btn(scr_sk, 180, 22, 56, 26, 0x26313E, "重开", sk_restart_cb);

  sk_cv = lv_canvas_create(scr_sk);
  lv_canvas_set_buffer(sk_cv, g_skBuf, SK_PX, SK_PY, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(sk_cv, 66, 92);   /* zoom 480: center = pos + pivot(54,48) = (120,140); display 19..221 x 50..230 */
  lv_img_set_zoom(sk_cv, 480);

  {
    lv_obj_t *ov = lv_obj_create(scr_sk);
    lv_obj_set_pos(ov, 19, 50);
    lv_obj_set_size(ov, 202, 180);
    lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ov, 0, 0);
    lv_obj_set_style_pad_all(ov, 0, 0);
    lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ov, sk_swipe_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(ov, sk_swipe_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(ov, sk_swipe_cb, LV_EVENT_PRESS_LOST, NULL);
  }

  lbl_skInfo = mk_label(scr_sk, "", &font_multi16, 0x9FB0C0, 6, 232);

  mk_sym_btn(scr_sk, 70, 254, 100, 28, 0x26313E, LV_SYMBOL_UP, sk_up_cb);
  mk_sym_btn(scr_sk, 2, 284, 70, 28, 0x26313E, LV_SYMBOL_LEFT, sk_left_cb);
  mk_sym_btn(scr_sk, 85, 284, 70, 28, 0x26313E, LV_SYMBOL_DOWN, sk_down_cb);
  mk_sym_btn(scr_sk, 168, 284, 70, 28, 0x26313E, LV_SYMBOL_RIGHT, sk_right_cb);

  lbl_skMsg = mk_label(scr_sk, "", &font_multi16, 0xFFD040, 20, 120);
  lv_obj_set_width(lbl_skMsg, 200);
  lv_obj_set_style_text_align(lbl_skMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_skMsg, LV_OBJ_FLAG_HIDDEN);
}

static void home_sokoban_cb(lv_event_t *e) {
  if (!scr_sk) build_sk_screen();
  if (scr_sk) { sk_load(g_skLev); lv_scr_load(scr_sk); }
}


/* ---------- tic-tac-toe (井字棋) ---------- */
static lv_obj_t *scr_ttt = NULL;
static lv_obj_t *tttBtn[9];
static lv_obj_t *tttLbl[9];
static lv_obj_t *lbl_tttStatus = NULL;
static lv_obj_t *lbl_tttMode = NULL;
static int8_t g_tttB[9];
static int g_tttTurn = 1;
static int g_tttMode = 0;   /* 0=双人 1=人机 */
static bool g_tttOver = false;
static lv_timer_t *g_tttTimer = NULL;

static int ttt_winner() {
  static const int L[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
  for (int k = 0; k < 8; k++) {
    int a = L[k][0], b = L[k][1], c = L[k][2];
    if (g_tttB[a] && g_tttB[a] == g_tttB[b] && g_tttB[a] == g_tttB[c]) return g_tttB[a];
  }
  return 0;
}

static void ttt_sync() {
  for (int i = 0; i < 9; i++) {
    const char *s = g_tttB[i] == 1 ? "X" : (g_tttB[i] == 2 ? "O" : "");
    lv_label_set_text(tttLbl[i], s);
    lv_obj_set_style_text_color(tttLbl[i], lv_color_hex(g_tttB[i] == 1 ? 0x4CC9F0 : 0xFFD040), 0);
  }
}

static void ttt_status() {
  if (!lbl_tttStatus) return;
  int w = ttt_winner();
  if (w) { lv_label_set_text(lbl_tttStatus, w == 1 ? "X 胜！" : "O 胜！"); return; }
  bool full = true;
  for (int i = 0; i < 9; i++) if (!g_tttB[i]) full = false;
  if (full) { lv_label_set_text(lbl_tttStatus, "平局"); return; }
  lv_label_set_text(lbl_tttStatus, g_tttTurn == 1 ? "X 回合" : "O 回合");
}

static int ttt_ai_pick() {
  for (int pl = 2; pl >= 1; pl--) {
    for (int i = 0; i < 9; i++) if (!g_tttB[i]) {
      g_tttB[i] = pl;
      int w = ttt_winner();
      g_tttB[i] = 0;
      if (w) return i;
    }
  }
  if (!g_tttB[4]) return 4;
  int cand[9], n = 0;
  for (int i = 0; i < 9; i++) if (!g_tttB[i]) cand[n++] = i;
  if (n) return cand[random(n)];
  return -1;
}

static void ttt_place(int i) {
  g_tttB[i] = g_tttTurn;
  if (ttt_winner()) g_tttOver = true;
  else {
    bool full = true;
    for (int k = 0; k < 9; k++) if (!g_tttB[k]) full = false;
    if (full) g_tttOver = true;
    else g_tttTurn = 3 - g_tttTurn;
  }
  ttt_sync(); ttt_status();
}

static void ttt_ai_timer_cb(lv_timer_t *t) {
  g_tttTimer = NULL;
  if (g_tttOver || g_tttMode != 1 || g_tttTurn != 2) return;
  if (lv_scr_act() != scr_ttt) return;
  int i = ttt_ai_pick();
  if (i >= 0 && !g_tttB[i]) ttt_place(i);
}

static void ttt_click_cb(lv_event_t *e) {
  if (g_tttOver) return;
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (g_tttB[i]) return;
  if (g_tttMode == 1 && g_tttTurn != 1) return;
  ttt_place(i);
  if (!g_tttOver && g_tttMode == 1 && g_tttTurn == 2) {
    if (g_tttTimer) { lv_timer_del(g_tttTimer); g_tttTimer = NULL; }
    g_tttTimer = lv_timer_create(ttt_ai_timer_cb, 400, NULL);
    lv_timer_set_repeat_count(g_tttTimer, 1);
  }
}

static void ttt_reset() {
  if (g_tttTimer) { lv_timer_del(g_tttTimer); g_tttTimer = NULL; }
  memset(g_tttB, 0, sizeof(g_tttB));
  g_tttTurn = 1; g_tttOver = false;
  if (lbl_tttMode) lv_label_set_text(lbl_tttMode, g_tttMode == 1 ? "模式:人机" : "模式:双人");
  ttt_sync(); ttt_status();
}

static void ttt_mode_cb(lv_event_t *e) { g_tttMode = 1 - g_tttMode; ttt_reset(); }
static void ttt_restart_cb(lv_event_t *e) { ttt_reset(); }
static void ttt_exit_cb(lv_event_t *e) {
  if (g_tttTimer) { lv_timer_del(g_tttTimer); g_tttTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_ttt); lv_obj_del(scr_ttt); scr_ttt = NULL;
  lbl_tttStatus = NULL; lbl_tttMode = NULL;
  for (int i = 0; i < 9; i++) { tttBtn[i] = NULL; tttLbl[i] = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_ttt_screen() {
  if (scr_ttt) return;
  scr_ttt = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_ttt, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_ttt, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_ttt);
  mk_fmt_btn(scr_ttt, 2, 22, 56, 26, 0x2F9BFF, "返回", ttt_exit_cb);
  mk_label(scr_ttt, "井字棋", &font_ui22, 0xFFFFFF, 74, 24);
  mk_fmt_btn(scr_ttt, 180, 22, 56, 26, 0x26313E, "重开", ttt_restart_cb);

  for (int i = 0; i < 9; i++) {
    lv_obj_t *b = lv_btn_create(scr_ttt);
    lv_obj_set_pos(b, 24 + (i % 3) * 66, 52 + (i / 3) * 66);
    lv_obj_set_size(b, 60, 60);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x3C4C5C), 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, ttt_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    tttBtn[i] = b;
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, &font_ui22, 0);
    lv_obj_center(l);
    tttLbl[i] = l;
  }

  lv_obj_t *bm = mk_fmt_btn(scr_ttt, 2, 280, 110, 28, 0x26313E, "模式:双人", ttt_mode_cb);
  lbl_tttMode = lv_obj_get_child(bm, 0);
  lbl_tttStatus = mk_label(scr_ttt, "X 回合", &font_multi16, 0xFFD040, 122, 286);
}

static void home_ttt_cb(lv_event_t *e) {
  if (!scr_ttt) build_ttt_screen();
  if (scr_ttt) { ttt_reset(); lv_scr_load(scr_ttt); }
}

/* ---------- memory match (记忆翻牌) ---------- */
static lv_obj_t *scr_mm = NULL;
static lv_obj_t *mmBtn[16];
static lv_obj_t *mmLbl[16];
static lv_obj_t *lbl_mmInfo = NULL;
static lv_obj_t *lbl_mmMsg = NULL;
static int8_t g_mmSym[16];
static uint8_t g_mmOpen[16];
static uint8_t g_mmMatched[16];
static int g_mmFlip1 = -1, g_mmFlip2 = -1, g_mmMoves = 0, g_mmFound = 0;
static bool g_mmBusy = false;
static lv_timer_t *g_mmTimer = NULL;

static const char *MM_SYM[8] = {"猫", "狗", "鱼", "鸟", "花", "月", "山", "水"};

static void mm_sync() {
  for (int i = 0; i < 16; i++) {
    bool face = g_mmOpen[i] || g_mmMatched[i];
    lv_label_set_text(mmLbl[i], face ? MM_SYM[g_mmSym[i]] : "?");
    lv_obj_set_style_text_color(mmLbl[i], lv_color_hex(face ? 0xFFFFFF : 0x5A6B7A), 0);
  }
  if (lbl_mmInfo) { char b[32]; snprintf(b, sizeof(b), "步数 %d", g_mmMoves); lv_label_set_text(lbl_mmInfo, b); }
}

static void mm_timer_cb(lv_timer_t *t) {
  g_mmTimer = NULL; g_mmBusy = false;
  if (g_mmFlip1 >= 0) g_mmOpen[g_mmFlip1] = 0;
  if (g_mmFlip2 >= 0) g_mmOpen[g_mmFlip2] = 0;
  g_mmFlip1 = -1; g_mmFlip2 = -1;
  mm_sync();
}

static void mm_click_cb(lv_event_t *e) {
  if (g_mmBusy) return;
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (g_mmMatched[i] || g_mmOpen[i]) return;
  g_mmOpen[i] = 1;
  if (g_mmFlip1 < 0) {
    g_mmFlip1 = i;
  } else {
    g_mmFlip2 = i;
    g_mmMoves++;
    if (g_mmSym[g_mmFlip1] == g_mmSym[i]) {
      g_mmMatched[g_mmFlip1] = 1; g_mmMatched[i] = 1;
      g_mmFlip1 = -1; g_mmFlip2 = -1;
      g_mmFound++;
      if (g_mmFound >= 8) {
        if (lbl_mmMsg) { lv_label_set_text(lbl_mmMsg, "全部配对成功！"); lv_obj_clear_flag(lbl_mmMsg, LV_OBJ_FLAG_HIDDEN); }
      }
    } else {
      g_mmBusy = true;
      g_mmTimer = lv_timer_create(mm_timer_cb, 600, NULL);
      lv_timer_set_repeat_count(g_mmTimer, 1);
    }
  }
  mm_sync();
}

static void mm_reset() {
  if (g_mmTimer) { lv_timer_del(g_mmTimer); g_mmTimer = NULL; }
  g_mmBusy = false; g_mmFlip1 = -1; g_mmFlip2 = -1; g_mmMoves = 0; g_mmFound = 0;
  memset(g_mmOpen, 0, sizeof(g_mmOpen));
  memset(g_mmMatched, 0, sizeof(g_mmMatched));
  for (int i = 0; i < 16; i++) g_mmSym[i] = i / 2;
  for (int i = 15; i > 0; i--) {
    int j = random(i + 1);
    int t = g_mmSym[i]; g_mmSym[i] = g_mmSym[j]; g_mmSym[j] = t;
  }
  if (lbl_mmMsg) lv_obj_add_flag(lbl_mmMsg, LV_OBJ_FLAG_HIDDEN);
  mm_sync();
}

static void mm_restart_cb(lv_event_t *e) { mm_reset(); }
static void mm_exit_cb(lv_event_t *e) {
  if (g_mmTimer) { lv_timer_del(g_mmTimer); g_mmTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_mm); lv_obj_del(scr_mm); scr_mm = NULL;
  lbl_mmInfo = NULL; lbl_mmMsg = NULL;
  for (int i = 0; i < 16; i++) { mmBtn[i] = NULL; mmLbl[i] = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_mm_screen() {
  if (scr_mm) return;
  scr_mm = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_mm, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_mm, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_mm);
  mk_fmt_btn(scr_mm, 2, 22, 56, 26, 0x2F9BFF, "返回", mm_exit_cb);
  mk_label(scr_mm, "记忆翻牌", &font_ui22, 0xFFFFFF, 62, 24);
  mk_fmt_btn(scr_mm, 180, 22, 56, 26, 0x26313E, "重开", mm_restart_cb);

  for (int i = 0; i < 16; i++) {
    lv_obj_t *b = lv_btn_create(scr_mm);
    lv_obj_set_pos(b, 22 + (i % 4) * 49, 52 + (i / 4) * 49);
    lv_obj_set_size(b, 44, 44);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x26313E), 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x3C4C5C), 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, mm_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    mmBtn[i] = b;
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, "?");
    lv_obj_set_style_text_font(l, &font_multi16, 0);
    lv_obj_center(l);
    mmLbl[i] = l;
  }

  lbl_mmInfo = mk_label(scr_mm, "步数 0", &font_multi16, 0x9FB0C0, 6, 248);
  lbl_mmMsg = mk_label(scr_mm, "", &font_multi16, 0xFFD040, 20, 272);
  lv_obj_set_width(lbl_mmMsg, 200);
  lv_obj_set_style_text_align(lbl_mmMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_mmMsg, LV_OBJ_FLAG_HIDDEN);
}

static void home_mm_cb(lv_event_t *e) {
  if (!scr_mm) build_mm_screen();
  if (scr_mm) { mm_reset(); lv_scr_load(scr_mm); }
}

/* ---------- klotski (华容道) ---------- */
static lv_obj_t *scr_kl = NULL;
static lv_obj_t *kl_cv = NULL;
static uint16_t *g_klBuf = NULL;
static lv_obj_t *lbl_klInfo = NULL;
static lv_obj_t *lbl_klMsg = NULL;
static uint8_t g_klGrid[20];
static int g_klPX[10], g_klPY[10], g_klPW[10], g_klPH[10];
static int g_klMoves = 0;
static bool g_klWon = false;
static int g_klSel = -1, g_klSx = 0, g_klSy = 0;

static const uint8_t KL_INIT[10][4] = {
  {1,0,2,2}, {1,2,2,1}, {0,0,1,2}, {3,0,1,2}, {0,2,1,2}, {3,2,1,2},
  {1,3,1,1}, {2,3,1,1}, {0,4,1,1}, {3,4,1,1}
};
static const char *KL_NAME[10] = {"曹操", "关", "张", "赵", "马", "黄", "兵", "兵", "兵", "兵"};
static const uint32_t KL_COL[10] = {0xC05050, 0xD08A30, 0x3C6E9E, 0x3C6E9E, 0x3C6E9E, 0x3C6E9E, 0x66707C, 0x66707C, 0x66707C, 0x66707C};

static void kl_px(int x, int y, uint16_t c) {
  if (x < 0 || x >= 72 || y < 0 || y >= 90) return;
  g_klBuf[y * 72 + x] = c;
}
static void kl_fill(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) kl_px(x, y, c);
}

static void kl_draw() {
  if (!kl_cv || !g_klBuf) return;
  for (int i = 0; i < 72 * 90; i++) g_klBuf[i] = lv_color_hex(0x101820).full;
  for (int y = 3; y <= 4; y++) for (int x = 1; x <= 2; x++) kl_fill(x * 18 + 1, y * 18 + 1, 16, 16, lv_color_hex(0x1B3A28).full);
  for (int id = 0; id < 10; id++) {
    int x0 = g_klPX[id] * 18, y0 = g_klPY[id] * 18;
    int w = g_klPW[id] * 18, h = g_klPH[id] * 18;
    kl_fill(x0 + 1, y0 + 1, w - 2, h - 2, lv_color_hex(KL_COL[id]).full);
    if (id == g_klSel) {
      uint16_t yc = lv_color_hex(0xFFD040).full;
      for (int x = x0 + 1; x < x0 + w - 1; x++) { kl_px(x, y0 + 1, yc); kl_px(x, y0 + h - 2, yc); }
      for (int y = y0 + 1; y < y0 + h - 1; y++) { kl_px(x0 + 1, y, yc); kl_px(x0 + w - 2, y, yc); }
    }
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = &font_multi16;
    dsc.color = lv_color_hex(0xFFFFFF);
    dsc.align = LV_TEXT_ALIGN_CENTER;
    lv_canvas_draw_text(kl_cv, x0, y0 + (h - 16) / 2, w, &dsc, KL_NAME[id]);
  }
  lv_obj_invalidate(kl_cv);
}

static bool kl_can(int id, int dx, int dy) {
  int nx = g_klPX[id] + dx, ny = g_klPY[id] + dy;
  if (nx < 0 || ny < 0 || nx + g_klPW[id] > 4 || ny + g_klPH[id] > 5) return false;
  for (int y = ny; y < ny + g_klPH[id]; y++) for (int x = nx; x < nx + g_klPW[id]; x++) {
    int v = g_klGrid[y * 4 + x];
    if (v != 255 && v != id) return false;
  }
  return true;
}

static bool kl_try(int id, int dx, int dy) {
  if (id < 0 || g_klWon || !kl_can(id, dx, dy)) return false;
  for (int y = g_klPY[id]; y < g_klPY[id] + g_klPH[id]; y++)
    for (int x = g_klPX[id]; x < g_klPX[id] + g_klPW[id]; x++) g_klGrid[y * 4 + x] = 255;
  g_klPX[id] += dx; g_klPY[id] += dy;
  for (int y = g_klPY[id]; y < g_klPY[id] + g_klPH[id]; y++)
    for (int x = g_klPX[id]; x < g_klPX[id] + g_klPW[id]; x++) g_klGrid[y * 4 + x] = id;
  g_klMoves++;
  if (lbl_klInfo) { char b[32]; snprintf(b, sizeof(b), "步数 %d", g_klMoves); lv_label_set_text(lbl_klInfo, b); }
  if (g_klPX[0] == 1 && g_klPY[0] == 3) {
    g_klWon = true;
    if (lbl_klMsg) { lv_label_set_text(lbl_klMsg, "过关！"); lv_obj_clear_flag(lbl_klMsg, LV_OBJ_FLAG_HIDDEN); }
  }
  kl_draw();
  return true;
}

static void kl_reset() {
  memset(g_klGrid, 255, sizeof(g_klGrid));
  for (int id = 0; id < 10; id++) {
    g_klPX[id] = KL_INIT[id][0]; g_klPY[id] = KL_INIT[id][1];
    g_klPW[id] = KL_INIT[id][2]; g_klPH[id] = KL_INIT[id][3];
    for (int y = g_klPY[id]; y < g_klPY[id] + g_klPH[id]; y++)
      for (int x = g_klPX[id]; x < g_klPX[id] + g_klPW[id]; x++) g_klGrid[y * 4 + x] = id;
  }
  g_klMoves = 0; g_klWon = false; g_klSel = -1;
  if (lbl_klMsg) lv_obj_add_flag(lbl_klMsg, LV_OBJ_FLAG_HIDDEN);
  if (lbl_klInfo) lv_label_set_text(lbl_klInfo, "步数 0");
  kl_draw();
}

static void kl_tap_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  if (g_klWon) return;
  int col = (pt.x - 48) / 36, row = (pt.y - 50) / 36;
  int id = -1;
  if (col >= 0 && col < 4 && row >= 0 && row < 5) {
    int v = g_klGrid[row * 4 + col];
    if (v != 255) id = v;
  }
  g_klSel = id;
  kl_draw();
}

static void kl_do_dir(int d) {
  static const int ddx[4] = {1, -1, 0, 0};
  static const int ddy[4] = {0, 0, 1, -1};
  if (g_klSel < 0) return;
  kl_try(g_klSel, ddx[d], ddy[d]);
}
static void kl_left_cb(lv_event_t *e) { kl_do_dir(1); }
static void kl_up_cb(lv_event_t *e) { kl_do_dir(3); }
static void kl_down_cb(lv_event_t *e) { kl_do_dir(2); }
static void kl_right_cb(lv_event_t *e) { kl_do_dir(0); }

static void kl_restart_cb(lv_event_t *e) { kl_reset(); }
static void kl_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_games);
  purge_status(scr_kl); lv_obj_del(scr_kl); scr_kl = NULL;
  kl_cv = NULL; lbl_klInfo = NULL; lbl_klMsg = NULL;
  free(g_klBuf); g_klBuf = NULL;
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_kl_screen() {
  if (scr_kl) return;
  g_klBuf = (uint16_t *)malloc(72 * 90 * 2);
  if (!g_klBuf) { Serial.println("kl malloc FAIL"); return; }
  scr_kl = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_kl, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_kl, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_kl);
  mk_fmt_btn(scr_kl, 2, 22, 56, 26, 0x2F9BFF, "返回", kl_exit_cb);
  mk_label(scr_kl, "华容道", &font_ui22, 0xFFFFFF, 74, 24);
  mk_fmt_btn(scr_kl, 180, 22, 56, 26, 0x26313E, "重开", kl_restart_cb);

  kl_cv = lv_canvas_create(scr_kl);
  lv_canvas_set_buffer(kl_cv, g_klBuf, 72, 90, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(kl_cv, 84, 95);   /* zoom 2: center = pos + pivot(36,45) = (120,140); display x48..192 y50..230 */
  lv_img_set_zoom(kl_cv, 512);

  {
    lv_obj_t *ov = lv_obj_create(scr_kl);
    lv_obj_set_pos(ov, 48, 50);
    lv_obj_set_size(ov, 144, 180);
    lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ov, 0, 0);
    lv_obj_set_style_pad_all(ov, 0, 0);
    lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ov, kl_tap_cb, LV_EVENT_CLICKED, NULL);
  }

  lbl_klInfo = mk_label(scr_kl, "步数 0", &font_multi16, 0x9FB0C0, 4, 232);
  mk_label(scr_kl, "先点方块 再按方向键", &font_multi16, 0x5A6B7A, 66, 232);

  mk_sym_btn(scr_kl, 95, 252, 50, 26, 0x26313E, LV_SYMBOL_UP, kl_up_cb);
  mk_sym_btn(scr_kl, 37, 280, 50, 26, 0x26313E, LV_SYMBOL_LEFT, kl_left_cb);
  mk_sym_btn(scr_kl, 95, 280, 50, 26, 0x26313E, LV_SYMBOL_DOWN, kl_down_cb);
  mk_sym_btn(scr_kl, 153, 280, 50, 26, 0x26313E, LV_SYMBOL_RIGHT, kl_right_cb);

  lbl_klMsg = mk_label(scr_kl, "", &font_multi16, 0xFFD040, 20, 120);
  lv_obj_set_width(lbl_klMsg, 200);
  lv_obj_set_style_text_align(lbl_klMsg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(lbl_klMsg, LV_OBJ_FLAG_HIDDEN);
}

static void home_kl_cb(lv_event_t *e) {
  if (!scr_kl) build_kl_screen();
  if (scr_kl) { kl_reset(); lv_scr_load(scr_kl); }
}

/* ---------- drawing gallery ---------- */
static lv_obj_t *scr_gallery = NULL;
static lv_obj_t *gal_cv = NULL;
static uint16_t *g_galBuf = NULL;
static std::vector<String> g_galFiles;
static int g_galIdx = 0;
static lv_obj_t *lbl_galName = NULL;
static lv_obj_t *lbl_galCount = NULL;

static void gal_scan() {
  g_galFiles.clear();
  File d = SD.open("/drawings");
  if (!d) return;
  File f = d.openNextFile();
  while (f) {
    String nm = f.name();
    String low = nm; low.toLowerCase();
    if (!f.isDirectory() && low.endsWith(".bmp")) {
      if (!nm.startsWith("/")) nm = "/" + nm;
      g_galFiles.push_back(nm);
    }
    f.close();
    f = d.openNextFile();
  }
  d.close();
  std::sort(g_galFiles.begin(), g_galFiles.end());
}

static void gal_show() {
  if (!lbl_galCount) return;
  if (g_galFiles.empty()) {
    lv_label_set_text(lbl_galName, "还没有画作");
    lv_label_set_text(lbl_galCount, "0 / 0");
    return;
  }
  if (g_galIdx < 0) g_galIdx = 0;
  if (g_galIdx >= (int)g_galFiles.size()) g_galIdx = (int)g_galFiles.size() - 1;
  char cb[24]; snprintf(cb, sizeof(cb), "%d / %d", g_galIdx + 1, (int)g_galFiles.size());
  lv_label_set_text(lbl_galCount, cb);
  String base = g_galFiles[g_galIdx];
  int sl = base.lastIndexOf('/'); if (sl >= 0) base = base.substring(sl + 1);
  lv_label_set_text(lbl_galName, base.c_str());

  File f = SD.open(g_galFiles[g_galIdx], FILE_READ);
  if (!f) return;
  uint8_t hd[54];
  if (f.read(hd, 54) != 54) { f.close(); return; }
  int32_t W = 0, H = 0;
  memcpy(&W, hd + 18, 4); memcpy(&H, hd + 22, 4);
  if (W <= 0 || H <= 0 || W > 320 || H > 320) { f.close(); return; }
  int sw = W / 2, sh = H / 2;
  if (sw > 120) sw = 120;
  if (sh > 80) sh = 80;
  memset(g_galBuf, 0, 120 * 80 * 2);
  int rowBytes = (W * 3 + 3) / 4 * 4;
  uint8_t row[980];
  for (int i = 0; i < H; i++) {
    f.read(row, rowBytes);
    int ytop = H - 1 - i;
    if (ytop % 2) continue;
    int ty = ytop / 2;
    if (ty >= sh) continue;
    for (int x = 0; x < sw; x++) {
      uint8_t b = row[x * 2 * 3], g = row[x * 2 * 3 + 1], r = row[x * 2 * 3 + 2];
      uint16_t px = ((uint16_t)(r >> 3) << 11) | ((uint16_t)(g >> 2) << 5) | (b >> 3);
      g_galBuf[ty * 120 + x] = px;
    }
  }
  f.close();
  lv_obj_invalidate(gal_cv);
}

static void gal_prev_cb(lv_event_t *e) { if (g_galIdx > 0) { g_galIdx--; gal_show(); } }
static void gal_next_cb(lv_event_t *e) { if (g_galIdx < (int)g_galFiles.size() - 1) { g_galIdx++; gal_show(); } }
static void gal_exit_cb(lv_event_t *e) { if (scr_draw) lv_scr_load(scr_draw); else if (build_draw_screen()) lv_scr_load(scr_draw); else lv_scr_load(scr_home); }

static bool build_gallery() {
  gal_scan();
  if (scr_gallery) { purge_status(scr_gallery); lv_obj_del(scr_gallery); scr_gallery = NULL; gal_cv = NULL; }
  if (!g_galBuf) g_galBuf = (uint16_t *)malloc(120 * 80 * 2);
  if (!g_galBuf) { Serial.println("gal malloc fail"); return false; }
  scr_gallery = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_gallery, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_gallery, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_gallery);
  mk_fmt_btn(scr_gallery, 2, 22, 56, 26, 0x2F9BFF, "返回", gal_exit_cb);
  lbl_galName = mk_label(scr_gallery, "", &font_multi16, 0xFFFFFF, 62, 27);
  lv_obj_set_width(lbl_galName, 110);
  lbl_galCount = mk_label(scr_gallery, "", &font_multi16, 0x9FB0C0, 180, 27);
  lv_obj_set_width(lbl_galCount, 58);
  lv_obj_set_style_text_align(lbl_galCount, LV_TEXT_ALIGN_RIGHT, 0);

  gal_cv = lv_canvas_create(scr_gallery);
  lv_canvas_set_buffer(gal_cv, g_galBuf, 120, 80, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(gal_cv, 60, 112);
  lv_img_set_zoom(gal_cv, 512);
  lv_canvas_fill_bg(gal_cv, lv_color_hex(0x101820), LV_OPA_COVER);

  mk_fmt_btn(scr_gallery, 4, 258, 80, 26, 0x2F9BFF, "上一张", gal_prev_cb);
  mk_fmt_btn(scr_gallery, 156, 258, 80, 26, 0x2F9BFF, "下一张", gal_next_cb);

  g_galIdx = 0;
  gal_show();
  return true;
}

static void draw_gallery_cb(lv_event_t *e) {
  if (build_gallery()) {
    lv_scr_load(scr_gallery);
  }
}

void setup() {
  Serial.setRxBufferSize(8192);
  Serial.begin(115200);
  delay(200);
  Serial.println("CYD ebook v3 start");
  Serial.print("reset reason="); Serial.println((int)esp_reset_reason());

  lv_init();
  tft.init();
  tft.setRotation(0);
  ledcSetup(0, 5000, 8);
  ledcAttachPin(21, 0);
  ledcSetup(1, 200, 8);
  ledcAttachPin(26, 1);
  ledcWrite(1, 0);
  ledcWrite(0, 160);

  // boot splash (logo)
  tft.setSwapBytes(true);
  tft.fillScreen(TFT_BLACK);
  tft.pushImage((screenWidth - SPLASH_W) / 2, (screenHeight - SPLASH_H) / 2, SPLASH_W, SPLASH_H, splash_logo);
  delay(1500);

  analogReadResolution(12);
  analogSetPinAttenuation(34, ADC_11db);
  analogSetPinAttenuation(BATT_ADC_PIN, ADC_11db);
  pinMode(22, INPUT);
  pinMode(0, INPUT_PULLUP);
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &g_adcChars);
  Serial.print("boot batt raw (before WiFi)="); Serial.println(analogRead(BATT_ADC_PIN));

  touch.setCal(526, 3443, 750, 3377, 320, 240, 1);
  TJpgDec.setCallback(tft_output);

  lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * 16);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = screenWidth;
  disp_drv.ver_res = screenHeight;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = my_touchpad_read;
  lv_indev_drv_register(&indev_drv);

  g_pathCount = 0;
  Serial.print("heap before SD="); Serial.println(ESP.getFreeHeap());
  bool sdok = sd_try_mount();
  Serial.print("SD.begin retry result="); Serial.println(sdok);
  if (sdok) {
    Serial.println("SD OK");
    SD.mkdir("/novels"); SD.mkdir("/comics"); SD.mkdir("/music");
    File rr = SD.open("/");
    if (rr) { File fe = rr.openNextFile(); while (fe) { Serial.print("root entry: "); Serial.println(fe.name()); fe.close(); fe = rr.openNextFile(); } rr.close(); }
    sd_scan_novels();
    if (SD.exists("/novels/hutao.txt")) { File hf = SD.open("/novels/hutao.txt"); int hs = hf ? hf.size() : -1; if (hf) hf.close(); if (hs == (int)strlen(HUTAO_TEXT)) SD.remove("/novels/hutao.txt"); }
    if (!SD.exists("/.sdchk")) { File sf = SD.open("/.sdchk", FILE_WRITE); if (sf) { sf.print("ok"); sf.close(); } }
    g_sdOk = true;
  } else {
    Serial.println("SD not found");
  }

  build_home();
  build_settings();
  build_wifi();
  build_placeholder();
  build_fmt();
  build_games();

  g_prefs.begin("app", true);
  g_sleepSec = g_prefs.getInt("sleep", 30);
  if (g_sleepSec != 10 && g_sleepSec != 30 && g_sleepSec != 60) g_sleepSec = 30;
  g_prefs.end();
  g_prefs.begin("wifi", true);
  g_savedSSID = g_prefs.getString("ssid", "");
  g_savedPWD = g_prefs.getString("pwd", "");
  g_prefs.end();

  if (g_savedSSID.length()) { WiFi.mode(WIFI_STA); WiFi.begin(g_savedSSID.c_str(), g_savedPWD.c_str()); }
  lv_scr_load(scr_home);
  Serial.println("setup done");
  g_lastAct = millis();
  if (!g_sdOk) sd_warn_show();
}

static unsigned long g_lastBright = 0;
static unsigned long g_lastClock = 0;


static void boot_button_check() {
  static bool was = false;
  static unsigned long lastEvt = 0;
  bool pr = (digitalRead(0) == LOW);
  if (pr && !was && millis() - lastEvt > 200) {
    lastEvt = millis();
    if (g_sleeping) {
      g_sleeping = false; g_sleepStage = 0; g_lastTap = 0; g_lastAct = millis();
      g_ignoreTouch = true;
      ledcWrite(0, g_curBright);
      if (lv_scr_act()) lv_obj_invalidate(lv_scr_act());
      Serial.println("boot: wake");
    } else {
      go_sleep();
      Serial.println("boot: sleep");
    }
  }
  was = pr;
}

static void sd_tick() {
  if (g_sdOk && millis() - g_lastSdTry > 10000) {
    g_lastSdTry = millis();
    bool alive = false;
    File sdchk = SD.open("/.sdchk");
    if (sdchk) {
      int csz = sdchk.size();
      alive = (csz > 0) && (sdchk.read() >= 0);
      sdchk.close();
    }
    if (alive) g_sdFail = 0;
    else {
      g_sdFail++;
      Serial.print("sdchk fail "); Serial.println(g_sdFail);
      if (g_sdFail >= 3) { g_sdOk = false; g_sdFail = 0; Serial.println("SD lost"); SD.end(); sd_warn_show(); }
    }
  }
  if (!g_sdOk && millis() - g_lastSdTry > 3000) {
    g_lastSdTry = millis();
    if (sd_try_mount()) sd_on_mounted();
  }
}

void loop() {
  boot_button_check();
  sd_tick();
  if (g_sleeping) { delay(10); return; }
  if (g_comicMode) { comicTouchLoop(); delay(5); return; }
  lv_timer_handler();
  if (g_vibUntil && millis() >= g_vibUntil) { ledcWrite(1, 0); g_vibUntil = 0; }
  if (g_snOn && millis() - g_snLast >= 180) { g_snLast = millis(); snake_step(); }

  if (g_sleepStage == 0 && millis() - g_lastAct > (unsigned long)g_sleepSec * 600UL) { g_sleepStage = 1; ledcWrite(0, 30); Serial.println("screen dim"); }
  if (millis() - g_lastAct > (unsigned long)g_sleepSec * 1000UL) { go_sleep(); return; }

  if (g_sleepStage == 0 && g_autoBright && millis() - g_lastBright > 500) {
    g_lastBright = millis();
    long sum = 0; for (int i = 0; i < 4; i++) sum += analogRead(34);
    int raw = (int)(sum / 4);
    int v = map(raw, 0, 128, 255, 30);
    if (v < 30) v = 30;
    if (v > 255) v = 255;
    if (v != g_ldrSmooth) {
      g_ldrSmooth = v;
      bright_apply(v);
      sync_brightness_ui(v * 100 / 255);
      Serial.print("LDR raw="); Serial.print(raw); Serial.print(" -> bright="); Serial.println(v);
    }
  }

  if (millis() - g_lastClock > 1000) {
    g_lastClock = millis();
    time_t now = time(nullptr);
    if (now > 1700000000) {
      struct tm *tm = localtime(&now);
      char tb[8]; snprintf(tb, sizeof(tb), "%02d:%02d", tm->tm_hour, tm->tm_min);
      for (int i = 0; i < n_clock; i++) lv_label_set_text(lbl_clock[i], tb);
    }
  }

  // WiFi auto-login / NTP
  if (!g_wifiOff && g_savedSSID.length() && WiFi.status() != WL_CONNECTED && millis() - g_lastWifiTry > 10000) {
    g_lastWifiTry = millis();
    WiFi.begin(g_savedSSID.c_str(), g_savedPWD.c_str());
  }
  if (WiFi.status() == WL_CONNECTED && !g_ntpStarted) {
    g_ntpStarted = true;
    configTzTime("CST-8", "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
  }
  if (g_ntpStarted && !g_wifiOff && time(nullptr) > 1700000000) {
    if (g_ntpOkAt == 0) g_ntpOkAt = millis();
    else if (millis() - g_ntpOkAt > 3000) {
      Serial.println("NTP ok -> WiFi off");
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      g_wifiOff = true;
      g_ntpOkAt = 0;
    }
  }
  // USB power detect on IO22 (digital: HIGH = USB 5V present via divider)
  {
    static unsigned long lastUsb = 0;
    if (millis() - lastUsb > 500) {
      lastUsb = millis();
      bool u = digitalRead(22);
      if (u != g_usbPow) {
        g_usbPow = u;
        Serial.print("usb22="); Serial.println(u ? 1 : 0);
        updateBattUi(battPercent(g_battMv));
      }
    }
  }
  // battery voltage via IO35 (ADC1)
  if (WiFi.getMode() == WIFI_OFF && millis() - g_lastBatt > 5000) {
    g_lastBatt = millis();
    uint32_t sum = 0;
    for (int i = 0; i < 8; i++) sum += analogRead(BATT_ADC_PIN);
    uint32_t rawv = sum / 8;
    uint32_t mv = esp_adc_cal_raw_to_voltage(rawv, &g_adcChars);
    int vb = (int)(mv * 2);
    g_battMv = vb;
    int pct = battPercent(g_battMv);
    updateBattUi(pct);
    Serial.print("batt raw="); Serial.print(rawv);
    Serial.print(" adc mv="); Serial.print(mv);
    Serial.print(" vbat="); Serial.print(g_battMv);
    Serial.print(" pct="); Serial.println(pct);
  }

  // serial upload protocol: "MKDIR <path>" or "UP <path> <len>" + raw bytes
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.startsWith("MKDIR ")) {
      String pp = cmd.substring(6); pp.trim();
      SD.mkdir(pp);
      Serial.println("DIR OK");
    } else if (cmd.startsWith("UP ")) {
      int sp = cmd.lastIndexOf(' ');
      String path = cmd.substring(3, sp);
      int len = cmd.substring(sp + 1).toInt();
      Serial.print("UP start "); Serial.println(path);
      File uf = SD.open(path, FILE_WRITE);
      if (uf) {
        while (Serial.available()) Serial.read();
        uint8_t ubuf[512]; int bn = 0; int n = 0; unsigned long t0 = millis();
        while (n < len && millis() - t0 < 60000) {
          while (Serial.available() && n < len) {
            ubuf[bn++] = (uint8_t)Serial.read(); n++;
            if (bn == 512) { uf.write(ubuf, bn); bn = 0; }
          }
        }
        if (bn) uf.write(ubuf, bn);
        uf.close();
        if (n == len) Serial.println("UPOK"); else Serial.println("UPFAIL");
      } else Serial.println("UPFAIL open");
    }
  }

  delay(2);
}
