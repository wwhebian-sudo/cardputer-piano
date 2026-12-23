/*
 * Cardputer-Adv Piano  /  能正经弹的 8 复音波表电子琴
 * ============================================================
 * 目标板 : M5Stack Cardputer-Adv (K132-Adv, ESP32-S3FN8)
 * 依赖   : M5Stack 板管理 3.3.8 (实测), 开发板选项 = M5Cardputer
 *          M5Cardputer 1.1.1 / M5Unified 0.2.20 / M5GFX 0.2.27 (实测通过)
 *          M5Unified 0.2.20 已有自定义波表 tone() 重载，无需升到 0.2.22
 *
 * 音频路径: 自定义 8bit 单周期波表
 *           -> Speaker_Class::tone(freq, UINT32_MAX, ch, true, wavetable, N)
 *           -> 8 个虚拟通道混音 -> ES8311 -> NS4150B -> 1W 喇叭 / 3.5mm
 * 包络路径: 每帧按 micros() 推进 ADSR，写 setChannelVolume(ch, v)
 * 说明   : M5Unified 自动完成 ES8311 的 I2C 寄存器初始化，本工程不碰寄存器。
 * 兼容   : 若换到更旧库、提示 tone() 找不到匹配重载，把 Synth.h 里
 *          PIANO_USE_CUSTOM_WAVETABLE 改成 0，退回库内置波形即可
 *          (0.2.20 及以上不需要)。
 *
 * ---- 烧录 (Arduino IDE) ----
 * 1. 文件 -> 首选项 添加 M5Stack 板管理 URL，板管理器装 "M5Stack" (3.3.8)
 * 2. 工具 -> 开发板 -> M5Stack -> M5Cardputer
 * 3. 库管理器安装 M5Unified / M5GFX / M5Cardputer（版本见上）
 * 4. 打开本 .ino，同目录 3 个 .h 会自动带上，直接编译上传
 * 5. 烧录前把侧面电源开关拨到 ON。若进不了下载模式：关机 -> 按住 G0 -> 上电 -> 松开
 *    PlatformIO 用户：把本文件复制为 src/main.cpp，并确认首行含 #include <Arduino.h>
 *
 * ---- 重烧 (arduino-cli, 本机已验证 2026-11-29) ----
 *   CLI = 工作区根目录/.tools/arduino-cli.exe
 *   "$CLI" compile --fqbn m5stack:esp32:m5stack_cardputer --build-path .tools/build cardputer-piano
 *   "$CLI" upload --fqbn m5stack:esp32:m5stack_cardputer --port COM12 --build-path .tools/build cardputer-piano
 *   上传走 esptool --before default-reset，ESP32-S3 原生 USB CDC 能自动进下载
 *   模式，无需按 G0；COM 口号以 arduino-cli board list 为准。
 *   串口 115200 打印 "[Cardputer Piano] ready" 表示 setup() 已跑完。
 *
 * ---- 琴键 (18 键，默认锁定 C 大调，怎么按都不跑调) ----
 *   白键:  q(B3)  a(C4)  s(D4)  d(E4)  f(F4)  g(G4)  h(A4)  j(B4)
 *          k(C5)  l(D5)  ;(E5)
 *   黑键:  w(C#4) e(D#4) t(F#4) y(G#4) u(A#4) o(C#5) p(D#5)
 *   r 与 i 故意留空 —— E/F 与 B/C 之间本来就没有黑键
 *
 * ---- 功能键 ----
 *   z / x      八度 -1 / +1 (-2..+2)
 *   c / v      音色上一个 / 下一个 (正弦 电钢 风琴 锯齿 方波)
 *   b          音阶循环 (半音 大调 小五 大五 蓝调 多利)
 *   n          主音循环 (C G D A F Bb Eb)
 *   - / =      移调 -1 / +1 半音
 *   , / .      音量 -/+ 12
 *   m          延音锁定开关 (主踏板方式，不依赖空格键映射)
 *   空格 按住  延音踏板 (若该键位映射可用；否则一律用 m)
 *   1 .. 7     当前音阶内的三和弦 (I ii iii IV V vi vii)
 *   Shift+琴键 强音 accent (硬件无力度感应，用它补偿)
 *   /          全部静音 / panic
 *
 * ---- 中文界面 ----
 *   CNFont.h 是自动生成的精简点阵字库：42 个汉字，中文 12x12 / ASCII 6x12，
 *   净数据约 2.1KB，只含界面用字。新增文案里的汉字必须同步重新生成字模，
 *   否则该字会显示成方框 (cnDraw 内已做缺字框提示)。
 *   生成方式见 CNFont.h 头注释：Windows simhei/consola + Python Pillow 二值化。
 *   版面 = 标题栏 / 键盘区 / 参数九宫格 / 双色帮助行 四区，240x135 局部重绘。
 *
 * ---- 已知限制 ----
 *   - 8 复音上限，超出时自动偷最早或正在 release 的声部
 *   - 8bit 波表有轻微量化噪声；要更干净需换 playRaw 16bit 自研合成
 *   - 1W 外放几乎没有低频，建议接 3.5mm 耳机/音箱
 *     (插入 3.5mm 后喇叭静音是硬件设计，不是 bug)
 *   - 切音色时已响的音仍是旧音色，下一个键生效（刻意不断音）
 *   - 不要用 fn 层按琴键：fn 会把字符映射到第三层，识别不到；Shift 是安全的
 *   - 音阶锁定时 18 个键被依次摊到音阶上，与钢琴黑白键不再一一对应（刻意）；
 *     音域也会变宽 (大调约 2.5 个八度，五声音阶约 3.5 个)，偏高时按 z 降八度
 */
