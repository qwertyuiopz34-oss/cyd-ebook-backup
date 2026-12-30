# CYD 电子书阅读器（ESP32-2432S028R）

给 2.8 寸 ESP32 CYD（ESP32-2432S028R，240x320 TFT + XPT2046 触摸 + SD 卡）做的电子书阅读器固件。
界面用 LVGL 8.3.3，Arduino ESP32 core 1.0.4 编译。

## 功能

- **小说模式**：读 SD 卡 `/novels/*.txt`（UTF-8）。8KB 窗口分段读取，翻到窗口末尾自动接下一段，也能回上一段（`g_winStarts` 窗口起点历史 + `load_prev_window`）
  - 页脚显示「约第 X / Y 页」：用当前窗口的 页数/字节数 比例估算全书总页数
  - 分页由代码按字宽计算（`paginate`）
- **漫画模式**：`/comics/<名称>/*.jpg`
- **画图**：240 x g_drawH 画布（动态高度，内存不够自动降），5 色，保存到 `/drawings/draw_00N.bmp`
- **画作画廊**：浏览画过的 BMP
- **游戏菜单（10 个）**：
  - 贪吃蛇（24x20，最高分存 Preferences）
  - 五子棋（11x11，双人 / 人机，人机 0.5s 延迟）
  - 扫雷（9x9，10 雷，标记模式）
  - 2048（4x4，方向键）
  - 俄罗斯方块（10x20，自动下落 0.7s）
  - 打砖块（4 行 x 8 列砖，3 条命，触摸拖挡板）
  - 推箱子（7 关，按钮 + 滑动）
  - 井字棋（3x3，双人 / 人机）
  - 记忆翻牌（4x4，8 对）
  - 华容道（横刀立马布局，点选方块 + 十字方向键）
  - 所有游戏退出时都会删屏 + free 画布 buffer（避免内存不够）
- 亮度滑块 / 自动亮度（LDR）/ 屏幕超时熄屏 / BOOT 键开关屏（toggle）/ 触摸震动（画图、打砖块不震）
- 时间显示（WiFi 连接 NTP 后）
- 蓝牙功能已移除（2026-12-29）

## 文件

| 文件 | 说明 |
|---|---|
| `sketch_ebook.ino` | 主程序（全部逻辑） |
| `font_multi16.c` | 16px 中文字库（simsun，bpp2），主字体 |
| `font_extra16.c` | 补充字库（72 个缺字），通过 `font_multi16.fallback` 挂上 |
| `font_ui22.c` | 22px UI 字体（菜单标题等） |
| `lv_conf.h` | LVGL 配置（LV_MEM_SIZE 64KB） |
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
- 长文本按 **8KB 窗口**读取（内存限制；LVGL 池 64KB，heap 有限）。
- 退出阅读 / 书单 / 游戏时会删掉对应 LVGL 屏并清空 pages/chapters 或 free buffer，否则 LVGL 内存池会满导致卡死/崩溃。
- 游戏画布的 zoom 要按「**中心 = pos + pivot（不乘 zoom）**」计算位置（LVGL 8 的 img zoom 绕中心缩放）。
- 震动：脉宽 duty 40 (PWM 200Hz)，300ms 冷却；电量 < 3600mV 不震；画图屏、打砖块屏不震。
- 字库缺字时可用 lv_font_conv 补：
  ```
  node lv_font_conv.js --no-compress --format lvgl --bpp 2 --size 16 \
    --font simsun.ttf --symbols "<缺的字>" --lv-font-name font_extra16 -o font_extra16.c
  ```
  然后在 font_multi16.c 里 `LV_FONT_DECLARE(font_extra16);` 并 `.fallback = &font_extra16;`
- `LV_SYMBOL_*` 图标要用 LVGL 默认字体（不能设 font_multi16），否则显示方块。
- 引脚定义见 sketch 内注释（背光 LEDC ch0 GPIO21，震动 GPIO26，SD CS 5，电池 ADC IO35，USB 检测 IO22，LDR IO34，BOOT IO0）。

## 更新日志

