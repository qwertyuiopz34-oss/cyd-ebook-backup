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
static unsigned long g_gsBlockClickUntil = 0;
static int g_tpX = 0, g_tpY = 0;
static unsigned long g_tpLastSeen = 0;   /* 最后一次真正读到按压的 millis (电阻屏防抖) */
static bool g_tpDown = false;            /* 有效按压状态(含粘性保持) */
#define TP_STICKY_MS 60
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
static void home_xq_cb(lv_event_t *e);
static void home_m3_cb(lv_event_t *e);
static void home_mz_cb(lv_event_t *e);
static void home_jp_cb(lv_event_t *e);
static void home_td_cb(lv_event_t *e);
static void home_mc_cb(lv_event_t *e);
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
  static bool vibLastPressed = false;
  if (g_ignoreTouch) {
    if (!touch.Pressed()) g_ignoreTouch = false;
    data->state = LV_INDEV_STATE_REL;
    data->point.x = last_x; data->point.y = last_y;
    g_tpDown = false;
    return;
  }
  unsigned long now = millis();
  unsigned long prevSeen = g_tpLastSeen;
  bool rawP = touch.Pressed();
  bool down = false;
  if (rawP) {
    g_tpLastSeen = now;
    down = true;
    uint16_t tx = touch.X();
    uint16_t ty = touch.Y();
    int px = 239 - ty;
    int py = tx;
    if (px < 0) px = 0; if (px > 239) px = 239;
    if (py < 0) py = 0; if (py > 319) py = 319;
    last_x = px; last_y = py;
  } else if (g_tpLastSeen && (now - g_tpLastSeen) < TP_STICKY_MS) {
    down = true;   /* 电阻屏瞬时掉触：保持按住 + 沿用上次坐标 */
  }
  g_tpDown = down;
  if (down && !vibLastPressed && (now - prevSeen > 350UL)) vib_trigger(20);
  vibLastPressed = down;
  if (down) {
    if (g_sleepStage == 1) { g_sleepStage = 0; ledcWrite(0, g_curBright); Serial.println("screen undim"); }
    g_lastAct = now;
    data->state = LV_INDEV_STATE_PR;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
  data->point.x = last_x;
  data->point.y = last_y;
  g_tpX = last_x; g_tpY = last_y;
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
static void home_novel_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (g_pathCount <= 1) open_book(g_pathCount ? 0 : -1);
  else { build_booklist(); lv_scr_load(scr_booklist); }
}
static void home_settings_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return; lv_scr_load(scr_settings); }

static void show_placeholder(const char *txt) {
  if (lbl_placeholder_msg) lv_label_set_text(lbl_placeholder_msg, txt);
  lv_scr_load(scr_placeholder);
}
static void home_comic_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return; scanComics(); build_comiclist(); lv_scr_load(scr_comiclist); }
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
static std::vector<int> g_scanStart;
static std::vector<int> g_scanBase;
static int g_totalPages = 0;
static int g_pagesBeforeWin = 0;
static int g_pagesBeforeChap = 0;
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

static void scan_book_pages() {
  g_totalPages = 0; g_pagesBeforeWin = 0; g_pagesBeforeChap = 0;
  g_scanStart.clear(); g_scanBase.clear();
  if (g_bookIdx < 0) return;
  File f0 = SD.open(g_paths[g_bookIdx]);
  if (!f0) return;
  int fsz = (int)f0.size();
  f0.close();
  if (fsz <= 0) return;
  int saveStart = g_winStart, saveNext = g_winNext, saveSize = g_winFileSize;
  bool saveMore = g_winMore;
  lv_obj_t *ovl = lv_obj_create(lv_scr_act());
  lv_obj_set_size(ovl, 210, 74);
  lv_obj_center(ovl);
  lv_obj_set_style_bg_color(ovl, lv_color_hex(0x101820), 0);
  lv_obj_set_style_border_color(ovl, lv_color_hex(0x2F9BFF), 0);
  lv_obj_set_style_border_width(ovl, 2, 0);
  lv_obj_set_style_radius(ovl, 12, 0);
  lv_obj_clear_flag(ovl, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *lbl = lv_label_create(ovl);
  lv_obj_set_style_text_font(lbl, &font_multi16, 0);
  lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(lbl, "正在统计页数 0%");
  lv_obj_center(lbl);
  lv_refr_now(NULL);
  std::vector<String> tmp;
  int st = 0, guard = 0;
  while (st < fsz && guard < 5000) {
    guard++;
    {
      int pc = (int)((long long)st * 100 / fsz);
      if (pc > 99) pc = 99;
      char pb[48]; snprintf(pb, sizeof(pb), "正在统计页数 %d%%", pc);
      lv_label_set_text(lbl, pb);
      lv_refr_now(NULL);
    }
    String content;
    if (!load_window(g_bookIdx, st, content)) break;
    int consumed = g_winNext - st;
    if (consumed <= 0) break;
    splitChapters(content);
    int tot = 0;
    for (int i = 0; i < (int)g_chapters.size(); i++) { paginate(g_chapters[i].body, tmp); tot += (int)tmp.size(); }
    g_scanStart.push_back(st);
    g_scanBase.push_back(g_totalPages);
    g_totalPages += tot;
    st += consumed;
  }
  g_winStart = saveStart; g_winNext = saveNext; g_winFileSize = saveSize; g_winMore = saveMore;
  lv_obj_del(ovl);
  Serial.printf("[rdr] total pages=%d windows=%d\n", g_totalPages, (int)g_scanStart.size());
}

static int rdr_base_for_start(int st) {
  for (int i = 0; i < (int)g_scanStart.size(); i++) if (g_scanStart[i] == st) return g_scanBase[i];
  return 0;
}

static bool load_next_window() {
  if (g_bookIdx < 0 || !g_winMore) return false;
  g_pages.clear(); g_pages.shrink_to_fit();
  g_chapters.clear(); g_chapters.shrink_to_fit();
  String content;
  if (!load_window(g_bookIdx, g_winNext, content)) return false;
  g_pagesBeforeWin = rdr_base_for_start(g_winStart);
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
  g_pagesBeforeWin = rdr_base_for_start(g_winStart);
  splitChapters(content);
  content = String();
  g_winStarts.pop_back();
  g_chapter = 0; g_chapterTop = 0;
  gotoChapter(0, 9999);
  return true;
}

/* ---------- reading progress (stored on SD as /progress.txt) ---------- */
/* 新格式: path|winStart|chapter|page  (winStart=该窗口在文件中的字节起点) */
static unsigned long g_lastProgSave = 0;
static bool load_progress(const String &path, int &winStart, int &chap, int &page) {
  File f = SD.open("/progress.txt");
  if (!f) return false;
  bool found = false;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    int p1 = line.indexOf('|');
    if (p1 <= 0) continue;
    if (line.substring(0, p1) != path) continue;
    String rest = line.substring(p1 + 1);
    int p2 = rest.indexOf('|');
    if (p2 < 0) {
      int v = rest.toInt();
      winStart = 0; chap = v / 1000; page = v % 1000; found = true;
    } else {
      int p3 = rest.indexOf('|', p2 + 1);
      winStart = rest.substring(0, p2).toInt();
      chap = rest.substring(p2 + 1, (p3 < 0) ? rest.length() : p3).toInt();
      page = (p3 < 0) ? 0 : rest.substring(p3 + 1).toInt();
      found = true;
    }
  }
  f.close();
  return found;
}

static void save_progress(const String &path, int winStart, int chap, int page) {
  String lines[40]; int n = 0;
  File f = SD.open("/progress.txt");
  if (f) {
    while (f.available() && n < 40) {
      String line = f.readStringUntil('\n'); line.trim();
      if (line.length() == 0) continue;
      int p1 = line.indexOf('|');
      if (p1 <= 0) continue;
      if (line.substring(0, p1) == path) continue;
      lines[n++] = line;
    }
    f.close();
  }
  if (n >= 40) n = 39;
  lines[n] = path + "|" + String(winStart) + "|" + String(chap) + "|" + String(page);
  n++;
  File w = SD.open("/progress.txt", FILE_WRITE);
  if (w) {
    for (int i = 0; i < n; i++) w.println(lines[i]);
    w.close();
  }
}

static void save_progress_now() {
  if (!g_bookPath.length() || g_bookIdx < 0) return;
  save_progress(g_bookPath, g_winStart, g_chapter, g_page);
}

static void show_page() {
  if (g_page < 0) g_page = 0;
  if (g_page >= (int)g_pages.size()) g_page = (int)g_pages.size() - 1;
  lv_label_set_text(lbl_text, g_pages[g_page].c_str());
  if (lbl_chapter) lv_label_set_text(lbl_chapter, g_chapters[g_chapter].title.c_str());
  if (lbl_pageind) {
    char st[48];
    if (g_totalPages > 0) {
      int cur = g_pagesBeforeWin + g_pagesBeforeChap + g_page + 1;
      if (cur < 1) cur = 1;
      if (cur > g_totalPages) cur = g_totalPages;
      int pct = (int)((long long)cur * 100 / g_totalPages);
      snprintf(st, sizeof(st), "第 %d / %d 页  %d%%", cur, g_totalPages, pct);
    } else if (g_winFileSize > 0) {
      int pct = (int)((long long)g_winStart * 100 / g_winFileSize);
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
      snprintf(st, sizeof(st), "第 %d / %d 页  %d%%", g_page + 1, (int)g_pages.size(), pct);
    } else {
      snprintf(st, sizeof(st), "第 %d / %d 页", g_page + 1, (int)g_pages.size());
    }
    lv_label_set_text(lbl_pageind, st);
  }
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
  save_progress_now();
  g_loadedChapter = g_chapter; g_loadedPage = g_page;
  if (g_pathCount > 1) { build_booklist(); lv_scr_load(scr_booklist); }
  else lv_scr_load(scr_home);
  if (scr_reader) { purge_status(scr_reader); lv_obj_del(scr_reader); scr_reader = NULL; lbl_text = NULL; lbl_chapter = NULL; lbl_pageind = NULL; slider_reader = NULL; }
  g_pages.clear(); g_pages.shrink_to_fit();
  g_chapters.clear(); g_chapters.shrink_to_fit();
}
static void reader_settings_cb(lv_event_t *e) { lv_scr_load(scr_settings); }
static void reader_save_cb(lv_event_t *e) {
  save_progress_now();
  if (lbl_pageind) lv_label_set_text(lbl_pageind, "已保存");
  Serial.println("reader: progress saved (manual)");
}

static lv_obj_t *g_oldReaderScr = NULL;

static void gotoChapter(int ci, int pg) {
  if (ci < 0) ci = 0;
  if (ci >= (int)g_chapters.size()) ci = (int)g_chapters.size() - 1;
  g_chapter = ci;
  paginate(g_chapters[ci].body, g_pages);
  g_pagesBeforeChap = 0;
  if (ci > 0) {
    std::vector<String> tmp2;
    for (int k = 0; k < ci; k++) { paginate(g_chapters[k].body, tmp2); g_pagesBeforeChap += (int)tmp2.size(); }
  }
  if (pg == 9999) g_page = (int)g_pages.size() - 1;
  else g_page = pg;
  if (g_page < 0) g_page = 0;
  if (g_page >= (int)g_pages.size()) g_page = (int)g_pages.size() - 1;
  build_reader_screen();
  show_page();
  lv_scr_load(scr_reader);
  if (g_oldReaderScr) { lv_obj_del(g_oldReaderScr); g_oldReaderScr = NULL; }
  Serial.printf("[rdr] ch=%d pg=%d pages=%d win=%d total=%d base=%d heap=%d\n", g_chapter, g_page, (int)g_pages.size(), g_winStart, g_totalPages, g_pagesBeforeWin, ESP.getFreeHeap());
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
  lv_obj_set_size(slider_reader, 44, 10);
  lv_obj_set_pos(slider_reader, 62, 286);
  lv_slider_set_range(slider_reader, 0, 100);
  lv_slider_set_value(slider_reader, g_manualLevel * 100 / 255, LV_ANIM_OFF);
  lv_obj_add_event_cb(slider_reader, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
  mk_fmt_btn(scr_reader, 110, 272, 46, 36, 0x26313E, "保存", reader_save_cb);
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
  int savedWin = 0, savedChap = 0, savedPage = 0;
  if (idx < 0) {
    content = SAMPLE_TEXT;
    g_title = "样本";
    g_bookIdx = -1; g_winMore = false; g_winNext = 0; g_winFileSize = 0;
    g_winStarts.clear();
    g_bookPath = "";
    g_totalPages = 0; g_pagesBeforeWin = 0; g_pagesBeforeChap = 0;
    g_scanStart.clear(); g_scanBase.clear();
  } else {
    g_bookIdx = idx;
    g_title = g_paths[idx];
    int slash = g_title.lastIndexOf('/');
    if (slash >= 0) g_title = g_title.substring(slash + 1);
    g_bookPath = g_paths[idx];
    if (load_progress(g_bookPath, savedWin, savedChap, savedPage)) {
      if (savedWin < 0) savedWin = 0;
      if (savedChap < 0) savedChap = 0;
      if (savedPage < 0) savedPage = 0;
    }
    scan_book_pages();
    if (savedWin > 0 && !load_window(idx, savedWin, content)) { savedWin = 0; savedChap = 0; savedPage = 0; }
    if (savedWin == 0) { if (!load_window(idx, 0, content)) return; }
    g_winStarts.clear(); g_winStarts.push_back(savedWin);
    g_pagesBeforeWin = rdr_base_for_start(g_winStart);
  }
  splitChapters(content);
  content = String();
  g_loadedChapter = savedChap; g_loadedPage = savedPage;
  if (g_loadedChapter >= (int)g_chapters.size()) g_loadedChapter = 0;
  g_chapter = g_loadedChapter;
  g_chapterTop = (g_chapter / 5) * 5;
  gotoChapter(g_loadedChapter, g_loadedPage);
  g_lastProgSave = millis();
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

static void home_draw_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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

static void home_snake_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_snake) build_snake_screen();
  if (scr_snake) { snake_reset(); lv_scr_load(scr_snake); }
}



/* ---------- games menu (游戏) ---------- */
static void home_games_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return; lv_scr_load(scr_games); }
static void games_back_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return; lv_scr_load(scr_home); }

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

/* 游戏列表：手动滚动 + 惯性（方向反转：手指往上滑 = 列表往上走） */
static lv_timer_t *g_gsTimer = NULL;
static bool g_gsDown = false, g_gsDrag = false;
static int g_gsLastY = 0;
static float g_gsVel = 0;

