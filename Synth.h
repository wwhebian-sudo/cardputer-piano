#pragma once
#include <Arduino.h>
#include <M5Cardputer.h>
#include "Wavetable.h"
#include "NoteMap.h"

// M5Unified 提供 8 个公共虚拟通道 (0..7)，库内部负责混音与 ES8311 输出。
// 一个 voice 占一个通道，因此复音数 = 8，够弹三和弦与多数双手织体。
static constexpr int VOICES = 8;

// 已验证 M5Unified 0.2.20 起就有自定义波表重载（正常保持 1）。
// 若换到更旧库、提示 tone() 找不到匹配重载，把 1 改成 0：退回库内置波形，
// 音色切换失效，但复音 / ADSR / 键盘 / UI 全部照常。
#ifndef PIANO_USE_CUSTOM_WAVETABLE
#define PIANO_USE_CUSTOM_WAVETABLE 1
#endif

struct Voice {
  bool     active      = false;
  uint8_t  ch          = 0;
  int8_t   note        = 0;
  int8_t   keyIdx      = -1;   // 触发它的物理键；和弦音用 >=100 的标记
  uint8_t  velocity    = 200;
  uint32_t t_on        = 0;    // us
  uint32_t t_off       = 0;    // us，进入 release 的时刻
  bool     releasing   = false;
  bool     sustained   = false;
  uint8_t  lastVol     = 0;
  uint8_t  releaseFrom = 0;
};

class Synth {
public:
  WaveTable tables[TIMBRE_COUNT];
  Voice     v[VOICES];

  uint8_t timbre    = TIMBRE_EPIANO;
  uint8_t scale     = 1;          // Major
  int8_t  rootIdx   = 0;          // index into ROOTS
  int8_t  transpose = 0;          // 半音
  int8_t  octave    = 0;          // -2 .. +2
  uint8_t masterVol = 150;
  bool    sustain   = false;      // 延音踏板（空格按住 或 m 键锁定）
  bool    accent    = false;      // Shift 强音

  int8_t root() const { return ROOTS[rootIdx]; }

  void begin() {
    for (int i = 0; i < TIMBRE_COUNT; ++i) buildWaveTable(tables[i], (uint8_t)i);

    auto cfg = M5.config();
    cfg.internal_spk = true;    // Cardputer-Adv 的 ES8311 通路
    cfg.internal_mic = false;
    M5Cardputer.begin(cfg, true);   // true = 同时初始化 TCA8418 键盘

    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Speaker.setVolume(masterVol);
    for (int i = 0; i < VOICES; ++i) M5Cardputer.Speaker.setChannelVolume(i, 0);
  }

  static float freqOf(int midi) {
    return 440.0f * powf(2.0f, ((float)midi - 69.0f) / 12.0f);
  }

  void setVolume(uint8_t vol) {
    masterVol = vol;
    M5Cardputer.Speaker.setVolume(vol);
  }