#include <M5Cardputer.h>
#include <stdio.h>
#include <string.h>
#include "Wavetable.h"
#include "NoteMap.h"
#include "Synth.h"
#include "CNFont.h"     // 精简中文点阵字库: cnDraw / cnWidth / cnFind

static Synth synth;

static bool      cur[128], prv[128];
static bool      sustainLatch = false;
static bool      uiDirty = true;
static uint32_t  keySig = 0, lastKeySig = 0xFFFFFFFFu;
static uint32_t  lastInfo = 0;

static uint16_t C_BG, C_PANEL, C_FG, C_DIM, C_ACC, C_WARM, C_BORDER,
                C_KEY, C_KEYON, C_BLACKKEY;

static bool rose(char c) { uint8_t i = (uint8_t)c; return i < 128 &&  cur[i] && !prv[i]; }
static bool fell(char c) { uint8_t i = (uint8_t)c; return i < 128 && !cur[i] &&  prv[i]; }
static bool held(char c) { uint8_t i = (uint8_t)c; return i < 128 &&  cur[i]; }

// ---- 版面 240x135：0..17 标题 / 20..66 键盘 / 70..108 参数 / 109..134 帮助 ----
static constexpr int TITLE_H = 18;
static constexpr int KEYS_Y  = 20;
static constexpr int KEYS_H  = 46;
static constexpr int INFO_Y  = 70;
static constexpr int HELP_Y  = 110;

static void initColors() {
  auto& d = M5Cardputer.Display;
  C_BG       = d.color565(10, 12, 16);
  C_PANEL    = d.color565(19, 23, 30);
  C_FG       = d.color565(228, 232, 238);
  C_DIM      = d.color565(106, 118, 134);
  C_ACC      = d.color565(80, 200, 255);
  C_WARM     = d.color565(255, 178, 72);
  C_BORDER   = d.color565(48, 56, 68);
  C_KEY      = d.color565(42, 48, 58);
  C_KEYON    = d.color565(255, 178, 72);
  C_BLACKKEY = d.color565(18, 21, 27);
}