static void games_scroll_tick(lv_timer_t *t) {
  if (!scr_games || lv_scr_act() != scr_games) return;
  if (g_tpDown) {
    if (!g_gsDown) { g_gsDown = true; g_gsDrag = false; g_gsLastY = g_tpY; g_gsVel = 0; }
    int dy = g_tpY - g_gsLastY;
    if (dy != 0) {
      g_gsLastY = g_tpY;
      if (!g_gsDrag && abs(dy) > 3) g_gsDrag = true;
      if (g_gsDrag) {
        int y = lv_obj_get_scroll_y(scr_games);
        lv_obj_scroll_to_y(scr_games, y + dy, LV_ANIM_OFF);
        g_gsVel = g_gsVel * 0.5f + (float)dy * 0.5f;
        g_gsBlockClickUntil = millis() + 250;
      }
    }
  } else if (g_gsDown) {
    g_gsDown = false;
    if (!g_gsDrag) g_gsVel = 0;
    g_gsDrag = false;
  }
  if (!g_tpDown && fabsf(g_gsVel) >= 0.5f) {
    int y = lv_obj_get_scroll_y(scr_games);
    lv_obj_scroll_to_y(scr_games, y + (int)g_gsVel, LV_ANIM_OFF);
    g_gsVel *= 0.90f;
    if (fabsf(g_gsVel) < 0.5f) g_gsVel = 0;
  }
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
  game_menu_tile(scr_games, tx, ty + 260, tw, th, "象棋", 0xFFA040, home_xq_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 260, tw, th, "消消乐", 0x60FF80, home_m3_cb);
  game_menu_tile(scr_games, tx, ty + 312, tw, th, "迷宫", 0x4CC9F0, home_mz_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 312, tw, th, "跳一跳", 0xFF8C42, home_jp_cb);
  game_menu_tile(scr_games, tx, ty + 364, tw, th, "保卫萝卜", 0xFF8C42, home_td_cb);
  game_menu_tile(scr_games, tx + tw + 8, ty + 364, tw, th, "我的世界", 0x60FF80, home_mc_cb);
  lv_obj_clear_flag(scr_games, LV_OBJ_FLAG_SCROLLABLE);
  if (!g_gsTimer) g_gsTimer = lv_timer_create(games_scroll_tick, 20, NULL);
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
    vib_trigger(150);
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

static void home_gomoku_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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
    vib_trigger(150);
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

static void home_mines_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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

static void home_2048_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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

static void home_tetris_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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

static void home_breakout_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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
    vib_trigger(150);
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

static void home_sokoban_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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
  if (w) { lv_label_set_text(lbl_tttStatus, w == 1 ? "X 胜！" : "O 胜！"); vib_trigger(150); return; }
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

static void home_ttt_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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
        vib_trigger(150);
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

static void home_mm_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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
    vib_trigger(150);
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

static void home_kl_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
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

/* ================= 新游戏: 消消乐 ================= */
#define M3_C 6
#define M3_R 7
#define M3_N (M3_C * M3_R)
#define M3_W 90
#define M3_H 108
static lv_obj_t *scr_m3 = NULL;
static lv_obj_t *m3_cv = NULL;
static uint16_t *g_m3Buf = NULL;
static lv_obj_t *lbl_m3Score = NULL;
static int8_t g_m3[M3_N];
static int g_m3Sel = -1;
static int g_m3Score = 0;
static const uint32_t M3_COL[3] = { 0xFF5A5A, 0xFFD040, 0x4CC9F0 };
static bool g_m3Anim = false;
static unsigned long g_m3AnimT = 0;
static bool g_m3Mark[M3_N];
static lv_timer_t *g_m3AnimTimer = NULL;

static void m3_put(int x, int y, uint16_t c) { if (x < 0 || x >= M3_W || y < 0 || y >= M3_H) return; g_m3Buf[y * M3_W + x] = c; }

static void m3_draw() {
  if (!m3_cv || !g_m3Buf) return;
  uint16_t bg = lv_color_hex(0x141E2A).full;
  for (int i = 0; i < M3_W * M3_H; i++) g_m3Buf[i] = bg;
  for (int i = 0; i < M3_N; i++) {
    if (g_m3[i] < 0) continue;
    int x = (i % M3_C) * 15, y = (i / M3_C) * 15;
    uint16_t c = lv_color_hex(M3_COL[g_m3[i]]).full;
    if (g_m3Mark[i]) {
      unsigned long el = millis() - g_m3AnimT;
      c = lv_color_hex(((el / 60) & 1) ? 0xFFFFFF : 0xFFF2A0).full;
    }
    if (i == g_m3Sel) {
      for (int yy = 0; yy < 15; yy++) for (int xx = 0; xx < 15; xx++) m3_put(x + xx, y + yy, lv_color_hex(0xFFFFFF).full);
      for (int yy = 2; yy < 13; yy++) for (int xx = 2; xx < 13; xx++) m3_put(x + xx, y + yy, c);
    } else {
      for (int yy = 1; yy < 14; yy++) for (int xx = 1; xx < 14; xx++) m3_put(x + xx, y + yy, c);
    }
  }
  lv_obj_invalidate(m3_cv);
}

static void m3_sync() {
  if (lbl_m3Score) { char b[32]; snprintf(b, sizeof(b), "分数 %d", g_m3Score); lv_label_set_text(lbl_m3Score, b); }
  m3_draw();
}

static int m3_find(bool *mark) {
  int cnt = 0;
  for (int y = 0; y < M3_R; y++) {
    int run = 1;
    for (int x = 1; x <= M3_C; x++) {
      bool same = (x < M3_C) && (g_m3[y * M3_C + x] >= 0) && (g_m3[y * M3_C + x] == g_m3[y * M3_C + x - 1]);
      if (same) run++;
      else {
        if (run >= 3) for (int k = x - run; k < x; k++) { int i = y * M3_C + k; if (!mark[i]) { mark[i] = true; cnt++; } }
        run = 1;
      }
    }
  }
  for (int x = 0; x < M3_C; x++) {
    int run = 1;
    for (int y = 1; y <= M3_R; y++) {
      bool same = (y < M3_R) && (g_m3[y * M3_C + x] >= 0) && (g_m3[y * M3_C + x] == g_m3[(y - 1) * M3_C + x]);
      if (same) run++;
      else {
        if (run >= 3) for (int k = y - run; k < y; k++) { int i = k * M3_C + x; if (!mark[i]) { mark[i] = true; cnt++; } }
        run = 1;
      }
    }
  }
  return cnt;
}

static bool m3_has_match() { bool mark[M3_N]; memset(mark, 0, sizeof(mark)); return m3_find(mark) > 0; }

static void m3_collapse() {
  for (int x = 0; x < M3_C; x++) {
    int w = M3_R - 1;
    for (int y = M3_R - 1; y >= 0; y--) {
      int v = g_m3[y * M3_C + x];
      if (v >= 0) { g_m3[w * M3_C + x] = (int8_t)v; if (w != y) g_m3[y * M3_C + x] = -1; w--; }
    }
    for (int y = w; y >= 0; y--) g_m3[y * M3_C + x] = (int8_t)random(3);
  }
}

static void m3_resolve() {
  for (;;) {
    bool mark[M3_N]; memset(mark, 0, sizeof(mark));
    int c = m3_find(mark);
    if (c == 0) break;
    g_m3Score += c;
    for (int i = 0; i < M3_N; i++) if (mark[i]) g_m3[i] = -1;
    m3_collapse();
  }
}

static bool m3_any_move() {
  for (int i = 0; i < M3_N; i++) {
    int x = i % M3_C, y = i / M3_C;
    if (x + 1 < M3_C) {
      int t = g_m3[i]; g_m3[i] = g_m3[i + 1]; g_m3[i + 1] = (int8_t)t;
      bool ok = m3_has_match();
      t = g_m3[i]; g_m3[i] = g_m3[i + 1]; g_m3[i + 1] = (int8_t)t;
      if (ok) return true;
    }
    if (y + 1 < M3_R) {
      int j = i + M3_C;
      int t = g_m3[i]; g_m3[i] = g_m3[j]; g_m3[j] = (int8_t)t;
      bool ok = m3_has_match();
      t = g_m3[i]; g_m3[i] = g_m3[j]; g_m3[j] = (int8_t)t;
      if (ok) return true;
    }
  }
  return false;
}

static void m3_fill_nomatch() {
  for (int i = 0; i < M3_N; i++) {
    int x = i % M3_C, y = i / M3_C;
    for (;;) {
      int v = (int)random(3);
      if (x >= 2 && g_m3[i - 1] == v && g_m3[i - 2] == v) continue;
      if (y >= 2 && g_m3[i - M3_C] == v && g_m3[i - 2 * M3_C] == v) continue;
      g_m3[i] = (int8_t)v; break;
    }
  }
}

static void m3_reset() {
  if (g_m3AnimTimer) { lv_timer_del(g_m3AnimTimer); g_m3AnimTimer = NULL; }
  g_m3Anim = false;
  memset(g_m3Mark, 0, sizeof(g_m3Mark));
  for (int attempt = 0; attempt < 50; attempt++) {
    m3_fill_nomatch();
    if (m3_any_move()) break;
  }
  g_m3Score = 0; g_m3Sel = -1;
  m3_sync();
}

static void m3_finish() {
  int guard = 0;
  while (!m3_any_move() && guard < 30) {
    guard++;
    do { for (int k = 0; k < M3_N; k++) g_m3[k] = (int8_t)random(3); } while (m3_has_match());
  }
  m3_sync();
}

static void m3_anim_timer_cb(lv_timer_t *t) {
  if (!g_m3Anim) return;
  if (millis() - g_m3AnimT >= 220) {
    int cnt = 0;
    for (int i = 0; i < M3_N; i++) if (g_m3Mark[i]) { g_m3[i] = -1; cnt++; }
    g_m3Score += cnt;
    m3_collapse();
    memset(g_m3Mark, 0, sizeof(g_m3Mark));
    int c = m3_find(g_m3Mark);
    if (c > 0) { g_m3AnimT = millis(); }
    else {
      g_m3Anim = false;
      if (g_m3AnimTimer) { lv_timer_del(g_m3AnimTimer); g_m3AnimTimer = NULL; }
      m3_finish();
      return;
    }
  }
  m3_sync();
}

static void m3_begin_resolve() {
  memset(g_m3Mark, 0, sizeof(g_m3Mark));
  int c = m3_find(g_m3Mark);
  if (c == 0) { m3_finish(); return; }
  vib_trigger(50);
  g_m3Anim = true;
  g_m3AnimT = millis();
  if (!g_m3AnimTimer) g_m3AnimTimer = lv_timer_create(m3_anim_timer_cb, 30, NULL);
  m3_sync();
}

static void m3_tap_cb(lv_event_t *e) {
  if (g_m3Anim) return;
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt;
  lv_indev_get_point(indev, &pt);
  if (pt.x < 30 || pt.x >= 210 || pt.y < 54 || pt.y >= 270) return;
  int c = ((int)pt.x - 30) / 30, r = ((int)pt.y - 54) / 30;
  int i = r * M3_C + c;
  if (i < 0 || i >= M3_N) return;
  if (g_m3Sel < 0) { g_m3Sel = i; m3_sync(); return; }
  if (g_m3Sel == i) { g_m3Sel = -1; m3_sync(); return; }
  int a = g_m3Sel, b = i;
  int ax = a % M3_C, ay = a / M3_C, bx = b % M3_C, by = b / M3_C;
  if (abs(ax - bx) + abs(ay - by) != 1) { g_m3Sel = i; m3_sync(); return; }
  int t = g_m3[a]; g_m3[a] = g_m3[b]; g_m3[b] = (int8_t)t;
  if (!m3_has_match()) { t = g_m3[a]; g_m3[a] = g_m3[b]; g_m3[b] = (int8_t)t; g_m3Sel = -1; m3_sync(); return; }
  g_m3Sel = -1;
  m3_begin_resolve();
}

static void m3_exit_cb(lv_event_t *e) {
  if (g_m3AnimTimer) { lv_timer_del(g_m3AnimTimer); g_m3AnimTimer = NULL; }
  g_m3Anim = false;
  lv_scr_load(scr_games);
  purge_status(scr_m3); lv_obj_del(scr_m3); scr_m3 = NULL;
  m3_cv = NULL; lbl_m3Score = NULL;
  if (g_m3Buf) { free(g_m3Buf); g_m3Buf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}
static void m3_restart_cb(lv_event_t *e) { m3_reset(); }

static void build_m3_screen() {
  if (scr_m3) return;
  g_m3Buf = (uint16_t *)malloc(M3_W * M3_H * 2);
  if (!g_m3Buf) { Serial.println("m3 malloc FAIL"); return; }
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[m3] before lvfree=%d frag=%d%% heap=%d\n", (int)mm.free_size, (int)mm.frag_pct, ESP.getFreeHeap()); }
  scr_m3 = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_m3, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_m3, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_m3);
  mk_fmt_btn(scr_m3, 2, 22, 56, 26, 0x2F9BFF, "返回", m3_exit_cb);
  mk_label(scr_m3, "消消乐", &font_multi16, 0xFFFFFF, 70, 26);
  mk_fmt_btn(scr_m3, 180, 22, 56, 26, 0x26313E, "重开", m3_restart_cb);

  m3_cv = lv_canvas_create(scr_m3);
  lv_canvas_set_buffer(m3_cv, g_m3Buf, M3_W, M3_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(m3_cv, 75, 108);
  lv_img_set_zoom(m3_cv, 512);

  lv_obj_t *ov = lv_obj_create(scr_m3);
  lv_obj_set_pos(ov, 30, 54);
  lv_obj_set_size(ov, 180, 216);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, m3_tap_cb, LV_EVENT_PRESSED, NULL);

  lbl_m3Score = mk_label(scr_m3, "分数 0", &font_multi16, 0xFFD040, 86, 276);
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[m3] after lvfree=%d frag=%d%% heap=%d\n", (int)mm.free_size, (int)mm.frag_pct, ESP.getFreeHeap()); }
}

static void home_m3_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_m3) build_m3_screen();
  if (scr_m3) { m3_reset(); lv_scr_load(scr_m3); }
}

/* ================= 新游戏: 迷宫 ================= */
#define MZ_C 8
#define MZ_R 10
#define MZ_W (MZ_C * 10)
#define MZ_H (MZ_R * 10)
static lv_obj_t *scr_mz = NULL;
static lv_obj_t *mz_cv = NULL;
static uint16_t *g_mzBuf = NULL;
static uint8_t g_mzW[MZ_C * MZ_R];
static uint8_t g_mzVis[MZ_C * MZ_R];
static int g_mzX = 0, g_mzY = 0;
static bool g_mzShowAns = false;
static lv_obj_t *lbl_mzMsg = NULL;

static void mz_carve(int x, int y) {
  g_mzVis[y * MZ_C + x] = 1;
  int dirs[4] = {0, 1, 2, 3};
  for (int i = 3; i > 0; i--) { int j = random(i + 1); int t = dirs[i]; dirs[i] = dirs[j]; dirs[j] = t; }
  for (int k = 0; k < 4; k++) {
    int d = dirs[k], nx = x, ny = y;
    if (d == 0) ny--; else if (d == 1) nx++; else if (d == 2) ny++; else nx--;
    if (nx < 0 || nx >= MZ_C || ny < 0 || ny >= MZ_R) continue;
    if (g_mzVis[ny * MZ_C + nx]) continue;
    int ci = y * MZ_C + x, ni = ny * MZ_C + nx;
    if (d == 0) { g_mzW[ci] &= ~1; g_mzW[ni] &= ~4; }
    else if (d == 1) { g_mzW[ci] &= ~2; g_mzW[ni] &= ~8; }
    else if (d == 2) { g_mzW[ci] &= ~4; g_mzW[ni] &= ~1; }
    else { g_mzW[ci] &= ~8; g_mzW[ni] &= ~2; }
    mz_carve(nx, ny);
  }
}

static void mz_gen() {
  memset(g_mzW, 0x0F, sizeof(g_mzW));
  memset(g_mzVis, 0, sizeof(g_mzVis));
  g_mzX = 0; g_mzY = 0;
  g_mzShowAns = false;
  mz_carve(0, 0);
  if (lbl_mzMsg) lv_label_set_text(lbl_mzMsg, "点格子或滑动");
}

