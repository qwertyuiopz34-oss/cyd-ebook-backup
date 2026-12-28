// CYD TXT e-book reader v3  —  选择界面 + 设置 + WiFi/NTP + 阅读 + 亮度
#include <lvgl.h>
#include <TFT_eSPI.h>
#include <TFT_Touch.h>
#include <SD.h>
#include <WiFi.h>
#include <Preferences.h>
#include <BluetoothSerial.h>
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

static BluetoothSerial SerialBT;
static Preferences g_prefs;
static String g_savedSSID;
static String g_savedPWD;
static bool g_ntpStarted = false;
static bool g_wifiOff = false;
static unsigned long g_ntpOkAt = 0;
static unsigned long g_lastWifiTry = 0;
static bool g_btOn = false;
static bool g_btMode = false;
static lv_obj_t *scr_bt = NULL;
static lv_obj_t *sw_bt = NULL;
static lv_obj_t *lbl_bt_status = NULL;
static File g_btFile;
static unsigned long g_btLastWrite = 0;
static size_t g_btBytes = 0;
static bool g_btClient = false;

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
static void build_bt();
static void show_bt();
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
static void home_snake_cb(lv_event_t *e);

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
  mk_label(scr, LV_SYMBOL_BLUETOOTH, NULL, 0x5A6B7A, 150, 2);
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
static void bt_placeholder_cb(lv_event_t *e) { show_bt(); }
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
  lv_obj_set_style_bg_color(scr_home, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_home);
  mk_label(scr_home, "请选择阅读模式", &font_ui22, 0xFFFFFF, 44, 30);

  build_mode_card(scr_home, 70, 0x2F9BFF, LV_SYMBOL_FILE, "小说模式", "沉浸阅读，护眼体验", home_novel_cb);
  build_mode_card(scr_home, 162, 0xF5A623, LV_SYMBOL_IMAGE, "漫画模式", "漫滑画质，流畅翻页", home_comic_cb);

  mk_tool_btn(scr_home, 6, 112, LV_SYMBOL_EDIT, "画图", home_draw_cb);
  mk_tool_btn(scr_home, 122, 112, LV_SYMBOL_PLAY, "贪吃蛇", home_snake_cb);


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

  // 2 蓝牙连接
  lv_obj_t *r2 = setting_row(92);
  lv_obj_add_flag(r2, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(r2, bt_placeholder_cb, LV_EVENT_CLICKED, NULL);
  setting_icon(r2, 0x2F9BFF, LV_SYMBOL_BLUETOOTH);
  mk_label(r2, "蓝牙连接", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r2, "连接蓝牙设备", &font_multi16, 0x9FB0C0, 44, 21);
  mk_label(r2, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 214, 12);

  // 3 亮度调节
  lv_obj_t *r3 = setting_row(136);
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
  lv_obj_t *r4 = setting_row(180);
  setting_icon(r4, 0x8899AA, LV_SYMBOL_EYE_OPEN);
  mk_label(r4, "自动亮度", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r4, "根据环境自动调节", &font_multi16, 0x9FB0C0, 44, 21);
  sw_auto = lv_switch_create(r4);
  lv_obj_set_size(sw_auto, 44, 22);
  lv_obj_set_pos(sw_auto, 184, 10);
  if (g_autoBright) lv_obj_add_state(sw_auto, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw_auto, sw_auto_cb, LV_EVENT_VALUE_CHANGED, NULL);

  // 5 格式化TF卡
  lv_obj_t *r5 = setting_row(268);
  lv_obj_set_style_border_color(r5, lv_color_hex(0xE04848), 0);
  lv_obj_add_flag(r5, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(r5, fmt_placeholder_cb, LV_EVENT_CLICKED, NULL);
  setting_icon(r5, 0xE04848, LV_SYMBOL_WARNING);
  mk_label(r5, "格式化TF卡", &font_multi16, 0xFFFFFF, 44, 2);
  mk_label(r5, "清除卡中所有数据", &font_multi16, 0x9FB0C0, 44, 21);
  mk_label(r5, LV_SYMBOL_RIGHT, NULL, 0x9FB0C0, 214, 12);

  // 6 定时息屏
  lv_obj_t *r6 = setting_row(224);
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
  if (g_btMode) { lv_label_set_text(wifi_status_lbl, "蓝牙模式中"); lv_scr_load(scr_wifi); return; }
  if (g_btOn) { SerialBT.end(); g_btOn = false; if (sw_bt) lv_obj_clear_state(sw_bt, LV_STATE_CHECKED); if (lbl_bt_status) lv_label_set_text(lbl_bt_status, "蓝牙已关闭"); }
  lv_scr_load(scr_wifi);
  wifi_scan_fill();
}

static void build_wifi() {
  scr_wifi = lv_obj_create(NULL);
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

/* ---------- Bluetooth ---------- */
static void bt_switch_cb(lv_event_t *e) {
  bool want = lv_obj_has_state(sw_bt, LV_STATE_CHECKED);
  Serial.print("BT toggle -> reboot want="); Serial.println(want);
  g_prefs.begin("app", false); g_prefs.putBool("bt_on", want); g_prefs.end();
  delay(200);
  ESP.restart();
}

static void show_bt() { lv_scr_load(scr_bt); }

static void build_bt() {
  scr_bt = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(scr_bt, lv_color_hex(0x1C2430), 0);
  add_statusbar(scr_bt);
  mk_label(scr_bt, "蓝牙连接", &font_ui22, 0xFFFFFF, 70, 24);
  lv_obj_t *back = mk_label(scr_bt, LV_SYMBOL_LEFT, NULL, 0xFFFFFF, 8, 30);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(back, wifi_back_cb, LV_EVENT_CLICKED, NULL);

  lv_obj_t *r1 = lv_obj_create(scr_bt);
  lv_obj_set_size(r1, 232, 46);
  lv_obj_set_pos(r1, 4, 56);
  lv_obj_set_style_radius(r1, 10, 0);
  lv_obj_set_style_bg_color(r1, lv_color_hex(0x26313E), 0);
  lv_obj_set_style_border_color(r1, lv_color_hex(0x3C4C5C), 0);
  lv_obj_set_style_border_width(r1, 2, 0);
  lv_obj_set_style_pad_all(r1, 0, 0);
  lv_obj_clear_flag(r1, LV_OBJ_FLAG_SCROLLABLE);
  mk_label(r1, "蓝牙 已开启", &font_multi16, 0xFFFFFF, 10, 12);
  sw_bt = lv_switch_create(r1);
  lv_obj_set_size(sw_bt, 44, 22);
  lv_obj_set_pos(sw_bt, 184, 12);
  lv_obj_add_event_cb(sw_bt, bt_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);

  lbl_bt_status = mk_label(scr_bt, "等待连接...", &font_multi16, 0x9FB0C0, 8, 110);
  mk_label(scr_bt, "设备名: CYD-Ebook", &font_multi16, 0xFFFFFF, 8, 136);
  mk_label(scr_bt, "手机用蓝牙串口App连接", &font_multi16, 0x9FB0C0, 8, 170);
  mk_label(scr_bt, "发送 txt 内容 保存到SD", &font_multi16, 0x9FB0C0, 8, 194);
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
  g_chapter = 0; g_chapterTop = 0;
  gotoChapter(0, 0);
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
    char st[32]; snprintf(st, sizeof(st), "%d / %d", g_page + 1, (int)g_pages.size());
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
  } else {
    if (g_page < (int)g_pages.size() - 1) { g_page++; show_page(); }
    else if (g_chapter < (int)g_chapters.size() - 1) gotoChapter(g_chapter + 1, 0);
    else load_next_window();
  }
}

static void reader_prev_page_cb(lv_event_t *e) {
  if (g_page > 0) { g_page--; show_page(); }
  else if (g_chapter > 0) gotoChapter(g_chapter - 1, 9999);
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
  if (scr_reader) { purge_status(scr_reader); lv_obj_del(scr_reader); scr_reader = NULL; }
  scr_reader = lv_obj_create(NULL);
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
    g_bookIdx = idx;
    g_title = g_paths[idx];
    int slash = g_title.lastIndexOf('/');
    if (slash >= 0) g_title = g_title.substring(slash + 1);
  }
  if (idx < 0) { g_bookIdx = -1; g_winMore = false; g_winNext = 0; }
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

static void snake_exit_cb(lv_event_t *e) { g_snOn = false; lv_scr_load(scr_home); }

static void build_snake_screen() {
  if (scr_snake) return;
  g_snBuf = (uint16_t *)malloc(120 * 100 * 2);
  if (!g_snBuf) { Serial.println("snake malloc FAIL"); return; }
  scr_snake = lv_obj_create(NULL);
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
  build_bt();
  build_fmt();

  g_prefs.begin("app", true);
  g_btMode = g_prefs.getBool("bt_on", false);
  g_sleepSec = g_prefs.getInt("sleep", 30);
  if (g_sleepSec != 10 && g_sleepSec != 30 && g_sleepSec != 60) g_sleepSec = 30;
  g_prefs.end();
  g_prefs.begin("wifi", true);
  g_savedSSID = g_prefs.getString("ssid", "");
  g_savedPWD = g_prefs.getString("pwd", "");
  g_prefs.end();

  if (g_btMode) {
    g_btOn = true;
    bool ok = SerialBT.begin("CYD-Ebook");
    Serial.print("BT boot mode, begin="); Serial.print(ok);
    Serial.print(" heap="); Serial.println(ESP.getFreeHeap());
    lv_obj_add_state(sw_bt, LV_STATE_CHECKED);
    lv_scr_load(scr_bt);
  } else {
    if (g_savedSSID.length()) { WiFi.mode(WIFI_STA); WiFi.begin(g_savedSSID.c_str(), g_savedPWD.c_str()); }
    lv_scr_load(scr_home);
  }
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
  if (!g_btMode && !g_wifiOff && g_savedSSID.length() && WiFi.status() != WL_CONNECTED && millis() - g_lastWifiTry > 10000) {
    g_lastWifiTry = millis();
    WiFi.begin(g_savedSSID.c_str(), g_savedPWD.c_str());
  }
  if (!g_btMode && WiFi.status() == WL_CONNECTED && !g_ntpStarted) {
    g_ntpStarted = true;
    configTzTime("CST-8", "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
  }
  if (g_ntpStarted && !g_wifiOff && time(nullptr) > 1700000000) {
    if (g_ntpOkAt == 0) g_ntpOkAt = millis();
    else if (millis() - g_ntpOkAt > 3000) {
      Serial.println("NTP ok -> WiFi off");
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      esp_wifi_deinit();
      g_wifiOff = true;
      g_ntpOkAt = 0;
    }
  }
  // Bluetooth receive
  if (g_btOn) {
    bool cl = SerialBT.hasClient();
    if (cl != g_btClient) {
      g_btClient = cl;
      if (lbl_bt_status) lv_label_set_text(lbl_bt_status, cl ? "已连接" : "等待连接...");
      Serial.print("bt client="); Serial.println(cl);
    }
    if (SerialBT.available()) {
      if (!g_btFile) { g_btFile = SD.open("/bt_in.txt", FILE_WRITE); g_btBytes = 0; }
      if (g_btFile) {
        while (SerialBT.available()) { g_btFile.write((uint8_t)SerialBT.read()); g_btBytes++; }
        g_btLastWrite = millis();
      }
    }
    if (g_btFile && millis() - g_btLastWrite > 1500) {
      g_btFile.close();
      char bb[64]; snprintf(bb, sizeof(bb), "已保存 bt_in.txt (%u 字节)", (unsigned)g_btBytes);
      if (lbl_bt_status) lv_label_set_text(lbl_bt_status, bb);
      Serial.print("BT saved "); Serial.println(g_btBytes);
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