static void drawStatusBar() {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, 0, 240, TITLE_H, C_PANEL);
  d.fillRect(0, 0, 3, TITLE_H, C_ACC);          // 左侧强调竖条
  cnDraw(d, 8, 3, "电子琴", C_ACC, C_PANEL);

  char mid[40];                                 // 例: "电钢.C大调"
  snprintf(mid, sizeof(mid), "%s.%s%s",
           TIMBRES[synth.timbre].name,
           NOTE_NAMES[synth.root() % 12],
           SCALES[synth.scale].name);
  cnDraw(d, 52, 3, mid, C_FG, C_PANEL);

  char rv[12];
  const int voices = synth.activeVoices();
  snprintf(rv, sizeof(rv), "%d/8", voices);
  const int rx = 236 - cnWidth("复音") - 2 - cnWidth(rv);
  cnDraw(d, rx, 3, "复音", C_DIM, C_PANEL);
  cnDraw(d, rx + cnWidth("复音") + 2, 3, rv,
         voices >= 8 ? C_WARM : C_ACC, C_PANEL);
  d.fillRect(0, TITLE_H, 240, 1, C_BORDER);
}

// 11 白键 + 7 黑键；按下用暖色高亮，键位字母始终可见
static void drawKeys() {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, KEYS_Y - 2, 240, KEYS_H + 6, C_BG);

  static const int WHITE_STEPS[11] = {0, 1, 3, 5, 6, 8, 10, 12, 13, 15, 17};
  static const int BLACK_STEPS[7]  = {2, 4, 7, 9, 11, 14, 16};
  static const int BLACK_AFTER[7]  = {1, 2, 4, 5, 6, 8, 9};

  for (int w = 0; w < 11; ++w) {
    const int step = WHITE_STEPS[w];
    const int x = 10 + w * 20;
    const bool on = (keySig >> step) & 1u;
    const uint16_t body = on ? C_KEYON : C_KEY;
    d.fillRect(x, KEYS_Y, 19, KEYS_H, body);
    d.drawRect(x, KEYS_Y, 19, KEYS_H, C_BORDER);
    d.fillRect(x + 2, KEYS_Y + KEYS_H - 5, 15, 3, on ? C_BG : C_BORDER);
    char k[2] = { KEYS[step].key, 0 };
    cnDraw(d, x + 7, KEYS_Y + KEYS_H - 16, k, on ? C_BG : C_FG, body);
  }

  for (int b = 0; b < 7; ++b) {
    const int step = BLACK_STEPS[b];
    const int x = 10 + (BLACK_AFTER[b] + 1) * 20 - 6;
    const bool on = (keySig >> step) & 1u;
    d.fillRect(x, KEYS_Y, 12, 28, on ? C_KEYON : C_BLACKKEY);
    d.drawRect(x, KEYS_Y, 12, 28, C_BORDER);
    if (on) d.fillRect(x + 2, KEYS_Y + 22, 8, 3, C_BG);
  }
}