static int mz_prev[MZ_C * MZ_R];
static bool mz_solve() {
  int q[MZ_C * MZ_R]; int qh = 0, qt = 0;
  memset(mz_prev, 0xFF, sizeof(mz_prev));
  int start = g_mzY * MZ_C + g_mzX;
  q[qt++] = start; mz_prev[start] = -2;
  while (qh < qt) {
    int cur = q[qh++];
    int cx = cur % MZ_C, cy = cur / MZ_C;
    if (cx == MZ_C - 1 && cy == MZ_R - 1) break;
    int w = g_mzW[cur];
    for (int d = 0; d < 4; d++) {
      int nx = cx, ny = cy;
      if (d == 0) { if (w & 1) continue; ny--; }
      else if (d == 1) { if (w & 2) continue; nx++; }
      else if (d == 2) { if (w & 4) continue; ny++; }
      else { if (w & 8) continue; nx--; }
      if (nx < 0 || nx >= MZ_C || ny < 0 || ny >= MZ_R) continue;
      int ni = ny * MZ_C + nx;
      if (mz_prev[ni] != -1) continue;
      mz_prev[ni] = cur; q[qt++] = ni;
    }
  }
  return mz_prev[MZ_R * MZ_C - 1] != -1;
}

static void mz_put(int x, int y, uint16_t c) { if (x < 0 || x >= MZ_W || y < 0 || y >= MZ_H) return; g_mzBuf[y * MZ_W + x] = c; }
static void mz_hline(int x0, int x1, int y, uint16_t c) { for (int x = x0; x <= x1; x++) mz_put(x, y, c); }
static void mz_vline(int x, int y0, int y1, uint16_t c) { for (int y = y0; y <= y1; y++) mz_put(x, y, c); }

static void mz_draw() {
  if (!mz_cv || !g_mzBuf) return;
  uint16_t bg = lv_color_hex(0x111820).full;
  uint16_t wallc = lv_color_hex(0x6FA8FF).full;
  for (int i = 0; i < MZ_W * MZ_H; i++) g_mzBuf[i] = bg;
  for (int r = 0; r < MZ_R; r++) for (int c = 0; c < MZ_C; c++) {
    int w = g_mzW[r * MZ_C + c], x = c * 10, y = r * 10;
    if (w & 1) mz_hline(x, x + 10, y, wallc);
    if (w & 2) mz_vline(x + 10, y, y + 10, wallc);
    if (w & 4) mz_hline(x, x + 10, y + 10, wallc);
    if (w & 8) mz_vline(x, y, y + 10, wallc);
  }
  if (g_mzShowAns && mz_solve()) {
    int cur = MZ_R * MZ_C - 1;
    while (cur >= 0) {
      int cx = cur % MZ_C, cy = cur / MZ_C;
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) mz_put(cx * 10 + 5 + dx, cy * 10 + 5 + dy, lv_color_hex(0xFF6060).full);
      int pv = mz_prev[cur];
      if (pv < 0) break;
      cur = pv;
    }
  }
  for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
    if (dx * dx + dy * dy <= 4) mz_put((MZ_C - 1) * 10 + 5 + dx, (MZ_R - 1) * 10 + 5 + dy, lv_color_hex(0x60FF80).full);
  for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++)
    if (dx * dx + dy * dy <= 9) mz_put(g_mzX * 10 + 5 + dx, g_mzY * 10 + 5 + dy, lv_color_hex(0xFFD040).full);
  lv_obj_invalidate(mz_cv);
}

static void mz_move(int dx, int dy) {
  int nx = g_mzX + dx, ny = g_mzY + dy;
  if (nx < 0 || nx >= MZ_C || ny < 0 || ny >= MZ_R) return;
  int w = g_mzW[g_mzY * MZ_C + g_mzX];
  if (dx == 1 && (w & 2)) return;
  if (dx == -1 && (w & 8)) return;
  if (dy == 1 && (w & 4)) return;
  if (dy == -1 && (w & 1)) return;
  g_mzX = nx; g_mzY = ny;
  g_mzShowAns = false;
  if (nx == MZ_C - 1 && ny == MZ_R - 1) { if (lbl_mzMsg) lv_label_set_text(lbl_mzMsg, "到达终点! 按重开再来"); }
  mz_draw();
}

static void mz_left_cb(lv_event_t *e) { mz_move(-1, 0); }
static void mz_up_cb(lv_event_t *e) { mz_move(0, -1); }
static void mz_down_cb(lv_event_t *e) { mz_move(0, 1); }
static void mz_right_cb(lv_event_t *e) { mz_move(1, 0); }
static void mz_ans_cb(lv_event_t *e) { g_mzShowAns = !g_mzShowAns; mz_draw(); }
static void mz_restart_cb(lv_event_t *e) { mz_gen(); mz_draw(); }
static void mz_exit_cb(lv_event_t *e) {
  lv_scr_load(scr_games);
  purge_status(scr_mz); lv_obj_del(scr_mz); scr_mz = NULL; mz_cv = NULL; lbl_mzMsg = NULL;
  if (g_mzBuf) { free(g_mzBuf); g_mzBuf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static lv_point_t g_mzPressPt;
static bool g_mzPressed = false;

static void mz_board_press_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_indev_get_point(indev, &g_mzPressPt);
  g_mzPressed = true;
}

static void mz_board_release_cb(lv_event_t *e) {
  if (!g_mzPressed) return;
  g_mzPressed = false;
  lv_indev_t *indev = lv_indev_get_act();
  if (!indev) return;
  lv_point_t pt;
  lv_indev_get_point(indev, &pt);
  int dx = pt.x - g_mzPressPt.x;
  int dy = pt.y - g_mzPressPt.y;
  int adx = abs(dx), ady = abs(dy);
  if (adx >= ady) {
    if (adx >= 28) { mz_move(dx > 0 ? 1 : -1, 0); return; }
  } else {
    if (ady >= 28) { mz_move(0, dy > 0 ? 1 : -1); return; }
  }
  /* 轻点：点在相邻格子就朝那个方向走一步 */
  if (pt.x >= 40 && pt.x < 200 && pt.y >= 54 && pt.y < 254) {
    int c = (pt.x - 40) / 20, r = (pt.y - 54) / 20;
    int ddx = c - g_mzX, ddy = r - g_mzY;
    if (abs(ddx) + abs(ddy) == 1) mz_move(ddx, ddy);
  }
}

static void build_mz_screen() {
  if (scr_mz) return;
  g_mzBuf = (uint16_t *)malloc(MZ_W * MZ_H * 2);
  if (!g_mzBuf) { Serial.println("mz malloc FAIL"); return; }
  scr_mz = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_mz, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_mz, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_mz);
  mk_fmt_btn(scr_mz, 2, 22, 56, 26, 0x2F9BFF, "返回", mz_exit_cb);
  mk_label(scr_mz, "迷宫", &font_multi16, 0xFFFFFF, 68, 26);
  mk_fmt_btn(scr_mz, 126, 22, 50, 26, 0x26313E, "答案", mz_ans_cb);
  mk_fmt_btn(scr_mz, 180, 22, 56, 26, 0x26313E, "重开", mz_restart_cb);

  mz_cv = lv_canvas_create(scr_mz);
  lv_canvas_set_buffer(mz_cv, g_mzBuf, MZ_W, MZ_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(mz_cv, 80, 104);
  lv_img_set_zoom(mz_cv, 512);

  lv_obj_t *mzov = lv_obj_create(scr_mz);
  lv_obj_set_pos(mzov, 40, 54);
  lv_obj_set_size(mzov, 160, 200);
  lv_obj_set_style_bg_opa(mzov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(mzov, 0, 0);
  lv_obj_set_style_pad_all(mzov, 0, 0);
  lv_obj_clear_flag(mzov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(mzov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(mzov, mz_board_press_cb, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(mzov, mz_board_release_cb, LV_EVENT_RELEASED, NULL);

  mk_fmt_btn(scr_mz, 4, 264, 52, 34, 0x26313E, "左", mz_left_cb);
  mk_fmt_btn(scr_mz, 62, 264, 52, 34, 0x26313E, "上", mz_up_cb);
  mk_fmt_btn(scr_mz, 120, 264, 52, 34, 0x26313E, "下", mz_down_cb);
  mk_fmt_btn(scr_mz, 178, 264, 52, 34, 0x26313E, "右", mz_right_cb);
  lbl_mzMsg = mk_label(scr_mz, "点格子或滑动", &font_multi16, 0x9FB0C0, 20, 300);
  lv_obj_set_width(lbl_mzMsg, 200); lv_obj_set_style_text_align(lbl_mzMsg, LV_TEXT_ALIGN_CENTER, 0);
}

static void home_mz_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_mz) build_mz_screen();
  if (scr_mz) { mz_gen(); mz_draw(); lv_scr_load(scr_mz); }
}

/* ================= 新游戏: 象棋 ================= */
#define XQ_R 10
#define XQ_C 9
#define XQ_N (XQ_R * XQ_C)
#define XQ_W 110
#define XQ_H 120
static lv_obj_t *scr_xq = NULL;
static lv_obj_t *xq_cv = NULL;
static uint16_t *g_xqBuf = NULL;
static lv_obj_t *xqLbl[32];   /* 只建 32 个棋子 label，每步复用（省 LVGL 池） */
static lv_obj_t *lbl_xqStatus = NULL;
static int8_t g_xq[XQ_N];
static int g_xqSel = -1;
static int g_xqTurn = 1;
static bool g_xqOver = false;
static lv_obj_t *lbl_xqMode = NULL;
static int g_xqMode = 0;            /* 0 双人  1 人机(玩家红, 电脑黑) */
static lv_timer_t *g_xqAiTimer = NULL;

static const char *XQ_NAME[15] = { "", "帅", "仕", "相", "车", "马", "炮", "兵", "将", "士", "象", "车", "马", "炮", "卒" };

static void xq_put(int x, int y, uint16_t c) { if (x < 0 || x >= XQ_W || y < 0 || y >= XQ_H) return; g_xqBuf[y * XQ_W + x] = c; }

static void xq_setup_board() {
  memset(g_xq, 0, sizeof(g_xq));
  g_xq[0 * 9 + 0] = 11; g_xq[0 * 9 + 1] = 12; g_xq[0 * 9 + 2] = 10; g_xq[0 * 9 + 3] = 9; g_xq[0 * 9 + 4] = 8; g_xq[0 * 9 + 5] = 9; g_xq[0 * 9 + 6] = 10; g_xq[0 * 9 + 7] = 12; g_xq[0 * 9 + 8] = 11;
  g_xq[2 * 9 + 1] = 13; g_xq[2 * 9 + 7] = 13;
  for (int c = 0; c < 9; c += 2) g_xq[3 * 9 + c] = 14;
  g_xq[9 * 9 + 0] = 4; g_xq[9 * 9 + 1] = 5; g_xq[9 * 9 + 2] = 3; g_xq[9 * 9 + 3] = 2; g_xq[9 * 9 + 4] = 1; g_xq[9 * 9 + 5] = 2; g_xq[9 * 9 + 6] = 3; g_xq[9 * 9 + 7] = 5; g_xq[9 * 9 + 8] = 4;
  g_xq[7 * 9 + 1] = 6; g_xq[7 * 9 + 7] = 6;
  for (int c = 0; c < 9; c += 2) g_xq[6 * 9 + c] = 7;
  g_xqSel = -1; g_xqTurn = 1; g_xqOver = false;
}

static int xq_between(int fr, int fc, int tr, int tc) {
  int cnt = 0;
  if (fr == tr) { int a = min(fc, tc) + 1, b = max(fc, tc); for (int c = a; c < b; c++) if (g_xq[fr * 9 + c]) cnt++; }
  else if (fc == tc) { int a = min(fr, tr) + 1, b = max(fr, tr); for (int r = a; r < b; r++) if (g_xq[r * 9 + fc]) cnt++; }
  return cnt;
}

static bool xq_can_move(int from, int to) {
  if (from == to) return false;
  int p = g_xq[from]; if (p == 0) return false;
  int q = g_xq[to];
  if (q && ((p <= 7) == (q <= 7))) return false;
  int fr = from / 9, fc = from % 9, tr = to / 9, tc = to % 9;
  int dr = tr - fr, dc = tc - fc, adr = abs(dr), adc = abs(dc);
  if (p == 1 || p == 8) {
    if (fc == tc && q == (p == 1 ? 8 : 1)) return xq_between(fr, fc, tr, tc) == 0;
    if (adr + adc != 1) return false;
    if (p == 1) return (tc >= 3 && tc <= 5 && tr >= 7 && tr <= 9);
    return (tc >= 3 && tc <= 5 && tr >= 0 && tr <= 2);
  }
  if (p == 2 || p == 9) {
    if (adr != 1 || adc != 1) return false;
    if (p == 2) return (tc >= 3 && tc <= 5 && tr >= 7 && tr <= 9);
    return (tc >= 3 && tc <= 5 && tr >= 0 && tr <= 2);
  }
  if (p == 3 || p == 10) {
    if (adr != 2 || adc != 2) return false;
    if (g_xq[(fr + dr / 2) * 9 + fc + dc / 2]) return false;
    if (p == 3) return tr >= 5;
    return tr <= 4;
  }
  if (p == 4 || p == 11) {
    if (dr != 0 && dc != 0) return false;
    return xq_between(fr, fc, tr, tc) == 0;
  }
  if (p == 5 || p == 12) {
    if (adr == 2 && adc == 1) { if (g_xq[(fr + dr / 2) * 9 + fc]) return false; }
    else if (adr == 1 && adc == 2) { if (g_xq[fr * 9 + fc + dc / 2]) return false; }
    else return false;
    return true;
  }
  if (p == 6 || p == 13) {
    if (dr != 0 && dc != 0) return false;
    int c = xq_between(fr, fc, tr, tc);
    if (q) return c == 1;
    return c == 0;
  }
  if (p == 7) {
    if (dr == -1 && dc == 0) return true;
    if (fr <= 4 && dr == 0 && adc == 1) return true;
    return false;
  }
  if (p == 14) {
    if (dr == 1 && dc == 0) return true;
    if (fr >= 5 && dr == 0 && adc == 1) return true;
    return false;
  }
  return false;
}

static int xq_king(int side) { int k = (side == 1) ? 1 : 8; for (int i = 0; i < XQ_N; i++) if (g_xq[i] == k) return i; return -1; }

static bool xq_attacked(int sq, int bySide) {
  for (int i = 0; i < XQ_N; i++) {
    int p = g_xq[i]; if (!p) continue;
    if ((p <= 7 ? 1 : 2) != bySide) continue;
    if (xq_can_move(i, sq)) return true;
  }
  return false;
}

static bool xq_legal(int from, int to) {
  if (!xq_can_move(from, to)) return false;
  int8_t saved = g_xq[to], mv = g_xq[from];
  g_xq[to] = mv; g_xq[from] = 0;
  int k = xq_king(mv <= 7 ? 1 : 2);
  bool ok = (k >= 0) && !xq_attacked(k, mv <= 7 ? 2 : 1);
  g_xq[from] = mv; g_xq[to] = saved;
  return ok;
}

static bool xq_has_move(int side) {
  for (int i = 0; i < XQ_N; i++) {
    int p = g_xq[i]; if (!p || (p <= 7 ? 1 : 2) != side) continue;
    for (int j = 0; j < XQ_N; j++) if (xq_legal(i, j)) return true;
  }
  return false;
}

static void xq_draw() {
  if (!xq_cv || !g_xqBuf) return;
  uint16_t bg = lv_color_hex(0xD9B36C).full, ln = lv_color_hex(0x5A3A12).full;
  for (int i = 0; i < XQ_W * XQ_H; i++) g_xqBuf[i] = bg;
  for (int r = 0; r < 10; r++) for (int x = 7; x <= 103; x++) xq_put(x, 8 + r * 11, ln);
  for (int c = 0; c < 9; c++) {
    int x = 7 + c * 12;
    if (c == 0 || c == 8) { for (int y = 8; y <= 107; y++) xq_put(x, y, ln); }
    else { for (int y = 8; y <= 52; y++) xq_put(x, y, ln); for (int y = 63; y <= 107; y++) xq_put(x, y, ln); }
  }
  for (int i = 0; i < XQ_N; i++) {
    if (!g_xq[i]) continue;
    int cx = 7 + (i % 9) * 12, cy = 8 + (i / 9) * 11;
    for (int dy = -5; dy <= 5; dy++) for (int dx = -5; dx <= 5; dx++) if (dx * dx + dy * dy <= 25) xq_put(cx + dx, cy + dy, ln);
    for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) if (dx * dx + dy * dy <= 16) xq_put(cx + dx, cy + dy, lv_color_hex(0xF2E3C0).full);
  }
  lv_obj_invalidate(xq_cv);
}

static void xq_sync() {
  int k = 0;
  for (int i = 0; i < XQ_N; i++) {
    if (!g_xq[i]) continue;
    if (k >= 32) break;
    lv_obj_t *l = xqLbl[k];
    if (l) {
      lv_label_set_text(l, XQ_NAME[g_xq[i]]);
      lv_obj_set_pos(l, 24 + (i % 9) * 24 - 12, 62 + (i / 9) * 22 - 9);
      uint32_t col = (g_xq[i] <= 7) ? 0xC02020 : 0x101010;
      if (i == g_xqSel) col = 0x0060FF;
      lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
    }
    k++;
  }
  for (; k < 32; k++) if (xqLbl[k]) lv_label_set_text(xqLbl[k], "");
  xq_draw();
}

static void xq_do(int from, int to);
static void xq_maybe_ai();

/* ---- 象棋 AI: 2 层搜索 (自己一步 + 对手最佳回应), 黑方视角评估 ---- */
static int xq_val(int p) {
  switch (p) {
    case 1: case 8: return 10000;
    case 4: case 11: return 900;
    case 5: case 12: return 400;
    case 6: case 13: return 450;
    case 3: case 10: return 200;
    case 2: case 9: return 200;
    case 7: case 14: return 100;
  }
  return 0;
}

static int xq_eval() {
  int s = 0;
  for (int i = 0; i < XQ_N; i++) {
    int p = g_xq[i]; if (!p) continue;
    int v = xq_val(p);
    if (p <= 7) { s -= v; if (p == 7) s -= (9 - (i / 9)) * 8; }
    else { s += v; if (p == 14) s += (i / 9) * 8; }
  }
  return s;
}

static int16_t xqMF[128], xqMT[128], xqOF[128], xqOT[128];

static int xq_gen_legal(int side, int16_t *fm, int16_t *tm, int cap) {
  int n = 0;
  for (int i = 0; i < XQ_N; i++) {
    int p = g_xq[i]; if (!p) continue;
    if ((p <= 7 ? 1 : 2) != side) continue;
    for (int j = 0; j < XQ_N; j++) {
      if (i == j) continue;
      int q = g_xq[j];
      if (q && ((q <= 7 ? 1 : 2) == side)) continue;
      if (!xq_can_move(i, j)) continue;
      if (!xq_legal(i, j)) continue;
      if (n < cap) { fm[n] = (int16_t)i; tm[n] = (int16_t)j; n++; }
    }
  }
  return n;
}

static void xq_ai_play() {
  unsigned long t0 = millis();
  int n = xq_gen_legal(2, xqMF, xqMT, 128);
  if (n <= 0) { g_xqOver = true; if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, "红方胜!"); vib_trigger(150); xq_sync(); return; }
  int bestScore = -1000000000, bf = -1, bt = -1;
  for (int k = 0; k < n; k++) {
    int f = xqMF[k], t = xqMT[k];
    int8_t cap = g_xq[t], mv = g_xq[f];
    g_xq[t] = mv; g_xq[f] = 0;
    int oppBest = 1000000000;
    int n2 = xq_gen_legal(1, xqOF, xqOT, 128);
    if (n2 == 0) oppBest = -1000000;
    for (int q = 0; q < n2; q++) {
      int f2 = xqOF[q], t2 = xqOT[q];
      int8_t cap2 = g_xq[t2], mv2 = g_xq[f2];
      g_xq[t2] = mv2; g_xq[f2] = 0;
      int e = xq_eval();
      g_xq[f2] = mv2; g_xq[t2] = cap2;
      if (e < oppBest) oppBest = e;
    }
    g_xq[f] = mv; g_xq[t] = cap;
    if (oppBest > bestScore) { bestScore = oppBest; bf = f; bt = t; }
  }
  Serial.printf("[xq] ai n=%d t=%lums best=%d\n", n, millis() - t0, bestScore);
  if (bf < 0) return;
  if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, "电脑走棋");
  xq_do(bf, bt);
}