  int allocVoice() {
    for (int i = 0; i < VOICES; ++i) if (!v[i].active) return i;
    // 8 个都占满：优先抢正在 release 的，否则抢最早按下的
    for (int i = 0; i < VOICES; ++i) {
      if (v[i].releasing) {
        M5Cardputer.Speaker.stop(v[i].ch);
        v[i].active = false;
        return i;
      }
    }
    int best = 0;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int i = 0; i < VOICES; ++i) {
      if (v[i].t_on < oldest) { oldest = v[i].t_on; best = i; }
    }
    M5Cardputer.Speaker.stop(v[best].ch);
    v[best].active = false;
    return best;
  }

  uint8_t makeVelocity() const {
    // 硬件没有力度感应，用 Shift 当 accent，再加一点点 humanize 避免机械感
    int base = accent ? 255 : 196;
    base += (int)(micros() % 13) - 6;
    if (base < 0)   base = 0;
    if (base > 255) base = 255;
    return (uint8_t)base;
  }

  void noteOn(int midi, int8_t keyIdx) {
    const int i = allocVoice();
    Voice& x = v[i];
    x.active      = true;
    x.ch          = (uint8_t)i;
    x.note        = (int8_t)constrain(midi, 0, 127);
    x.keyIdx      = keyIdx;
    x.velocity    = makeVelocity();
    x.t_on        = micros();
    x.releasing   = false;
    x.sustained   = false;
    x.lastVol     = 0;
    x.releaseFrom = 0;

    M5Cardputer.Speaker.setChannelVolume(i, 0);
    // 自定义单周期波表 + UINT32_MAX 时长 = 无限循环，音高由 frequency 决定
#if PIANO_USE_CUSTOM_WAVETABLE
    M5Cardputer.Speaker.tone(freqOf(midi), UINT32_MAX, i, true,
                             tables[timbre], WT_SIZE, false);
#else
    M5Cardputer.Speaker.tone(freqOf(midi), UINT32_MAX, i, true);
#endif
  }

  void noteOnStep(int step, int8_t keyIdx) {
    noteOn(stepToNote(step, scale, root(), transpose, octave), keyIdx);
  }

  void startRelease(int i) {
    if (!v[i].active || v[i].releasing) return;
    v[i].releasing = true;
    v[i].t_off     = micros();
    // 极短按键可能还没跑过一帧包络，给个下限，避免整个音被吞掉
    const uint8_t floorVol = (uint8_t)((float)v[i].velocity * 0.25f);
    v[i].releaseFrom = (v[i].lastVol > floorVol) ? v[i].lastVol : floorVol;
  }

  void noteOffByKey(int8_t keyIdx) {
    for (int i = 0; i < VOICES; ++i) {
      if (!v[i].active || v[i].releasing || v[i].keyIdx != keyIdx) continue;
      if (sustain) v[i].sustained = true;
      else         startRelease(i);
    }
  }

  // 松开踏板：把被延音挂住的音统一送进 release
  void releaseSustained() {
    for (int i = 0; i < VOICES; ++i) {
      if (v[i].active && v[i].sustained) {
        v[i].sustained = false;
        startRelease(i);
      }
    }
  }

  void chordOn(int degree) {
    int notes[3];
    chordNotes(degree, scale, root(), transpose, octave, notes);
    const int8_t tag = (int8_t)(100 + degree);
    for (int k = 0; k < 3; ++k) noteOn(notes[k], tag);
  }

  void chordOff(int degree) { noteOffByKey((int8_t)(100 + degree)); }

  void panic() {
    for (int i = 0; i < VOICES; ++i) {
      M5Cardputer.Speaker.stop(i);
      v[i].active    = false;
      v[i].releasing = false;
      v[i].sustained = false;
      v[i].lastVol   = 0;
    }
  }

  int activeVoices() const {
    int n = 0;
    for (int i = 0; i < VOICES; ++i) if (v[i].active && !v[i].releasing) ++n;
    return n;
  }

  int lastNote() const {
    uint32_t newest = 0;
    int note = -1;
    for (int i = 0; i < VOICES; ++i) {
      if (v[i].active && !v[i].releasing && v[i].t_on >= newest) {
        newest = v[i].t_on;
        note = v[i].note;
      }
    }
    return note;
  }

  // 每帧调用：按绝对时间推进 ADSR，写 setChannelVolume。
  // 不用 delay，也不按帧数计时，所以 UI 重绘快慢不会影响包络时长。
  void update() {
    const uint32_t now = micros();
    const TimbreDef& td = TIMBRES[timbre];
    const float a = td.attack_ms  * 1000.0f;
    const float d = td.decay_ms   * 1000.0f;
    const float r = td.release_ms * 1000.0f;

    for (int i = 0; i < VOICES; ++i) {
      Voice& x = v[i];
      if (!x.active) continue;

      float env = 0.0f;
      if (!x.releasing) {
        const uint32_t dt = now - x.t_on;
        if (dt < (uint32_t)a) {
          env = (a > 0.0f) ? (float)dt / a : 1.0f;
        } else if (dt < (uint32_t)(a + d)) {
          env = 1.0f - (1.0f - td.sustain) * ((float)dt - a) / (d > 0.0f ? d : 1.0f);
        } else {
          env = td.sustain;
        }
      } else {
        const uint32_t dt = now - x.t_off;
        if (dt >= (uint32_t)r) {
          M5Cardputer.Speaker.stop(x.ch);
          x.active = false;
          continue;
        }
        const float from = (float)x.releaseFrom / 255.0f;
        env = from * (1.0f - (float)dt / (r > 0.0f ? r : 1.0f));
      }

      int vol = (int)(env * (float)x.velocity + 0.5f);
      if (vol < 0)   vol = 0;
      if (vol > 255) vol = 255;
      if ((uint8_t)vol != x.lastVol) {
        M5Cardputer.Speaker.setChannelVolume(x.ch, (uint8_t)vol);
        x.lastVol = (uint8_t)vol;
      }
    }
  }
};