### 2026-12-29
- 修复：拖动时整个屏幕跟着手指横向滚动 → 全部 25 个 screen 加 lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE)（滚轮/列表不受影响）
- 移除蓝牙功能（省 ~19KB RAM，固件 1.99MB）
- 修 32 页窗口末崩溃（延迟删旧屏）
- 新增 上一页回上一段（load_prev_window + 窗口起点历史）
- 页脚改为「约第 X / Y 页」全书估算页数
- 新增游戏菜单 + 10 个游戏（贪吃蛇、五子棋、扫雷、2048、俄罗斯方块、打砖块、推箱子、井字棋、记忆翻牌、华容道）
- 游戏退出时删屏 + free buffer（内存回收）
- 字库 font_ui22 补了 游戏/五子棋/扫雷/俄罗斯方块/打砖块/推箱子/井字棋/记忆翻牌/华容道 等字
- 打砖块禁用震动；华容道改为点选方块 + 十字方向键
- 移除状态栏蓝牙图标
- LV_MEM_SIZE 48KB -> 64KB

## License

MIT License（见 LICENSE 文件）

### 2026-12-30
- 阅读器：页码改为「第 X / Y 页 + 全书 %」（不再跳页）；进度格式改为 path|winStart|chapter|page；每 5 秒自动保存 + 「保存」按钮 + 退出保存
- 修复整屏拖动跟着走的问题：所有 screen 清 LV_OBJ_FLAG_SCROLLABLE
- 触摸：60ms 粘性按压抗电阻屏掉触；跳一跳单独 400ms 蓄力判定；触摸震动 350ms 防抖
- 新游戏：象棋（双人 / 人机，2 层搜索 AI）、消消乐（6×7 三色，连消闪白特效，自动重排）、迷宫（8×10 随机生成 + BFS 答案，点格子 / 滑动 / 方向键）、跳一跳（伪 3D 等距方块，蓄力条 + 目标刻度）、保卫萝卜（10 关塔防：3 种塔 / 8 塔位 / 5→12 波 / 升级）、我的世界（2D 沙盒：60×24 世界 + 镜头跟随、挖掘时间、背包格子、8 条配方合成、工具效果、昼夜 180s、20 血 + 摔伤 / 回血 / 复活、自动跳跃、存档 /mc_save.bin / 读档 / 新世界）
- 各游戏胜利震动
- lv_conf.h：LV_MEM_CUSTOM=1（LVGL 改用 heap 分配，避免原 48K 静态池爆内存导致卡死）

## ⚠️ 重要：编译前先把 lv_conf.h 放到 Arduino 的 libraries 里

LVGL 编译时只会去 Arduino 库目录找配置（`lv_conf_internal.h` 用 `__has_include("lv_conf.h")` / `../../lv_conf.h`），
**放在 sketch 文件夹里的 lv_conf.h 不会生效**。

把本目录的 `lv_conf.h` 复制到：

- `C:\Users\<用户名>\Documents\Arduino\libraries\lv_conf.h`（与 lvgl 文件夹同级）

或者直接双击本目录下的 **`install_lv_conf.bat`**（自动复制到上面这个位置）。

关键设置：`#define LV_MEM_CUSTOM 1` —— LVGL 用 heap 的 malloc 分配；如果还用默认的 48KB 静态池，
新加的游戏（象棋/消消乐/我的世界…）会因 LVGL 内存不足卡死。

（`lv_conf.h` 里的 LV_MEM_SIZE 在 LV_MEM_CUSTOM=1 时不重要，可不管。）

### 2026-12-30（晚）
- 阅读器：全书总页数扫描（scan_book_pages：打开书时逐窗口 splitChapters + paginate 累加 → g_totalPages），页码 `第 X / 全书总页 页 P%` 跨窗口/章节连续；扫描时屏幕中间显示「正在统计页数 xx%」浮层
- 游戏选择页改为手动滚动（20ms 定时器读触摸位移 → lv_obj_scroll_to_y，反向 + 惯性 0.90），关掉原生 draggable scroll；拖动后 250ms 内忽略点击防误触
- 我的世界 dirty 重绘（g_mcRev/g_mcNeedDraw，不动不重画）；保卫萝卜空闲/等波次/通关/过关过渡不再每帧 td_draw
- 存档格式：/mc_save.bin（1506 字节，magic 0x4D435334，小端）：world 1440B + inv uint16[19] + px/py/vy float + sel/mode/hp int