static void xq_ai_timer_cb(lv_timer_t *t) {
  g_xqAiTimer = NULL;
  if (g_xqMode != 1 || g_xqOver || g_xqTurn != 2) return;
  if (!scr_xq || lv_scr_act() != scr_xq) return;
  xq_ai_play();
}

static void xq_maybe_ai() {
  if (g_xqOver || g_xqMode != 1 || g_xqTurn != 2) return;
  if (g_xqAiTimer) { lv_timer_del(g_xqAiTimer); g_xqAiTimer = NULL; }
  g_xqAiTimer = lv_timer_create(xq_ai_timer_cb, 350, NULL);
  lv_timer_set_repeat_count(g_xqAiTimer, 1);
  if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, "电脑思考中...");
}

static void xq_do(int from, int to) {
  int mv = g_xq[from];
  g_xq[to] = (int8_t)mv; g_xq[from] = 0;
  g_xqSel = -1;
  int ek = xq_king(mv <= 7 ? 2 : 1);
  if (ek < 0) { g_xqOver = true; if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, mv <= 7 ? "红方胜!" : "黑方胜!"); vib_trigger(150); xq_sync(); return; }
  g_xqTurn = (mv <= 7) ? 2 : 1;
  if (!xq_has_move(g_xqTurn)) {
    g_xqOver = true;
    if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, g_xqTurn == 2 ? "红方胜!" : "黑方胜!");
    vib_trigger(150);
    xq_sync(); return;
  }
  bool chk = xq_attacked(xq_king(g_xqTurn), g_xqTurn);
  if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, chk ? "将军!" : (g_xqTurn == 1 ? "红方走棋" : "黑方走棋"));
  xq_sync();
  xq_maybe_ai();
}

static void xq_tap_cb(lv_event_t *e) {
  if (g_xqOver) return;
  if (g_xqMode == 1 && g_xqTurn != 1) return;
  lv_indev_t *indev = lv_indev_get_act(); if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int bc = -1, br = -1, bd = 999;
  for (int c = 0; c < 9; c++) { int d = abs((int)pt.x - (24 + c * 24)); if (d < bd) { bd = d; bc = c; } }
  if (bd > 12) return;
  bd = 999;
  for (int r = 0; r < 10; r++) { int d = abs((int)pt.y - (62 + r * 22)); if (d < bd) { bd = d; br = r; } }
  if (bd > 11) return;
  int idx = br * 9 + bc;
  int p = g_xq[idx];
  if (g_xqSel < 0) {
    if (p && ((p <= 7) == (g_xqTurn == 1))) { g_xqSel = idx; xq_sync(); }
    return;
  }
  if (idx == g_xqSel) { g_xqSel = -1; xq_sync(); return; }
  if (p && ((p <= 7) == (g_xqTurn == 1))) { g_xqSel = idx; xq_sync(); return; }
  if (xq_legal(g_xqSel, idx)) xq_do(g_xqSel, idx);
  else { g_xqSel = -1; xq_sync(); }
}

static void xq_restart_cb(lv_event_t *e) {
  if (g_xqAiTimer) { lv_timer_del(g_xqAiTimer); g_xqAiTimer = NULL; }
  xq_setup_board();
  if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, "红方走棋");
  if (lbl_xqMode) lv_label_set_text(lbl_xqMode, g_xqMode == 1 ? "人机对战" : "双人对战");
  xq_sync();
}
static void xq_mode_cb(lv_event_t *e) { g_xqMode = 1 - g_xqMode; xq_restart_cb(e); }
static void xq_exit_cb(lv_event_t *e) {
  if (g_xqAiTimer) { lv_timer_del(g_xqAiTimer); g_xqAiTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_xq); lv_obj_del(scr_xq); scr_xq = NULL; xq_cv = NULL; lbl_xqStatus = NULL; lbl_xqMode = NULL;
  for (int i = 0; i < 32; i++) xqLbl[i] = NULL;
  if (g_xqBuf) { free(g_xqBuf); g_xqBuf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_xq_screen() {
  if (scr_xq) return;
  g_xqBuf = (uint16_t *)malloc(XQ_W * XQ_H * 2);
  if (!g_xqBuf) { Serial.println("xq malloc FAIL"); return; }
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[xq] before build: lvfree=%d big=%d frag=%d%% heap=%d\n", (int)mm.free_size, (int)mm.free_biggest_size, (int)mm.frag_pct, ESP.getFreeHeap()); }
  scr_xq = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_xq, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_xq, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_xq);
  mk_fmt_btn(scr_xq, 2, 22, 56, 26, 0x2F9BFF, "返回", xq_exit_cb);
  mk_label(scr_xq, "象棋", &font_multi16, 0xFFFFFF, 70, 26);
  mk_fmt_btn(scr_xq, 180, 22, 56, 26, 0x26313E, "重开", xq_restart_cb);
  lv_obj_t *xqmb = mk_fmt_btn(scr_xq, 106, 22, 68, 26, 0x26313E, "双人对战", xq_mode_cb);
  lbl_xqMode = lv_obj_get_child(xqmb, 0);

  xq_cv = lv_canvas_create(scr_xq);
  lv_canvas_set_buffer(xq_cv, g_xqBuf, XQ_W, XQ_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(xq_cv, 65, 106);
  lv_img_set_zoom(xq_cv, 512);

  for (int i = 0; i < 32; i++) {
    lv_obj_t *l = lv_label_create(scr_xq);
    lv_obj_set_style_text_font(l, &font_multi16, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, 24);
    lv_obj_set_pos(l, 0, 0);
    lv_label_set_text(l, "");
    xqLbl[i] = l;
  }

  lv_obj_t *ov = lv_obj_create(scr_xq);
  lv_obj_set_pos(ov, 10, 46);
  lv_obj_set_size(ov, 220, 240);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, xq_tap_cb, LV_EVENT_PRESSED, NULL);

  lbl_xqStatus = mk_label(scr_xq, "红方走棋", &font_multi16, 0xFFD040, 78, 292);
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[xq] after build: lvfree=%d big=%d frag=%d%% heap=%d\n", (int)mm.free_size, (int)mm.free_biggest_size, (int)mm.frag_pct, ESP.getFreeHeap()); }
}

static void home_xq_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_xq) build_xq_screen();
  if (scr_xq) { xq_setup_board(); if (lbl_xqStatus) lv_label_set_text(lbl_xqStatus, "红方走棋"); if (lbl_xqMode) lv_label_set_text(lbl_xqMode, g_xqMode == 1 ? "人机对战" : "双人对战"); xq_sync(); lv_scr_load(scr_xq); }
}

/* ================= 新游戏: 跳一跳 (伪3D 等距视角) ================= */
#define JP_W 120
#define JP_H 120
#define JP_MAX 64
#define JP_RELEASE_MS 400   /* 跳一跳蓄力时掉触容忍 */
static lv_obj_t *scr_jp = NULL;
static lv_obj_t *jp_cv = NULL;
static uint16_t *g_jpBuf = NULL;
static lv_obj_t *lbl_jpStatus = NULL;
static lv_timer_t *g_jpTimer = NULL;

static int g_jpA[JP_MAX], g_jpB[JP_MAX];
static int g_jpCnt = 0, g_jpCur = 0;
static int g_jpNextDir = 0, g_jpNextDist = 2;
static int g_jpScore = 0;
static int g_jpState = 0;
static unsigned long g_jpPressMs = 0, g_jpJumpMs = 0;
static float g_jpJumpD = 0;

static void jp_put(int x, int y, uint16_t c) { if (x < 0 || x >= JP_W || y < 0 || y >= JP_H) return; g_jpBuf[y * JP_W + x] = c; }

static void jp_poly(const int *px, const int *py, int n, uint16_t c) {
  int miny = py[0], maxy = py[0];
  for (int i = 1; i < n; i++) { if (py[i] < miny) miny = py[i]; if (py[i] > maxy) maxy = py[i]; }
  for (int y = miny; y <= maxy; y++) {
    float xs[8]; int m = 0;
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      int ya = py[i], yb = py[j];
      if ((ya <= y && yb > y) || (yb <= y && ya > y)) xs[m++] = px[i] + (float)(y - ya) * (px[j] - px[i]) / (yb - ya);
    }
    for (int a = 0; a < m; a++) for (int b = a + 1; b < m; b++) if (xs[b] < xs[a]) { float t = xs[a]; xs[a] = xs[b]; xs[b] = t; }
    for (int a = 0; a + 1 < m; a += 2) {
      int x0 = (int)ceilf(xs[a]), x1 = (int)floorf(xs[a + 1]);
      for (int x = x0; x <= x1; x++) jp_put(x, y, c);
    }
  }
}

static void jp_disc(int cx, int cy, int r, uint16_t c) {
  for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) if (dx * dx + dy * dy <= r * r) jp_put(cx + dx, cy + dy, c);
}

static void jp_platform(int idx) {
  int dx = g_jpA[idx] - g_jpA[g_jpCur], dy = g_jpB[idx] - g_jpB[g_jpCur];
  int sx = 60 + (dx - dy) * 11;
  int sy = 100 - (dx + dy) * 6;
  if (sx < -30 || sx > JP_W + 30 || sy < -30 || sy > JP_H + 30) return;
  const int h = 9;
  int tx[4] = { sx, sx + 10, sx, sx - 10 };
  int ty[4] = { sy - 5, sy, sy + 5, sy };
  int lx[4] = { sx - 10, sx, sx, sx - 10 };
  int ly[4] = { sy, sy + 5, sy + 5 + h, sy + h };
  int rx[4] = { sx + 10, sx, sx, sx + 10 };
  int ry[4] = { sy, sy + 5, sy + 5 + h, sy + h };
  jp_poly(lx, ly, 4, lv_color_hex(0xB07A3C).full);
  jp_poly(rx, ry, 4, lv_color_hex(0x7D5526).full);
  jp_poly(tx, ty, 4, lv_color_hex(0xFFD28A).full);
}

static void jp_draw() {
  if (!jp_cv || !g_jpBuf) return;
  for (int i = 0; i < JP_W * JP_H; i++) g_jpBuf[i] = lv_color_hex(0x141E2A).full;
  int from = g_jpCur - 3; if (from < 0) from = 0;
  for (int i = from; i < g_jpCnt && i <= g_jpCur + 1; i++) jp_platform(i);
  int px = 60, py = 100;
  if (g_jpState == 2) {
    float t = (float)(millis() - g_jpJumpMs) / 280.0f;
    if (t > 1) t = 1;
    float d = g_jpJumpD;
    int tsx = 60 + (g_jpNextDir == 0 ? 1 : -1) * (int)(d * 11);
    int tsy = 100 - (int)(d * 6);
    px = 60 + (int)((tsx - 60) * t);
    py = 100 + (int)((tsy - 100) * t - 22.0f * sinf(3.14159f * t));
  }
  jp_disc(px, py, 3, lv_color_hex(0xFF5050).full);
  if (g_jpState == 1) {
    unsigned long dt = (g_tpLastSeen > g_jpPressMs) ? (g_tpLastSeen - g_jpPressMs) : 0;
    unsigned long full = millis() - g_jpPressMs;
    if (dt > full) dt = full;
    int w = (int)(dt / 15);
    if (w > 100) w = 100;
    for (int x = 10; x < 10 + w; x++) for (int y = 112; y <= 117; y++) jp_put(x, y, lv_color_hex(0xFFD040).full);
  }
  { /* 目标刻度：白线 = 该松手的位置 (dist*300ms / 15) */
    int tw = 10 + g_jpNextDist * 20;
    if (tw > 110) tw = 110;
    for (int y = 108; y <= 121; y++) jp_put(tw, y, lv_color_hex(0xFFFFFF).full);
  }
  lv_obj_invalidate(jp_cv);
}

