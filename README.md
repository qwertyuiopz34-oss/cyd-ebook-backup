# CYD 电子书阅读器（ESP32-2432S028R）

给 2.8 寸 ESP32 CYD（ESP32-2432S028R，240x320 TFT + XPT2046 触摸 + SD 卡）做的电子书阅读器固件。
界面用 LVGL 8.3.3，Arduino ESP32 core 1.0.4 编译。

## 功能

- **小说模式**：读 SD 卡 `/novels/*.txt`（UTF-8）。8KB 窗口分段读取，翻到窗口末尾自动接下一段；分页由代码按字宽计算
- **漫画模式**：`/comics/<名称>/*.jpg`
- **画图**：240 x g_drawH 画布（动态高度，内存不够自动降），5 色，保存到 `/drawings/draw_00N.bmp`
- **画作画廊**：浏览画过的 BMP
- **贪吃蛇**：24x20 格，最高分存 Preferences
- 亮度滑块 / 自动亮度（LDR）/ 屏幕超时灭火 / BOOT 键开关屏（toggle）/ 触摸震动
- 时间显示（WiFi 连接 NTP 后）

## 文件

| 文件 | 说明 |
|---|---|
| `sketch_ebook.ino` | 主程序（全部逻辑） |
| `font_multi16.c` | 16px 中文字库（simsun，bpp2），主字体 |
| `font_extra16.c` | 补充字库（72 个缺字），通过 `font_multi16.fallback` 挂上 |
| `font_ui22.c` | 22px UI 字体 |
| `lv_conf.h` | LVGL 配置（LV_MEM_SIZE 48KB） |
| `novel.h` | 内置样本文字 |
| `splash.h` | 开机 splash 图 |

## 编译

```
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app \
  --libraries <你的 Arduino libraries 目录> sketch_ebook
arduino-cli upload -p COMx --fqbn esp32:esp32:esp32:PartitionScheme=huge_app sketch_ebook
```

依赖库：lvgl 8.3.3、TFT_eSPI、TFT_Touch-master、TJpg_Decoder。
ESP32 Arduino core：esp32:esp32 1.0.4。

## 注意 / 已知问题

- **TXT 文件名请用 ASCII**（如 `bainian.txt`）。ESP32 core 1.0.4 的 FATFS 对 GBK 中文长文件名支持有问题：
  readdir 能扫到名字，但 `SD.open()` 会 ENOENT（打不开）。正文必须是 UTF-8。
- 长文本按 **8KB 窗口**读取（内存限制：LVGL 池 48KB + heap ~120KB）。
- 退出阅读 / 书单时会删掉对应 LVGL 屏并清空 pages/chapters，否则 LVGL 内存池会满导致进画图时崩溃。
- 震动：脉宽 duty 40 (PWM 200Hz)，300ms 冷却；电量 < 3600mV 不震；画图屏不震。
- 字库缺字时可用 lv_font_conv 补：
  ```
  node lv_font_conv.js --no-compress --format lvgl --bpp 2 --size 16 \
    --font simsun.ttf --symbols "<缺的字>" --lv-font-name font_extra16 -o font_extra16.c
  ```
  然后在 font_multi16.c 里 `LV_FONT_DECLARE(font_extra16);` 并 `.fallback = &font_extra16;`
- 引脚定义见 sketch 内注释（背光 LEDC ch0 GPIO21，震动 GPIO26，SD CS 5，电池 ADC IO35，USB 检测 IO22，LDR IO34，BOOT IO0）。

## License

无（仅源码分享，供学习参考）。