// 参数区：左侧当前音大字，右侧 3 列 x 3 行中文参数
static void drawInfo() {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, INFO_Y, 240, 38, C_PANEL);
  d.fillRect(0, INFO_Y, 240, 1, C_BORDER);

  char nb[8] = "--";
  const int n = synth.lastNote();
  if (n >= 0) noteName(n, nb, sizeof(nb));
  d.setTextSize(2);
  d.setTextColor(C_WARM, C_PANEL);
  d.setCursor(5, INFO_Y + 3);
  d.print(nb);
  d.setTextSize(1);
  cnDraw(d, 6, INFO_Y + 24, "当前", C_DIM, C_PANEL);

  const int cx[3] = {52, 116, 180};
  const int y0 = INFO_Y + 1, dy = 13;
  char val[12];

  cnDraw(d, cx[0], y0, "音色", C_DIM, C_PANEL);
  cnDraw(d, cx[0] + 26, y0, TIMBRES[synth.timbre].name, C_FG, C_PANEL);
  cnDraw(d, cx[1], y0, "音阶", C_DIM, C_PANEL);
  cnDraw(d, cx[1] + 26, y0, SCALES[synth.scale].name, C_FG, C_PANEL);
  cnDraw(d, cx[2], y0, "八度", C_DIM, C_PANEL);
  snprintf(val, sizeof(val), "%+d", (int)synth.octave);
  cnDraw(d, cx[2] + 26, y0, val, C_FG, C_PANEL);

  cnDraw(d, cx[0], y0 + dy, "主音", C_DIM, C_PANEL);
  cnDraw(d, cx[0] + 26, y0 + dy, NOTE_NAMES[synth.root() % 12], C_FG, C_PANEL);
  cnDraw(d, cx[1], y0 + dy, "移调", C_DIM, C_PANEL);
  snprintf(val, sizeof(val), "%+d", (int)synth.transpose);
  cnDraw(d, cx[1] + 26, y0 + dy, val, C_FG, C_PANEL);
  cnDraw(d, cx[2], y0 + dy, "音量", C_DIM, C_PANEL);
  snprintf(val, sizeof(val), "%d", (int)synth.masterVol);
  cnDraw(d, cx[2] + 26, y0 + dy, val, C_FG, C_PANEL);

  cnDraw(d, cx[0], y0 + 2 * dy, "延音", C_DIM, C_PANEL);
  cnDraw(d, cx[0] + 26, y0 + 2 * dy, synth.sustain ? "开" : "关",
         synth.sustain ? C_WARM : C_FG, C_PANEL);
  cnDraw(d, cx[1], y0 + 2 * dy, "强音", C_DIM, C_PANEL);
  cnDraw(d, cx[1] + 26, y0 + 2 * dy, synth.accent ? "有" : "无",
         synth.accent ? C_WARM : C_FG, C_PANEL);
  cnDraw(d, cx[2], y0 + 2 * dy, "锁定", C_DIM, C_PANEL);
  cnDraw(d, cx[2] + 26, y0 + 2 * dy, sustainLatch ? "开" : "关",
         sustainLatch ? C_WARM : C_FG, C_PANEL);
}

// 帮助区：键位亮色、功能暗色，两段式排版，避免中英混排宽度失控
static void drawHelp() {
  auto& d = M5Cardputer.Display;
  d.fillRect(0, HELP_Y - 1, 240, 25, C_BG);
  d.fillRect(0, HELP_Y - 1, 240, 1, C_BORDER);

  static const char* K1[] = {"z/x", "c/v", "b", "n", "-/="};
  static const char* T1[] = {"八度", "音色", "音阶", "主音", "移调"};
  static const char* K2[] = {"1-7", "空格", "Shift", "/", "m"};
  static const char* T2[] = {"和弦", "延音", "强音", "静音", "锁定"};

  int x = 3;
  for (int i = 0; i < 5; ++i) {
    cnDraw(d, x, HELP_Y, K1[i], C_ACC, C_BG);
    x += cnWidth(K1[i]);
    cnDraw(d, x, HELP_Y, T1[i], C_DIM, C_BG);
    x += cnWidth(T1[i]) + 6;
  }
  x = 3;
  for (int i = 0; i < 5; ++i) {
    cnDraw(d, x, HELP_Y + 12, K2[i], C_ACC, C_BG);
    x += cnWidth(K2[i]);
    cnDraw(d, x, HELP_Y + 12, T2[i], C_DIM, C_BG);
    x += cnWidth(T2[i]) + 6;
  }
}

void setup() {
  synth.begin();               // M5.config() + ES8311 + TCA8418 + LCD
  initColors();
  Serial.begin(115200);
  Serial.println("[Cardputer Piano] ready");

  M5Cardputer.Display.fillScreen(C_BG);
  drawStatusBar();
  drawKeys();
  drawInfo();
  drawHelp();
  lastKeySig = keySig;
  uiDirty = false;
}