static void jp_gen() {
  if (g_jpCnt >= JP_MAX) { g_jpCnt = 1; g_jpCur = 0; g_jpA[0] = 0; g_jpB[0] = 0; g_jpScore = 0; }
  g_jpNextDir = (int)random(2);
  g_jpNextDist = 2 + (int)random(3);
  g_jpA[g_jpCnt] = g_jpA[g_jpCur] + (g_jpNextDir == 0 ? g_jpNextDist : 0);
  g_jpB[g_jpCnt] = g_jpB[g_jpCur] + (g_jpNextDir == 1 ? g_jpNextDist : 0);
  g_jpCnt++;
}

static void jp_reset() {
  g_jpCnt = 1; g_jpCur = 0; g_jpA[0] = 0; g_jpB[0] = 0;
  g_jpScore = 0; g_jpState = 0; g_jpJumpD = 0;
  jp_gen();
  if (lbl_jpStatus) lv_label_set_text(lbl_jpStatus, "按住蓄力 松开起跳");
  jp_draw();
}

static void jp_tick_cb(lv_timer_t *t) {
  if (!scr_jp) return;
  if (g_jpState == 1) {
    /* 跳一跳专用：蓄力时掉触容忍 140ms，不让 LVGL 的 60ms 粘性提前把松手判了 */
    if (millis() - g_tpLastSeen >= JP_RELEASE_MS) {
      unsigned long dt = g_tpLastSeen - g_jpPressMs;
      g_jpJumpD = (float)dt / 300.0f;
      if (g_jpJumpD < 0.3f) g_jpJumpD = 0.3f;
      if (g_jpJumpD > 6.0f) g_jpJumpD = 6.0f;
      g_jpState = 2;
      g_jpJumpMs = millis();
    }
    jp_draw();
    if (g_jpState == 1) return;
  }
  if (g_jpState == 2) {
    if (millis() - g_jpJumpMs >= 280) {
      g_jpState = 0;
      float diff = g_jpJumpD - (float)g_jpNextDist;
      if (diff < 0) diff = -diff;
      if (diff <= 0.75f) {
        g_jpCur++; g_jpScore++;
        if (lbl_jpStatus) { char b[32]; snprintf(b, sizeof(b), "得分 %d", g_jpScore); lv_label_set_text(lbl_jpStatus, b); }
        jp_gen();
      } else {
        g_jpState = 3;
        if (lbl_jpStatus) { char b[40]; snprintf(b, sizeof(b), "失败  得分 %d", g_jpScore); lv_label_set_text(lbl_jpStatus, b); }
      }
      jp_draw();
    } else jp_draw();
  }
}

static void jp_press_cb(lv_event_t *e) {
  if (g_jpState != 0) return;
  g_jpState = 1; g_jpPressMs = millis();
  jp_draw();
}
static void jp_release_cb(lv_event_t *e) {
  /* 已停用：跳一跳用 jp_tick_cb 里的 140ms 掉触容忍来判定松手，不再用 LVGL 的 RELEASED */
  (void)e;
}

static void jp_restart_cb(lv_event_t *e) { jp_reset(); }
static void jp_exit_cb(lv_event_t *e) {
  if (g_jpTimer) { lv_timer_del(g_jpTimer); g_jpTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_jp); lv_obj_del(scr_jp); scr_jp = NULL; jp_cv = NULL; lbl_jpStatus = NULL;
  if (g_jpBuf) { free(g_jpBuf); g_jpBuf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_jp_screen() {
  if (scr_jp) return;
  g_jpBuf = (uint16_t *)malloc(JP_W * JP_H * 2);
  if (!g_jpBuf) { Serial.println("jp malloc FAIL"); return; }
  scr_jp = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_jp, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_jp, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_jp);
  mk_fmt_btn(scr_jp, 2, 22, 56, 26, 0x2F9BFF, "返回", jp_exit_cb);
  mk_label(scr_jp, "跳一跳", &font_multi16, 0xFFFFFF, 70, 26);
  mk_fmt_btn(scr_jp, 180, 22, 56, 26, 0x26313E, "重开", jp_restart_cb);

  jp_cv = lv_canvas_create(scr_jp);
  lv_canvas_set_buffer(jp_cv, g_jpBuf, JP_W, JP_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(jp_cv, 60, 110);
  lv_img_set_zoom(jp_cv, 512);

  lv_obj_t *ov = lv_obj_create(scr_jp);
  lv_obj_set_pos(ov, 0, 50);
  lv_obj_set_size(ov, 240, 240);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, jp_press_cb, LV_EVENT_PRESSED, NULL);

  lbl_jpStatus = mk_label(scr_jp, "按住蓄力 松开起跳", &font_multi16, 0xFFD040, 60, 294);

  g_jpTimer = lv_timer_create(jp_tick_cb, 30, NULL);
}

static void home_jp_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_jp) build_jp_screen();
  if (scr_jp) { jp_reset(); lv_scr_load(scr_jp); }
}


/* ================= 新游戏: 保卫萝卜 (塔防) ================= */
#define TD_W 120
#define TD_H 112
#define TD_MAXE 24
#define TD_SPOTS 8
#define TD_WAVES 8
#define TD_LVN 10
#define TD_MAXWP 16

static lv_obj_t *scr_td = NULL;
static lv_obj_t *td_cv = NULL;
static uint16_t *g_tdBuf = NULL;
static lv_obj_t *lbl_tdInfo = NULL;
static lv_obj_t *lbl_tdLevel = NULL;
static lv_timer_t *g_tdTimer = NULL;
static lv_obj_t *g_tdBtn[3] = { NULL, NULL, NULL };

static int g_tdCoins = 100;
static int g_tdCarrot = 10;
static int g_tdWave = 0;
static int g_tdSpawnLeft = 0;
static unsigned long g_tdNextSpawn = 0;
static unsigned long g_tdNextWaveAt = 0;
static int g_tdSelType = 0;
static bool g_tdOver = false;
static bool g_tdWin = false;
static char g_tdMsg[40];
static unsigned long g_tdMsgUntil = 0;

static int8_t g_tdTower[TD_SPOTS];
static int8_t g_tdLvl[TD_SPOTS];
static unsigned long g_tdFire[TD_SPOTS];

struct TdEnemy { float x, y; int wp; float hp, maxhp; unsigned long slowUntil; bool alive; };
static TdEnemy g_tdEn[TD_MAXE];

static const uint8_t TD_LVWP[TD_LVN][TD_MAXWP][2] = {
  { {0,1},{9,1},{9,3},{2,3},{2,6},{10,6},{10,8},{4,8},{4,10},{11,10} },
  { {0,5},{4,5},{4,1},{8,1},{8,7},{2,7},{2,10},{11,10} },
  { {0,0},{11,0},{11,4},{1,4},{1,8},{7,8},{7,10},{11,10} },
  { {0,2},{6,2},{6,6},{2,6},{2,9},{9,9},{9,4},{11,4} },
  { {0,8},{3,8},{3,2},{6,2},{6,6},{9,6},{9,1},{11,1} },
  { {0,1},{3,1},{3,5},{6,5},{6,1},{9,1},{9,7},{4,7},{4,10},{11,10} },
  { {0,3},{2,3},{2,8},{5,8},{5,1},{8,1},{8,6},{10,6},{10,10},{11,10} },
  { {0,9},{2,9},{2,4},{4,4},{4,8},{7,8},{7,2},{10,2},{10,7},{11,7} },
  { {0,0},{2,0},{2,5},{5,5},{5,0},{8,0},{8,8},{3,8},{3,10},{11,10} },
  { {0,5},{2,5},{2,1},{5,1},{5,9},{8,9},{8,3},{10,3},{10,10},{11,10} }
};
static const uint8_t TD_LVWPN[TD_LVN] = {10,8,8,8,8,10,10,10,10,10};
static const uint8_t TD_LVWAVES[TD_LVN] = {5,6,7,7,8,9,9,10,11,12};
static const uint8_t TD_LVSPOT[TD_LVN][TD_SPOTS][2] = {
  { {0,0},{1,3},{2,7},{3,10},{4,0},{4,4},{6,2},{6,7} },
  { {0,4},{1,7},{3,1},{3,9},{4,6},{5,3},{6,0},{6,8} },
  { {0,1},{0,5},{1,9},{2,3},{3,7},{4,1},{5,5},{5,9} },
  { {0,1},{1,6},{2,3},{2,10},{4,1},{4,5},{5,8},{7,2} },
  { {0,7},{2,2},{2,9},{4,4},{5,1},{6,7},{7,3},{9,0} },
  { {0,0},{2,2},{3,6},{3,10},{5,1},{5,8},{7,3},{8,0} },
  { {0,2},{1,5},{2,9},{3,3},{4,6},{5,0},{6,4},{6,8} },
  { {0,8},{1,4},{2,10},{3,6},{4,3},{5,9},{6,5},{7,1} },
  { {0,1},{1,4},{2,8},{3,0},{4,3},{5,6},{6,1},{6,9} },
  { {0,4},{1,1},{2,6},{3,3},{4,0},{4,8},{6,2},{6,6} }
};
static int g_tdWPN = 0;
static int g_tdLevel = 0;
static bool g_tdAdvancing = false;
static unsigned long g_tdAdvanceAt = 0;
static float g_tdPx[TD_MAXWP], g_tdPy[TD_MAXWP];
static bool g_tdPath[12 * 11];

static const int TD_COST[3] = { 50, 40, 80 };
static const int TD_RANGE[3] = { 30, 26, 34 };
static const int TD_DMG0[3] = { 14, 4, 30 };
static const int TD_CD[3] = { 600, 900, 1500 };

static void td_put(int x, int y, uint16_t c) { if (x < 0 || x >= TD_W || y < 0 || y >= TD_H) return; g_tdBuf[y * TD_W + x] = c; }
static void td_fill(int x0, int y0, int w, int h, uint16_t c) { for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) td_put(x, y, c); }
static void td_disc(int cx, int cy, int r, uint16_t c) { for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) if (dx * dx + dy * dy <= r * r) td_put(cx + dx, cy + dy, c); }

static void td_init_path() {
  g_tdWPN = TD_LVWPN[g_tdLevel];
  for (int i = 0; i < g_tdWPN; i++) { g_tdPx[i] = TD_LVWP[g_tdLevel][i][0] * 10 + 5; g_tdPy[i] = TD_LVWP[g_tdLevel][i][1] * 10 + 5; }
  memset(g_tdPath, 0, sizeof(g_tdPath));
  for (int i = 0; i < g_tdWPN - 1; i++) {
    int c1 = TD_LVWP[g_tdLevel][i][0], r1 = TD_LVWP[g_tdLevel][i][1], c2 = TD_LVWP[g_tdLevel][i + 1][0], r2 = TD_LVWP[g_tdLevel][i + 1][1];
    if (c1 == c2) { int a = min(r1, r2), b = max(r1, r2); for (int r = a; r <= b; r++) g_tdPath[r * 12 + c1] = true; }
    else { int a = min(c1, c2), b = max(c1, c2); for (int c = a; c <= b; c++) g_tdPath[r1 * 12 + c] = true; }
  }
}

static void td_draw() {
  if (!td_cv || !g_tdBuf) return;
  for (int i = 0; i < TD_W * TD_H; i++) g_tdBuf[i] = lv_color_hex(0x141E2A).full;
  uint16_t pth = lv_color_hex(0x3C4C5C).full;
  for (int r = 0; r < 11; r++) for (int c = 0; c < 12; c++) if (g_tdPath[r * 12 + c]) td_fill(c * 10, r * 10, 10, 10, pth);
  for (int s = 0; s < TD_SPOTS; s++) {
    int cx = TD_LVSPOT[g_tdLevel][s][0] * 10 + 5, cy = TD_LVSPOT[g_tdLevel][s][1] * 10 + 5;
    if (g_tdTower[s] < 0) {
      td_fill(cx - 4, cy - 4, 8, 8, lv_color_hex(0x2A3E52).full);
      td_fill(cx - 3, cy - 3, 6, 6, lv_color_hex(0x1C2A38).full);
    } else {
      int t = g_tdTower[s], lv = g_tdLvl[s];
      uint16_t tc = lv_color_hex(t == 0 ? 0xFF6060 : (t == 1 ? 0x66D9FF : 0xFFB040)).full;
      td_disc(cx, cy, 3 + lv, tc);
      td_disc(cx, cy, 1 + lv / 2, lv_color_hex(0x101820).full);
    }
  }
  int ex = (int)g_tdPx[g_tdWPN - 1], ey = (int)g_tdPy[g_tdWPN - 1];
  td_disc(ex, ey, 3, lv_color_hex(0xFF8C20).full);
  td_fill(ex - 1, ey - 5, 3, 3, lv_color_hex(0x50C040).full);
  for (int i = 0; i < TD_MAXE; i++) {
    if (!g_tdEn[i].alive) continue;
    int x = (int)g_tdEn[i].x, y = (int)g_tdEn[i].y;
    td_disc(x, y, 2, lv_color_hex(0xE05050).full);
    int w = (int)(g_tdEn[i].hp * 8 / g_tdEn[i].maxhp); if (w < 0) w = 0; if (w > 8) w = 8;
    td_fill(x - 4, y - 5, 8, 1, lv_color_hex(0x303030).full);
    if (w > 0) td_fill(x - 4, y - 5, w, 1, lv_color_hex(0x60FF80).full);
  }
  lv_obj_invalidate(td_cv);
}

static char g_tdInfoLast[64] = "";
static int g_tdLvlShown = -1;

static void td_update_info() {
  if (!lbl_tdInfo) return;
  char b[64];
  if (millis() < g_tdMsgUntil) snprintf(b, sizeof(b), "%s", g_tdMsg);
  else if (g_tdOver) snprintf(b, sizeof(b), g_tdWin ? "全部通关! 按重开再来" : "失败! 按重开再来");
  else snprintf(b, sizeof(b), "金币 %d  萝卜 %d  波 %d/%d", g_tdCoins, g_tdCarrot, g_tdWave, TD_LVWAVES[g_tdLevel]);
  if (strcmp(b, g_tdInfoLast) != 0) { strncpy(g_tdInfoLast, b, sizeof(g_tdInfoLast) - 1); g_tdInfoLast[sizeof(g_tdInfoLast) - 1] = 0; lv_label_set_text(lbl_tdInfo, b); }
  if (lbl_tdLevel && g_tdLvlShown != g_tdLevel) { g_tdLvlShown = g_tdLevel; char lb[16]; snprintf(lb, sizeof(lb), "第%d关", g_tdLevel + 1); lv_label_set_text(lbl_tdLevel, lb); }
}

static void td_msg(const char *m) { snprintf(g_tdMsg, sizeof(g_tdMsg), "%s", m); g_tdMsgUntil = millis() + 1200; }

