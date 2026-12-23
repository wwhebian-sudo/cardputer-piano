#pragma once
#include <Arduino.h>
#include <math.h>

static constexpr float WT_TWO_PI = 6.28318530717958647692f;

// M5Unified 的 tone() 自定义波表重载要求 8bit unsigned、中心值 128 的单周期数据。
// 播放时库内部以 sample_rate = frequency * WT_SIZE 循环输出，所以改波表就等于改音色。
static constexpr int WT_SIZE = 256;
using WaveTable = uint8_t[WT_SIZE];

enum Timbre : uint8_t {
  TIMBRE_SINE = 0,
  TIMBRE_EPIANO,
  TIMBRE_ORGAN,
  TIMBRE_SAW,
  TIMBRE_SQUARE,
  TIMBRE_COUNT
};

struct TimbreDef {
  const char* name;
  float attack_ms;
  float decay_ms;
  float sustain;      // 0..1
  float release_ms;
};

// 每个音色配一套包络。电钢刻意做成「快起音 + 明显衰减」，用来模拟敲击感。
static const TimbreDef TIMBRES[TIMBRE_COUNT] = {
  {"正弦",      8.0f, 120.0f, 0.75f, 180.0f},
  {"电钢",      4.0f, 420.0f, 0.35f, 260.0f},
  {"风琴",     12.0f,  60.0f, 0.90f, 120.0f},
  {"锯齿",      6.0f, 160.0f, 0.70f, 200.0f},
  {"方波",      4.0f, 100.0f, 0.65f, 140.0f},
};

inline void buildWaveTable(WaveTable& out, uint8_t idx) {
  for (int i = 0; i < WT_SIZE; ++i) {
    const float ph = WT_TWO_PI * (float)i / (float)WT_SIZE;
    float v = 0.0f;
    switch (idx) {
      case TIMBRE_SINE:
        v = sinf(ph);
        break;
      case TIMBRE_EPIANO:
        v = sinf(ph) + 0.42f * sinf(2.0f * ph) + 0.16f * sinf(3.0f * ph)
            + 0.06f * sinf(4.0f * ph);
        v *= 0.72f;
        break;
      case TIMBRE_ORGAN:
        v = sinf(ph) + 0.50f * sinf(2.0f * ph) + 0.33f * sinf(3.0f * ph)
            + 0.22f * sinf(4.0f * ph) + 0.14f * sinf(5.0f * ph);
        v *= 0.48f;
        break;
      case TIMBRE_SAW:
        // 带限锯齿：只累加前 12 次谐波，避免 1W 小喇叭上刺耳的混叠
        for (int h = 1; h <= 12; ++h) v += sinf((float)h * ph) / (float)h;
        v *= 0.42f;
        break;
      case TIMBRE_SQUARE:
        for (int h = 1; h <= 15; h += 2) v += sinf((float)h * ph) / (float)h;
        v *= 0.55f;
        break;
      default:
        v = sinf(ph);
        break;
    }
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    out[i] = (uint8_t)(128.0f + v * 120.0f + 0.5f);
  }
}