void loop() {
  // 官方文档要求：loop 里必须调 update()，且尽量避免阻塞
  M5Cardputer.update();

  memcpy(prv, cur, sizeof(cur));
  memset(cur, 0, sizeof(cur));

  auto& ks = M5Cardputer.Keyboard.keysState();
  for (char c : ks.word) {
    const char l = lowerKey(c);       // Shift 层是大写，先归一化
    if ((uint8_t)l < 128) cur[(uint8_t)l] = 1;
  }
  if (ks.space) cur[' '] = 1;
  synth.accent = ks.shift;

  // ---- 功能键（只在上升沿动作）----
  int tmp;
  if (rose('z')) { tmp = (int)synth.octave - 1; if (tmp < -2) tmp = -2; synth.octave = (int8_t)tmp; uiDirty = true; }
  if (rose('x')) { tmp = (int)synth.octave + 1; if (tmp >  2) tmp =  2; synth.octave = (int8_t)tmp; uiDirty = true; }
  if (rose('c')) { synth.timbre = (uint8_t)((synth.timbre + TIMBRE_COUNT - 1) % TIMBRE_COUNT); uiDirty = true; }
  if (rose('v')) { synth.timbre = (uint8_t)((synth.timbre + 1) % TIMBRE_COUNT);                 uiDirty = true; }
  if (rose('b')) { synth.scale  = (uint8_t)((synth.scale + 1) % SCALE_COUNT);                  uiDirty = true; }
  if (rose('n')) { synth.rootIdx = (int8_t)((synth.rootIdx + 1) % ROOT_COUNT);                 uiDirty = true; }
  if (rose('m')) { sustainLatch = !sustainLatch; uiDirty = true; }
  if (rose('/')) { synth.panic(); uiDirty = true; }
  if (rose(',')) { tmp = (int)synth.masterVol - 12; if (tmp < 0) tmp = 0;     synth.setVolume((uint8_t)tmp); uiDirty = true; }
  if (rose('.')) { tmp = (int)synth.masterVol + 12; if (tmp > 255) tmp = 255; synth.setVolume((uint8_t)tmp); uiDirty = true; }
  if (rose('-')) { tmp = (int)synth.transpose - 1; if (tmp < -12) tmp = -12; synth.transpose = (int8_t)tmp; uiDirty = true; }
  if (rose('=')) { tmp = (int)synth.transpose + 1; if (tmp >  12) tmp =  12; synth.transpose = (int8_t)tmp; uiDirty = true; }

  // ---- 数字 1..7：当前音阶内的三和弦 ----
  for (int dg = 0; dg < 7; ++dg) {
    const char c = (char)('1' + dg);
    if (rose(c)) synth.chordOn(dg);
    if (fell(c)) synth.chordOff(dg);
  }

  // ---- 延音踏板：空格按住，或 m 键锁定 ----
  const bool pedal = sustainLatch || held(' ');
  if (pedal && !synth.sustain) { synth.sustain = true; uiDirty = true; }
  if (!pedal && synth.sustain) { synth.sustain = false; synth.releaseSustained(); uiDirty = true; }

  // ---- 琴键边沿：按下 note on，抬起 note off ----
  uint32_t sig = 0;
  for (int i = 0; i < KEY_COUNT; ++i) if (held(KEYS[i].key)) sig |= (1u << i);
  keySig = sig;
  for (int i = 0; i < KEY_COUNT; ++i) {
    const char c = KEYS[i].key;
    if (rose(c)) synth.noteOnStep(i, (int8_t)i);
    if (fell(c)) synth.noteOffByKey((int8_t)i);
  }

  synth.update();   // 按绝对时间推进 ADSR

  // ---- 局部重绘：帮助区静态，只在 setup 画一次；避免全屏刷导致包络掉帧 ----
  if (uiDirty)              { drawStatusBar(); uiDirty = false; }
  if (keySig != lastKeySig) { drawKeys(); lastKeySig = keySig; }
  if (millis() - lastInfo > 120) {
    drawInfo();
    drawStatusBar();        // 标题栏的复音数随弹奏实时变化
    lastInfo = millis();
  }
}