static void td_start_level() {
  g_tdCoins = 100; g_tdCarrot = 10; g_tdWave = 0; g_tdSpawnLeft = 0;
  g_tdNextSpawn = 0; g_tdNextWaveAt = millis() + 2000;
  g_tdSelType = 0; g_tdOver = false; g_tdWin = false; g_tdAdvancing = false;
  g_tdMsg[0] = 0; g_tdMsgUntil = 0;
  g_tdInfoLast[0] = 0; g_tdLvlShown = -1;
  for (int s = 0; s < TD_SPOTS; s++) { g_tdTower[s] = -1; g_tdLvl[s] = 1; g_tdFire[s] = 0; }
  for (int i = 0; i < TD_MAXE; i++) g_tdEn[i].alive = false;
  for (int i = 0; i < 3; i++) if (g_tdBtn[i]) lv_obj_set_style_bg_color(g_tdBtn[i], lv_color_hex(i == g_tdSelType ? 0x2F9BFF : 0x26313E), 0);
  td_init_path();
  td_draw(); td_update_info();
  { char lb[24]; snprintf(lb, sizeof(lb), "第 %d 关", g_tdLevel + 1); td_msg(lb); }
}
static void td_reset() { g_tdLevel = 0; td_start_level(); }

static void td_tick_cb(lv_timer_t *t) {
  if (!scr_td) return;
  unsigned long now = millis();
  if (g_tdAdvancing) {
    if (now >= g_tdAdvanceAt) { g_tdAdvancing = false; g_tdLevel++; td_start_level(); }
    td_update_info();
    return;
  }
  int aliveCnt = 0;
  if (!g_tdOver) {
    if (g_tdSpawnLeft > 0 && now >= g_tdNextSpawn) {
      bool spawned = false;
      for (int i = 0; i < TD_MAXE; i++) if (!g_tdEn[i].alive) {
        TdEnemy &e = g_tdEn[i];
        e.x = g_tdPx[0]; e.y = g_tdPy[0]; e.wp = 1;
        e.maxhp = 24 + g_tdLevel * 10 + g_tdWave * (10 + g_tdLevel * 2); e.hp = e.maxhp;
        e.slowUntil = 0; e.alive = true;
        spawned = true;
        break;
      }
      if (spawned) { g_tdSpawnLeft--; g_tdNextSpawn = now + 800; }
    }
    int alive = 0;
    for (int i = 0; i < TD_MAXE; i++) if (g_tdEn[i].alive) alive++;
    aliveCnt = alive;
    if (g_tdSpawnLeft == 0 && alive == 0) {
      if (g_tdWave >= TD_LVWAVES[g_tdLevel]) {
        if (g_tdLevel >= TD_LVN - 1) { g_tdOver = true; g_tdWin = true; vib_trigger(150); }
        else if (!g_tdAdvancing) { g_tdAdvancing = true; g_tdAdvanceAt = now + 1500; vib_trigger(150); td_msg("过关! 下一关..."); }
      }
      else if (g_tdNextWaveAt == 0) g_tdNextWaveAt = now + 2000;
      else if (now >= g_tdNextWaveAt) { g_tdWave++; g_tdSpawnLeft = 4 + g_tdWave; g_tdNextSpawn = now; g_tdNextWaveAt = 0; }
    }
    for (int i = 0; i < TD_MAXE; i++) {
      TdEnemy &e = g_tdEn[i]; if (!e.alive) continue;
      float sp = (16.0f + g_tdLevel + g_tdWave * 0.5f) * ((now < e.slowUntil) ? 0.5f : 1.0f);
      float dist = sp * 0.05f;
      while (dist > 0 && e.wp < g_tdWPN) {
        float tx = g_tdPx[e.wp], ty = g_tdPy[e.wp];
        float dx = tx - e.x, dy = ty - e.y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d <= dist) { e.x = tx; e.y = ty; e.wp++; dist -= d; }
        else if (d > 0.0001f) { e.x += dx / d * dist; e.y += dy / d * dist; dist = 0; }
        else e.wp++;
      }
      if (e.wp >= g_tdWPN) {
        e.alive = false;
        g_tdCarrot--;
        if (g_tdCarrot <= 0) { g_tdCarrot = 0; g_tdOver = true; g_tdWin = false; }
      }
    }
    for (int s = 0; s < TD_SPOTS; s++) {
      int tt = g_tdTower[s]; if (tt < 0) continue;
      int lv = g_tdLvl[s];
      if (now - g_tdFire[s] < (unsigned long)TD_CD[tt]) continue;
      float cx = TD_LVSPOT[g_tdLevel][s][0] * 10 + 5, cy = TD_LVSPOT[g_tdLevel][s][1] * 10 + 5;
      float rng = (float)(TD_RANGE[tt] + 4 * (lv - 1));
      float r2 = rng * rng;
      int best = -1, bestwp = -1;
      for (int i = 0; i < TD_MAXE; i++) if (g_tdEn[i].alive) {
        float dx = g_tdEn[i].x - cx, dy = g_tdEn[i].y - cy;
        if (dx * dx + dy * dy <= r2 && g_tdEn[i].wp > bestwp) { bestwp = g_tdEn[i].wp; best = i; }
      }
      if (best < 0) continue;
      g_tdFire[s] = now;
      int dmg = TD_DMG0[tt] * (100 + 45 * (lv - 1)) / 100;
      if (tt == 2) {
        for (int i = 0; i < TD_MAXE; i++) if (g_tdEn[i].alive) {
          float dx = g_tdEn[i].x - cx, dy = g_tdEn[i].y - cy;
          if (dx * dx + dy * dy <= r2) g_tdEn[i].hp -= dmg;
        }
      } else {
        g_tdEn[best].hp -= dmg;
        if (tt == 1) g_tdEn[best].slowUntil = now + 1500;
      }
      for (int i = 0; i < TD_MAXE; i++) if (g_tdEn[i].alive && g_tdEn[i].hp <= 0) { g_tdEn[i].alive = false; g_tdCoins += 8; }
    }
  }
  bool idle = g_tdOver || (aliveCnt == 0 && ((g_tdSpawnLeft == 0 && g_tdNextWaveAt > now) || (g_tdSpawnLeft > 0 && now < g_tdNextSpawn)));
  static int lastOver = -1;
  bool overChanged = ((int)g_tdOver != lastOver);
  if (overChanged) lastOver = (int)g_tdOver;
  if (!idle || overChanged) td_draw();
  td_update_info();
}

static void td_tap_cb(lv_event_t *e) {
  if (g_tdOver || g_tdAdvancing) return;
  lv_indev_t *indev = lv_indev_get_act(); if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  int lx = (int)pt.x / 2, ly = ((int)pt.y - 48) / 2;
  if (ly < 0 || ly >= TD_H || lx < 0 || lx >= TD_W) return;
  int c = lx / 10, r = ly / 10;
  for (int s = 0; s < TD_SPOTS; s++) {
    if (TD_LVSPOT[g_tdLevel][s][0] == c && TD_LVSPOT[g_tdLevel][s][1] == r) {
      if (g_tdTower[s] < 0) {
        int tt = g_tdSelType;
        if (g_tdCoins < TD_COST[tt]) { td_msg("金币不够"); return; }
        g_tdCoins -= TD_COST[tt]; g_tdTower[s] = (int8_t)tt; g_tdLvl[s] = 1; g_tdFire[s] = 0;
      } else {
        int tt = g_tdTower[s], lv = g_tdLvl[s];
        if (lv >= 3) { td_msg("已满级"); return; }
        int cost = TD_COST[tt] * lv;
        if (g_tdCoins < cost) { td_msg("金币不够"); return; }
        g_tdCoins -= cost; g_tdLvl[s] = (int8_t)(lv + 1);
      }
      td_draw(); td_update_info();
      return;
    }
  }
}

static void td_sel_cb(lv_event_t *e) {
  int t = (int)(intptr_t)lv_event_get_user_data(e);
  g_tdSelType = t;
  for (int i = 0; i < 3; i++) if (g_tdBtn[i]) lv_obj_set_style_bg_color(g_tdBtn[i], lv_color_hex(i == t ? 0x2F9BFF : 0x26313E), 0);
  td_update_info();
}

static void td_mkbtn(int x, int w, int type, const char *txt) {
  lv_obj_t *b = lv_btn_create(scr_td);
  lv_obj_set_pos(b, x, 274); lv_obj_set_size(b, w, 24);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, td_sel_cb, LV_EVENT_CLICKED, (void *)(intptr_t)type);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, &font_multi16, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
  lv_obj_center(l);
  g_tdBtn[type] = b;
}

static void td_exit_cb(lv_event_t *e) {
  if (g_tdTimer) { lv_timer_del(g_tdTimer); g_tdTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_td); lv_obj_del(scr_td); scr_td = NULL; td_cv = NULL; lbl_tdInfo = NULL; lbl_tdLevel = NULL;
  for (int i = 0; i < 3; i++) g_tdBtn[i] = NULL;
  if (g_tdBuf) { free(g_tdBuf); g_tdBuf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}
static void td_restart_cb(lv_event_t *e) { td_reset(); }

static void build_td_screen() {
  if (scr_td) return;
  g_tdBuf = (uint16_t *)malloc(TD_W * TD_H * 2);
  if (!g_tdBuf) { Serial.println("td malloc FAIL"); return; }
  td_init_path();
  scr_td = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_td, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_td, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_td);
  mk_fmt_btn(scr_td, 2, 22, 56, 26, 0x2F9BFF, "返回", td_exit_cb);
  mk_label(scr_td, "保卫萝卜", &font_multi16, 0xFFFFFF, 62, 26);
  lbl_tdLevel = mk_label(scr_td, "第1关", &font_multi16, 0x9FB0C0, 130, 26);
  mk_fmt_btn(scr_td, 180, 22, 56, 26, 0x26313E, "重开", td_restart_cb);

  td_cv = lv_canvas_create(scr_td);
  lv_canvas_set_buffer(td_cv, g_tdBuf, TD_W, TD_H, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(td_cv, 60, 104);
  lv_img_set_zoom(td_cv, 512);

  lv_obj_t *ov = lv_obj_create(scr_td);
  lv_obj_set_pos(ov, 0, 48);
  lv_obj_set_size(ov, 240, 224);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, td_tap_cb, LV_EVENT_PRESSED, NULL);

  td_mkbtn(2, 75, 0, "炮台50");
  td_mkbtn(82, 75, 1, "冰塔40");
  td_mkbtn(162, 75, 2, "炸弹80");

  lbl_tdInfo = mk_label(scr_td, "", &font_multi16, 0xFFD040, 8, 300);
  g_tdTimer = lv_timer_create(td_tick_cb, 50, NULL);
}

static void home_td_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_td) build_td_screen();
  if (scr_td) { td_reset(); lv_scr_load(scr_td); }
}


/* ================= 新游戏: 我的世界 (2D 方块沙盒 + 存档) ================= */
#define MC_C 60
#define MC_R 24
#define MC_CELL 12
#define MC_LW 120
#define MC_LH 96

static lv_obj_t *scr_mc = NULL;
static lv_obj_t *mc_cv = NULL;
static uint16_t *g_mcBuf = NULL;
static lv_obj_t *lbl_mcInfo = NULL;
static lv_obj_t *lbl_mcMode = NULL;
static lv_obj_t *scr_mccraft = NULL;
static lv_obj_t *lbl_mcCraftMsg = NULL;
static lv_obj_t *scr_mcinv = NULL;
static lv_obj_t *lbl_mcInvMsg = NULL;
static lv_obj_t *lbl_mcInvSum = NULL;
static lv_obj_t *mcInvTile[19];
static lv_obj_t *lbl_mcSel = NULL;
static int g_mcMineIdx = -1;
static unsigned long g_mcMineT0 = 0;
static int g_mcMineDur = 0;
static float g_mcDayT = 0.05f;
static int g_mcFace = 1;
static lv_obj_t *g_mcModeBtn = NULL;
static lv_obj_t *lbl_mcDay = NULL;
static int g_mcModeShown = -1;
static int g_mcHP = 20;
static bool g_mcNeedDraw = true;
static int g_mcRev = 0;
static lv_obj_t *lbl_mcHP = NULL;
static float g_mcAirMinY = 0;
static unsigned long g_mcLastHurt = 0;
static unsigned long g_mcLastRegen = 0;
static lv_timer_t *g_mcTimer = NULL;

static uint8_t g_mcW[MC_C * MC_R];
static uint16_t g_mcInv[19];
static float g_mcPX = 0, g_mcPY = 0, g_mcVY = 0;
static bool g_mcGround = false;
static int g_mcSel = 2;
static int g_mcMode = 0;
static bool g_mcLeft = false, g_mcRight = false;
static char g_mcMsg[48];
static unsigned long g_mcMsgUntil = 0;
static char g_mcInfoLast[96] = "";
static int g_camC = 0, g_camR = 0;

static const uint32_t MC_COL[19] = { 0x6FA8DC, 0x4CAF50, 0x8B5A2B, 0x808080, 0x6B3F1D, 0x2E7D32, 0xE0C080, 0xB8860B, 0x555555, 0xD0B090, 0x4CE0E0, 0x202020, 0xC8A060, 0xA05030, 0x909090, 0xE0E0E0, 0xA07040, 0xFFD040, 0x707070 };
static const char *MC_NAME[19] = { "空", "草", "泥土", "石头", "木头", "树叶", "沙", "木板", "煤", "铁", "钻石", "基岩", "木棍", "木镐", "石镐", "石剑", "工作台", "火把", "熔炉" };

static bool mc_solidAt(int c, int r) {
  if (c < 0 || c >= MC_C) return true;
  if (r < 0) return false;
  if (r >= MC_R) return true;
  return g_mcW[r * MC_C + c] != 0;
}

static bool mc_boxHit(float x, float y) {
  int c0 = (int)(x / 12), c1 = (int)((x + 7.99f) / 12);
  int r0 = (int)(y / 12), r1 = (int)((y + 11.99f) / 12);
  for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) if (mc_solidAt(c, r)) return true;
  return false;
}

static void mc_cam_update() {
  int cc = (int)((g_mcPX + 4) / 12) - 10;
  if (cc < 0) cc = 0; if (cc > MC_C - 20) cc = MC_C - 20;
  g_camC = cc;
  int rr = (int)((g_mcPY + 6) / 12) - 8;
  if (rr < 0) rr = 0; if (rr > MC_R - 16) rr = MC_R - 16;
  g_camR = rr;
}

static void mc_msg(const char *m) { snprintf(g_mcMsg, sizeof(g_mcMsg), "%s", m); g_mcMsgUntil = millis() + 1500; }

static int mc_mine_dur(uint8_t id) {
  int d;
  switch (id) {
    case 1: case 2: case 5: case 6: d = 350; break;
    case 4: d = 600; break;
    case 3: d = 900; break;
    case 8: d = 1100; break;
    case 9: d = 1300; break;
    case 10: d = 1500; break;
    default: d = 500; break;
  }
  if (id == 3 || id == 8 || id == 9 || id == 10) {
    if (g_mcInv[14] > 0) d = d / 3;
    else if (g_mcInv[13] > 0) d = d / 2;
    if (d < 100) d = 100;
  }
  if (id == 1 || id == 4 || id == 5) { if (g_mcInv[15] > 0) d = d / 2; }
  return d;
}

static uint16_t mc_dim(uint16_t c, float f) {
  int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
  r = (int)(r * f + 0.5f); g = (int)(g * f + 0.5f); b = (int)(b * f + 0.5f);
  if (r > 31) r = 31; if (g > 63) g = 63; if (b > 31) b = 31;
  return (uint16_t)((r << 11) | (g << 5) | b);
}
static uint32_t mc_dimhex(uint32_t c, float f) {
  int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
  r = (int)(r * f); g = (int)(g * f); b = (int)(b * f);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
static float mc_bright() {
  float c = cosf(g_mcDayT * 6.28318f);
  if (g_mcInv[17] > 0) return 0.75f + 0.25f * (c * 0.5f + 0.5f);
  return 0.30f + 0.70f * (c * 0.5f + 0.5f);
}

static void mc_gen() {
  memset(g_mcW, 0, sizeof(g_mcW));
  memset(g_mcInv, 0, sizeof(g_mcInv));
  int h = 8;
  int colH[MC_C];
  for (int c = 0; c < MC_C; c++) {
    h += (int)random(3) - 1;
    if (h < 6) h = 6; if (h > 14) h = 14;
    colH[c] = h;
    for (int r = h; r < MC_R; r++) {
      uint8_t b;
      if (r == MC_R - 1) b = 11;
      else if (r == h) b = (random(8) == 0) ? 6 : 1;
      else if (r < h + 3) b = 2;
      else {
        b = 3;
        int rr = (int)random(100);
        if (rr < 5) b = 8; else if (rr < 7) b = 9; else if (rr < 8) b = 10;
      }
      g_mcW[r * MC_C + c] = b;
    }
  }
  for (int t = 0; t < 8; t++) {
    int c = 2 + (int)random(MC_C - 4);
    int hh = colH[c];
    int trunk = 3 + (int)random(2);
    for (int k = 1; k <= trunk; k++) { int r = hh - k; if (r > 0) g_mcW[r * MC_C + c] = 4; }
    int top = hh - trunk;
    for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
      int rr = top - 1 + dr, cc = c + dc;
      if (rr >= 0 && rr < MC_R && cc >= 0 && cc < MC_C && g_mcW[rr * MC_C + cc] == 0) g_mcW[rr * MC_C + cc] = 5;
    }
    if (top - 2 >= 0) g_mcW[(top - 2) * MC_C + c] = 5;
  }
  int sc = MC_C / 2;
  for (int c = MC_C / 2; c < MC_C - 1; c++) if (g_mcW[(colH[c] - 1) * MC_C + c] == 0 && g_mcW[(colH[c] - 2) * MC_C + c] == 0) { sc = c; break; }
  g_mcPX = sc * 12 + 2; g_mcPY = colH[sc] * 12 - 12; g_mcVY = 0; g_mcGround = true;
  g_mcSel = 2; g_mcMode = 0; g_mcLeft = g_mcRight = false;
  g_mcMineIdx = -1; g_mcDayT = 0.05f; g_mcHP = 20; g_mcAirMinY = g_mcPY; g_mcLastHurt = 0; g_mcLastRegen = 0;
  g_mcMsg[0] = 0; g_mcMsgUntil = 0;
  g_mcInfoLast[0] = 0;
  mc_cam_update();
  g_mcRev++; g_mcNeedDraw = true;
}

static void mc_put(int x, int y, uint16_t c) { if (x < 0 || x >= MC_LW || y < 0 || y >= MC_LH) return; g_mcBuf[y * MC_LW + x] = c; }
static void mc_fill(int x0, int y0, int w, int h, uint16_t c) { for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) mc_put(x, y, c); }

static void mc_draw() {
  if (!mc_cv || !g_mcBuf) return;
  float br = mc_bright();
  uint16_t sky = mc_dim(lv_color_hex(0x6FA8DC).full, br);
  for (int i = 0; i < MC_LW * MC_LH; i++) g_mcBuf[i] = sky;
  for (int vr = 0; vr < 16; vr++) for (int vc = 0; vc < 20; vc++) {
    int c = g_camC + vc, r = g_camR + vr;
    if (c < 0 || c >= MC_C || r < 0 || r >= MC_R) continue;
    uint8_t id = g_mcW[r * MC_C + c];
    if (!id) continue;
    uint16_t col = mc_dim(lv_color_hex(MC_COL[id]).full, br);
    if ((id == 1 || id == 3 || id == 8 || id == 9 || id == 10) && ((c + r) & 1)) col = mc_dim(lv_color_hex(MC_COL[id] & 0xFEFEFE).full, br);
    mc_fill(vc * 6, vr * 6, 6, 6, col);
    uint16_t dk = (col >> 1) & 0x7BEF;
    mc_fill(vc * 6, vr * 6, 6, 1, dk);
    mc_fill(vc * 6, vr * 6, 1, 6, dk);
  }
  int px = (int)((g_mcPX - g_camC * 12) / 2), py = (int)((g_mcPY - g_camR * 12) / 2);
  {
    uint16_t hairc = lv_color_hex(0x4A2E15).full;
    uint16_t skinc = lv_color_hex(0xE8B88A).full;
    uint16_t shirtc = lv_color_hex(0x1E9AA8).full;
    uint16_t pantsc = lv_color_hex(0x2F4E9E).full;
    mc_fill(px, py, 4, 1, hairc);
    mc_fill(px, py + 1, 4, 1, skinc);
    mc_put(px + (g_mcFace >= 0 ? 2 : 1), py + 1, 0x202020);
    mc_fill(px, py + 2, 4, 2, shirtc);
    mc_fill(px, py + 4, 4, 2, pantsc);
    if (g_mcGround && (g_mcLeft || g_mcRight)) {
      bool ph = ((millis() / 120) & 1);
      if (ph) mc_fill(px, py + 5, 2, 1, 0x1E3060); else mc_fill(px + 2, py + 5, 2, 1, 0x1E3060);
    }
  }
  {
    mc_fill(0, 0, MC_LW, 10, 0x0E1622);
    static const uint8_t HT[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};
    int full = (g_mcHP + 1) / 2; if (full > 10) full = 10;
    for (int h = 0; h < 10; h++) {
      int hx = 2 + h * 8, hy = 2;
      for (int ry = 0; ry < 6; ry++) for (int rx = 0; rx < 7; rx++) {
        if (!((HT[ry] >> (6 - rx)) & 1)) continue;
        mc_put(hx + rx, hy + ry, h < full ? lv_color_hex(0xFF4040).full : 0x5A3030);
      }
    }
  }
  lv_obj_invalidate(mc_cv);
}

static void mc_sync_mode_ui() {
  if (g_mcModeShown == g_mcMode) return;
  g_mcModeShown = g_mcMode;
  if (g_mcModeBtn) lv_obj_set_style_bg_color(g_mcModeBtn, lv_color_hex(g_mcMode ? 0x2E8B57 : 0xB5651D), 0);
  if (lbl_mcMode) lv_label_set_text(lbl_mcMode, g_mcMode ? "放" : "挖");
}

static void mc_update_info() {
  mc_sync_mode_ui();
  if (!lbl_mcInfo) return;
  char b[96];
  if (millis() < g_mcMsgUntil) snprintf(b, sizeof(b), "%s", g_mcMsg);
  else if (g_mcMineIdx >= 0 && g_mcW[g_mcMineIdx]) {
    int pc = (int)((millis() - g_mcMineT0) * 100UL / (unsigned long)g_mcMineDur);
    if (pc > 99) pc = 99;
    snprintf(b, sizeof(b), "挖 %s %d%%", MC_NAME[g_mcW[g_mcMineIdx]], pc);
  }
  else if (g_mcMode == 1) snprintf(b, sizeof(b), "放 %s x%d", MC_NAME[g_mcSel], (int)g_mcInv[g_mcSel]);
  else snprintf(b, sizeof(b), "木%d 板%d 棍%d 石%d", g_mcInv[4], g_mcInv[7], g_mcInv[12], g_mcInv[3]);
  if (strcmp(b, g_mcInfoLast) != 0) { strncpy(g_mcInfoLast, b, sizeof(g_mcInfoLast) - 1); g_mcInfoLast[sizeof(g_mcInfoLast) - 1] = 0; lv_label_set_text(lbl_mcInfo, b); }
  if (lbl_mcSel && strcmp(lv_label_get_text(lbl_mcSel), MC_NAME[g_mcSel]) != 0) lv_label_set_text(lbl_mcSel, MC_NAME[g_mcSel]);
  if (lbl_mcHP) { char hb[16]; snprintf(hb, sizeof(hb), "%d/20", g_mcHP); if (strcmp(lv_label_get_text(lbl_mcHP), hb) != 0) lv_label_set_text(lbl_mcHP, hb); }
  if (lbl_mcDay) {
    bool night = (g_mcDayT > 0.25f && g_mcDayT < 0.75f);
    const char *dn = night ? "夜晚" : "白天";
    if (strcmp(lv_label_get_text(lbl_mcDay), dn) != 0) lv_label_set_text(lbl_mcDay, dn);
  }
}

static void mc_save() {
  File f = SD.open("/mc_save.bin", FILE_WRITE);
  if (!f) return;
  uint32_t mg = 0x4D435334;
  f.write((const uint8_t *)&mg, 4);
  f.write(g_mcW, sizeof(g_mcW));
  f.write((const uint8_t *)g_mcInv, sizeof(g_mcInv));
  f.write((const uint8_t *)&g_mcPX, 4);
  f.write((const uint8_t *)&g_mcPY, 4);
  f.write((const uint8_t *)&g_mcVY, 4);
  f.write((const uint8_t *)&g_mcSel, 4);
  f.write((const uint8_t *)&g_mcMode, 4);
  f.write((const uint8_t *)&g_mcHP, 4);
  f.close();
}

static bool mc_load() {
  File f = SD.open("/mc_save.bin");
  if (!f) return false;
  int need = 4 + (int)sizeof(g_mcW) + (int)sizeof(g_mcInv) + 24;
  if ((int)f.size() != need) { f.close(); return false; }
  uint32_t mg = 0;
  f.read((uint8_t *)&mg, 4);
  if (mg != 0x4D435334) { f.close(); return false; }
  f.read(g_mcW, sizeof(g_mcW));
  f.read((uint8_t *)g_mcInv, sizeof(g_mcInv));
  f.read((uint8_t *)&g_mcPX, 4);
  f.read((uint8_t *)&g_mcPY, 4);
  f.read((uint8_t *)&g_mcVY, 4);
  f.read((uint8_t *)&g_mcSel, 4);
  f.read((uint8_t *)&g_mcMode, 4);
  f.read((uint8_t *)&g_mcHP, 4);
  f.close();
  g_mcVY = 0; g_mcGround = false; g_mcLeft = g_mcRight = false;
  if (g_mcSel < 1 || g_mcSel > 11) g_mcSel = 2;
  if (g_mcMode < 0 || g_mcMode > 1) g_mcMode = 0;
  if (g_mcPX < 0 || g_mcPX > MC_C * 12 - 8) g_mcPX = 100;
  if (g_mcPY < 0 || g_mcPY > MC_R * 12 - 12) g_mcPY = 60;
  if (g_mcHP < 1 || g_mcHP > 20) g_mcHP = 20;
  g_mcAirMinY = g_mcPY; g_mcLastHurt = 0; g_mcLastRegen = 0;
  g_mcInfoLast[0] = 0; g_mcMsg[0] = 0; g_mcMsgUntil = 0;
  g_mcRev++; g_mcNeedDraw = true;
  return true;
}

static void mc_save_cb(lv_event_t *e) { mc_save(); mc_msg("已保存"); mc_update_info(); }
static void mc_new_cb(lv_event_t *e) { mc_gen(); if (lbl_mcMode) lv_label_set_text(lbl_mcMode, "挖"); mc_draw(); mc_msg("新世界"); mc_update_info(); }
static void mc_load_cb(lv_event_t *e) {
  if (!mc_load()) { mc_msg("没有存档"); mc_update_info(); return; }
  g_mcMineIdx = -1;
  mc_cam_update();
  if (lbl_mcMode) lv_label_set_text(lbl_mcMode, g_mcMode ? "放" : "挖");
  mc_draw();
  mc_msg("已读档");
  mc_update_info();
}

static void mc_tap_cb(lv_event_t *e) {
  lv_indev_t *indev = lv_indev_get_act(); if (!indev) return;
  lv_point_t pt; lv_indev_get_point(indev, &pt);
  if (pt.y < 48 || pt.y >= 240) return;
  int c = (int)pt.x / MC_CELL + g_camC, r = ((int)pt.y - 48) / MC_CELL + g_camR;
  if (c < 0 || c >= MC_C || r < 0 || r >= MC_R) return;
  float bx = c * 12 + 6, by = r * 12 + 6;
  float cx = g_mcPX + 4, cy = g_mcPY + 6;
  if (fabsf(bx - cx) > 40 || fabsf(by - cy) > 40) { mc_msg("太远了"); mc_update_info(); return; }
  int idx = r * MC_C + c;
  Serial.printf("[mc] tap c=%d r=%d mode=%d sel=%d inv=%d w=%d\n", c, r, g_mcMode, g_mcSel, (g_mcSel >= 0 && g_mcSel < 19) ? (int)g_mcInv[g_mcSel] : -1, (int)g_mcW[idx]);
  if (g_mcMode == 0) {
    uint8_t id = g_mcW[idx];
    if (id == 0) return;
    if (id == 11) { mc_msg("基岩挖不动"); mc_update_info(); return; }
    g_mcMineIdx = idx; g_mcMineT0 = millis(); g_mcMineDur = mc_mine_dur(id);
    mc_update_info();
  } else {
    if (g_mcW[idx] != 0) { Serial.println("[mc] place fail occupied"); mc_msg("这里有方块"); mc_update_info(); return; }
    if (g_mcInv[g_mcSel] <= 0) { Serial.println("[mc] place fail no item"); mc_msg("没有这种方块"); mc_update_info(); return; }
    if (c * 12 < g_mcPX + 8 && (c + 1) * 12 > g_mcPX && r * 12 < g_mcPY + 12 && (r + 1) * 12 > g_mcPY) { Serial.println("[mc] place fail player"); mc_msg("这里有人"); mc_update_info(); return; }
    g_mcW[idx] = (uint8_t)g_mcSel;
    g_mcInv[g_mcSel]--;
    g_mcRev++;
    Serial.printf("[mc] placed id=%d at c=%d r=%d\n", g_mcSel, c, r);
    mc_draw(); mc_update_info();
  }
}

static void mc_noop(lv_event_t *e) {}
static void mc_left_down(lv_event_t *e) { g_mcLeft = true; g_mcFace = -1; }
static void mc_left_up(lv_event_t *e) { g_mcLeft = false; }
static void mc_right_down(lv_event_t *e) { g_mcRight = true; g_mcFace = 1; }
static void mc_right_up(lv_event_t *e) { g_mcRight = false; }
static void mc_jump_down(lv_event_t *e) { if (g_mcGround) { g_mcVY = -6.0f; g_mcGround = false; } }
static void mc_mode_cb(lv_event_t *e) {
  g_mcMode = 1 - g_mcMode;
  g_mcMineIdx = -1;
  if (lbl_mcMode) lv_label_set_text(lbl_mcMode, g_mcMode ? "放" : "挖");
  mc_update_info();
}
static void mc_sel_cb(lv_event_t *e) {
  for (int k = 1; k <= 11; k++) {
    int id = ((g_mcSel - 1 + k) % 11) + 1;
    if (g_mcInv[id] > 0) { g_mcSel = id; g_mcMode = 1; if (lbl_mcMode) lv_label_set_text(lbl_mcMode, "放"); mc_msg(MC_NAME[id]); mc_update_info(); return; }
  }
  mc_msg("背包空了"); mc_update_info();
}
struct McRecipe { uint8_t out, outN, in1, in1N, in2, in2N; };
static const McRecipe MC_REC[] = {
  { 7, 4, 4, 1, 0, 0 },
  { 12, 4, 7, 2, 0, 0 },
  { 13, 1, 7, 3, 12, 2 },
  { 14, 1, 3, 3, 12, 2 },
  { 15, 1, 3, 2, 12, 1 },
  { 17, 4, 8, 1, 12, 1 },
  { 16, 1, 7, 4, 0, 0 },
  { 18, 1, 3, 8, 0, 0 }
};
#define MC_RECN 8

static void mc_craft_item_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i < 0 || i >= MC_RECN) return;
  const McRecipe &r = MC_REC[i];
  int n1 = r.in1N, n2 = r.in2N;
  if (g_mcInv[16] > 0) { if (n1 > 1) n1--; else if (n2 > 1) n2--; }
  if (g_mcInv[r.in1] < n1 || (r.in2 && g_mcInv[r.in2] < n2)) { if (lbl_mcCraftMsg) lv_label_set_text(lbl_mcCraftMsg, "材料不够"); return; }
  g_mcInv[r.in1] -= n1;
  if (r.in2) g_mcInv[r.in2] -= n2;
  g_mcInv[r.out] += r.outN;
  char b[64]; snprintf(b, sizeof(b), "合成了 %s x%d", MC_NAME[r.out], r.outN);
  if (lbl_mcCraftMsg) lv_label_set_text(lbl_mcCraftMsg, b);
}

static void mc_craft_back_cb(lv_event_t *e) { lv_scr_load(scr_mc); mc_update_info(); }

static void build_mc_craft_screen() {
  if (scr_mccraft) return;
  scr_mccraft = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_mccraft, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_mccraft, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_mccraft);
  mk_fmt_btn(scr_mccraft, 2, 22, 56, 26, 0x2F9BFF, "返回", mc_craft_back_cb);
  mk_label(scr_mccraft, "合成", &font_multi16, 0xFFFFFF, 70, 26);
  for (int i = 0; i < MC_RECN; i++) {
    char b[64];
    const McRecipe &r = MC_REC[i];
    if (r.in2) snprintf(b, sizeof(b), "%s%d\n%s%d+%s%d", MC_NAME[r.out], r.outN, MC_NAME[r.in1], r.in1N, MC_NAME[r.in2], r.in2N);
    else snprintf(b, sizeof(b), "%s%d\n%s%d", MC_NAME[r.out], r.outN, MC_NAME[r.in1], r.in1N);
    lv_obj_t *bt = mk_fmt_btn(scr_mccraft, 4 + (i % 2) * 118, 50 + (i / 2) * 56, 114, 50, mc_dimhex(MC_COL[r.out], 0.55f), b, mc_noop);
    lv_obj_add_event_cb(bt, mc_craft_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  lbl_mcCraftMsg = mk_label(scr_mccraft, "点配方合成", &font_multi16, 0xFFD040, 40, 282);
}

static void mc_craft_cb(lv_event_t *e) {
  if (!scr_mccraft) build_mc_craft_screen();
  if (scr_mccraft) { if (lbl_mcCraftMsg) lv_label_set_text(lbl_mcCraftMsg, "点配方合成"); lv_scr_load(scr_mccraft); }
}

static void mc_inv_refresh() {
  int kinds = 0, total = 0;
  for (int i = 1; i <= 18; i++) {
    if (!mcInvTile[i]) continue;
    lv_obj_t *l = lv_obj_get_child(mcInvTile[i], 0);
    if (!l) continue;
    char b[32];
    bool own = g_mcInv[i] > 0;
    if (own) { snprintf(b, sizeof(b), "%s\nx%d", MC_NAME[i], (int)g_mcInv[i]); kinds++; total += g_mcInv[i]; }
    else snprintf(b, sizeof(b), "%s", MC_NAME[i]);
    lv_label_set_text(l, b);
    lv_obj_set_style_text_color(l, lv_color_hex(own ? 0xFFFFFF : 0x4A5560), 0);
    uint32_t bg = own ? mc_dimhex(MC_COL[i], 0.6f) : 0x1B232E;
    lv_obj_set_style_bg_color(mcInvTile[i], lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(mcInvTile[i], lv_color_hex(i == g_mcSel ? 0xFFD040 : 0x26313E), 0);
    lv_obj_set_style_border_width(mcInvTile[i], i == g_mcSel ? 2 : 0, 0);
  }
  if (lbl_mcInvSum) { char sb[32]; snprintf(sb, sizeof(sb), "%d种 %d个", kinds, total); lv_label_set_text(lbl_mcInvSum, sb); }
}

static void mc_inv_tile_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i >= 1 && i <= 11) { g_mcSel = i; g_mcMode = 1; if (lbl_mcMode) lv_label_set_text(lbl_mcMode, "放"); mc_inv_refresh(); if (lbl_mcInvMsg) lv_label_set_text(lbl_mcInvMsg, "已选中 点空地放"); }
  else if (lbl_mcInvMsg) lv_label_set_text(lbl_mcInvMsg, "不能放");
}

static void mc_inv_back_cb(lv_event_t *e) { lv_scr_load(scr_mc); mc_update_info(); }

static void build_mc_inv_screen() {
  if (scr_mcinv) return;
  Serial.printf("[inv] heap before build=%d\n", ESP.getFreeHeap());
  scr_mcinv = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_mcinv, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_mcinv, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_mcinv);
  mk_fmt_btn(scr_mcinv, 2, 22, 56, 26, 0x2F9BFF, "返回", mc_inv_back_cb);
  mk_label(scr_mcinv, "背包", &font_multi16, 0xFFFFFF, 70, 26);
  lbl_mcInvSum = mk_label(scr_mcinv, "", &font_multi16, 0x9FB0C0, 118, 26);
  for (int i = 1; i <= 18; i++) {
    int k = i - 1;
    lv_obj_t *b = lv_btn_create(scr_mcinv);
    lv_obj_set_pos(b, 18 + (k % 4) * 52, 54 + (k / 4) * 48);
    lv_obj_set_size(b, 48, 44);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, mc_inv_tile_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &font_multi16, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    mcInvTile[i] = b;
  }
  lbl_mcInvMsg = mk_label(scr_mcinv, "点方块选中", &font_multi16, 0xFFD040, 60, 296);
  mc_inv_refresh();
  Serial.printf("[inv] heap after build=%d\n", ESP.getFreeHeap());
}

static void mc_inv_cb(lv_event_t *e) {
  Serial.printf("[inv] open heap=%d\n", ESP.getFreeHeap());
  if (!scr_mcinv) build_mc_inv_screen();
  if (scr_mcinv) { mc_inv_refresh(); lv_scr_load(scr_mcinv); }
}

static void mc_respawn() {
  g_mcHP = 20;
  for (int c = MC_C / 2; c < MC_C - 1; c++) {
    int r = 0; while (r < MC_R && !g_mcW[r * MC_C + c]) r++;
    if (r >= 3 && r < MC_R) { g_mcPX = c * 12 + 2; g_mcPY = r * 12 - 12; break; }
  }
  g_mcVY = 0; g_mcGround = true; g_mcAirMinY = g_mcPY;
  mc_msg("你死了 已复活");
  mc_draw();
}

static void mc_tick_cb(lv_timer_t *t) {
  if (!scr_mc) return;
  float px0 = g_mcPX, py0 = g_mcPY;
  g_mcDayT += 33.0f / 180000.0f;
  if (g_mcDayT >= 1.0f) g_mcDayT -= 1.0f;
  float speed = 1.5f;
  float nx = g_mcPX + (g_mcRight ? speed : 0) - (g_mcLeft ? speed : 0);
  if (nx < 0) nx = 0; if (nx > MC_C * 12 - 8) nx = MC_C * 12 - 8;
  if (!mc_boxHit(nx, g_mcPY)) g_mcPX = nx;
  else if (g_mcGround && nx != g_mcPX && !mc_boxHit(nx, g_mcPY - 12.01f)) { g_mcVY = -6.0f; g_mcGround = false; }
  g_mcVY += 0.55f;
  if (g_mcVY > 7) g_mcVY = 7;
  float ny = g_mcPY + g_mcVY;
  bool landed = false;
  if (mc_boxHit(g_mcPX, ny)) {
    if (g_mcVY > 0) {
      int guard = 0;
      while (mc_boxHit(g_mcPX, ny) && guard < 30) { ny -= 1; guard++; }
      g_mcPY = ny; g_mcGround = true; landed = true;
    }
    g_mcVY = 0;
  } else { g_mcPY = ny; g_mcGround = false; }
  if (landed) {
    int dropBlocks = (int)((g_mcPY - g_mcAirMinY) / 12.0f);
    if (dropBlocks > 3) {
      int dmg = dropBlocks - 3; if (dmg > 20) dmg = 20;
      g_mcHP -= dmg; g_mcLastHurt = millis();
      char mb[32]; snprintf(mb, sizeof(mb), "摔伤 -%d 血", dmg); mc_msg(mb);
    }
    g_mcAirMinY = g_mcPY;
  } else if (!g_mcGround) {
    if (g_mcPY < g_mcAirMinY) g_mcAirMinY = g_mcPY;
  } else {
    g_mcAirMinY = g_mcPY;
  }
  if (g_mcHP <= 0) mc_respawn();
  if (g_mcHP < 20 && millis() - g_mcLastHurt > 5000 && millis() - g_mcLastRegen > 4000) { g_mcLastRegen = millis(); g_mcHP++; }
  if (g_mcPY > 288) { mc_msg("掉出去了"); mc_gen(); }
  if (g_mcMineIdx >= 0) {
    if (g_mcMode != 0 || g_mcW[g_mcMineIdx] == 0) g_mcMineIdx = -1;
    else if (millis() - g_mcMineT0 >= (unsigned long)g_mcMineDur) {
      uint8_t id = g_mcW[g_mcMineIdx];
      g_mcW[g_mcMineIdx] = 0;
      g_mcRev++;
      int gain = 1;
      if ((id == 8 || id == 9 || id == 10) && g_mcInv[18] > 0) gain = 2;
      if (g_mcInv[id] < 60000) g_mcInv[id] += gain;
      g_mcMineIdx = -1;
    }
  }
  mc_cam_update();
  {
    static int lastRev = -1, lastHP = -1, lastBr = -1;
    int br = (int)(mc_bright() * 40.0f);
    bool moved = (g_mcPX != px0) || (g_mcPY != py0);
    if (moved || g_mcNeedDraw || g_mcRev != lastRev || g_mcHP != lastHP || br != lastBr) {
      mc_draw();
      g_mcNeedDraw = false;
      lastRev = g_mcRev; lastHP = g_mcHP; lastBr = br;
    }
  }
  mc_update_info();
}

static void mc_exit_cb(lv_event_t *e) {
  mc_save();
  if (g_mcTimer) { lv_timer_del(g_mcTimer); g_mcTimer = NULL; }
  lv_scr_load(scr_games);
  purge_status(scr_mc); lv_obj_del(scr_mc); scr_mc = NULL; mc_cv = NULL; lbl_mcInfo = NULL; lbl_mcMode = NULL;
  if (g_mcBuf) { free(g_mcBuf); g_mcBuf = NULL; }
  Serial.printf("[heap] %d\n", ESP.getFreeHeap());
}

static void build_mc_screen() {
  if (scr_mc) return;
  g_mcBuf = (uint16_t *)malloc(MC_LW * MC_LH * 2);
  if (!g_mcBuf) { Serial.println("mc malloc FAIL"); return; }
  Serial.printf("[mc] heap after buf malloc=%d\n", ESP.getFreeHeap());
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[mc] before build lvfree=%d frag=%d%%\n", (int)mm.free_size, (int)mm.frag_pct); }
  scr_mc = lv_obj_create(NULL);
  lv_obj_clear_flag(scr_mc, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr_mc, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_mc);
  mk_fmt_btn(scr_mc, 2, 22, 42, 26, 0x2F9BFF, "返回", mc_exit_cb);
  lbl_mcDay = mk_label(scr_mc, "白天", &font_multi16, 0xFFFFFF, 46, 26);
  mk_fmt_btn(scr_mc, 80, 22, 42, 26, 0x26313E, "保存", mc_save_cb);
  mk_fmt_btn(scr_mc, 124, 22, 42, 26, 0x26313E, "读档", mc_load_cb);
  mk_fmt_btn(scr_mc, 168, 22, 54, 26, 0x26313E, "新世界", mc_new_cb);

  mc_cv = lv_canvas_create(scr_mc);
  lv_canvas_set_buffer(mc_cv, g_mcBuf, MC_LW, MC_LH, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(mc_cv, 60, 96);
  lv_img_set_zoom(mc_cv, 512);
  lv_img_set_antialias(mc_cv, false);

  lv_obj_t *ov = lv_obj_create(scr_mc);
  lv_obj_set_pos(ov, 0, 48);
  lv_obj_set_size(ov, 240, 192);
  lv_obj_set_style_bg_opa(ov, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 0, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, mc_tap_cb, LV_EVENT_PRESSED, NULL);

  lv_obj_t *b;
  b = mk_fmt_btn(scr_mc, 2, 242, 76, 32, 0x2B4C6F, "左", mc_noop);
  lv_obj_add_event_cb(b, mc_left_down, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(b, mc_left_up, LV_EVENT_RELEASED, NULL);
  b = mk_fmt_btn(scr_mc, 80, 242, 76, 32, 0x2B4C6F, "跳", mc_noop);
  lv_obj_add_event_cb(b, mc_jump_down, LV_EVENT_PRESSED, NULL);
  b = mk_fmt_btn(scr_mc, 158, 242, 76, 32, 0x2B4C6F, "右", mc_noop);
  lv_obj_add_event_cb(b, mc_right_down, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(b, mc_right_up, LV_EVENT_RELEASED, NULL);
  b = mk_fmt_btn(scr_mc, 2, 276, 68, 24, 0x3D5A80, "选块", mc_sel_cb);
  lbl_mcSel = lv_obj_get_child(b, 0);
  b = mk_fmt_btn(scr_mc, 72, 276, 50, 24, 0x26313E, "挖", mc_mode_cb);
  g_mcModeBtn = b;
  lbl_mcMode = lv_obj_get_child(b, 0);
  mk_fmt_btn(scr_mc, 124, 276, 52, 24, 0x2F6B4F, "合成", mc_craft_cb);
  mk_fmt_btn(scr_mc, 178, 276, 54, 24, 0x2F6B4F, "背包", mc_inv_cb);

  lbl_mcInfo = mk_label(scr_mc, "", &font_multi16, 0xFFD040, 4, 302);
  lbl_mcHP = mk_label(scr_mc, "20/20", &font_multi16, 0xFFFFFF, 170, 50);
  g_mcTimer = lv_timer_create(mc_tick_cb, 33, NULL);
  mc_update_info();
  { lv_mem_monitor_t mm; lv_mem_monitor(&mm); Serial.printf("[mc] after build lvfree=%d frag=%d%%\n", (int)mm.free_size, (int)mm.frag_pct); }
}

static void home_mc_cb(lv_event_t *e) { if (millis() < g_gsBlockClickUntil) return;
  if (!scr_mc) build_mc_screen();
  if (scr_mc) {
    if (!mc_load()) mc_gen();
    g_mcMineIdx = -1;
    mc_cam_update();
    if (lbl_mcMode) lv_label_set_text(lbl_mcMode, g_mcMode ? "放" : "挖");
    mc_draw(); mc_update_info();
    lv_scr_load(scr_mc);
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
  if (scr_reader && lv_scr_act() == scr_reader && millis() - g_lastProgSave >= 5000) {
    g_lastProgSave = millis();
    save_progress_now();
  }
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
