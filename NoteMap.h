#pragma once
#include <Arduino.h>
#include <stdio.h>

// 18 个琴键，按音高顺序排成一条「阶梯」。
// semi 是相对 C4 (MIDI 60) 的半音数。r 与 i 故意留空——
// 那两个位置在钢琴上本来就没有黑键（E/F 与 B/C 之间）。
struct KeyDef {
  char    key;
  int8_t  semi;
  bool    black;
};

static const KeyDef KEYS[] = {
  {'q', -1, false}, {'a',  0, false}, {'w',  1, true }, {'s',  2, false},
  {'e',  3, true }, {'d',  4, false}, {'f',  5, false}, {'t',  6, true },
  {'g',  7, false}, {'y',  8, true }, {'h',  9, false}, {'u', 10, true },
  {'j', 11, false}, {'k', 12, false}, {'o', 13, true }, {'l', 14, false},
  {'p', 15, true }, {';', 16, false},
};
static constexpr int KEY_COUNT = (int)(sizeof(KEYS) / sizeof(KEYS[0]));  // 18

struct ScaleDef {
  const char* name;
  uint8_t     len;
  uint8_t     steps[12];
};

// 音阶锁定时，阶梯索引被量化到音阶度数：不管怎么按都落在这几个音里。
static const ScaleDef SCALES[] = {
  {"半音", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
  {"大调",  7, {0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0}},
  {"小五",  5, {0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0}},
  {"大五",  5, {0, 2, 4, 7, 9, 0, 0, 0, 0, 0, 0, 0}},
  {"蓝调",  6, {0, 3, 5, 6, 7, 10, 0, 0, 0, 0, 0, 0}},
  {"多利",  7, {0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0}},
};
static constexpr int SCALE_COUNT = (int)(sizeof(SCALES) / sizeof(SCALES[0]));

// 常用转调主音
static const int8_t ROOTS[] = {0, 7, 2, 9, 5, 10, 3};  // C G D A F Bb Eb
static constexpr int ROOT_COUNT = (int)(sizeof(ROOTS) / sizeof(ROOTS[0]));

inline char lowerKey(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

inline int keyIndex(char c) {
  const char l = lowerKey(c);
  for (int i = 0; i < KEY_COUNT; ++i) if (KEYS[i].key == l) return i;
  return -1;
}

// 把阶梯索引换算成 MIDI note。
// 半音阶模式用 KEYS[].semi（相对 C4 的半音）；音阶锁定模式把 18 个键
// 依次摊到音阶度数上。两种模式最后都要加上 60 (C4) 才是 MIDI 音符号。
inline int stepToNote(int step, uint8_t scaleIdx, int8_t root,
                      int8_t transpose, int8_t octave) {
  int semi = 0;
  if (scaleIdx == 0) {
    semi = (int)KEYS[step].semi;
  } else {
    const ScaleDef& s = SCALES[scaleIdx];
    const int oct = step / (int)s.len;
    const int deg = step % (int)s.len;
    semi = (int)root + oct * 12 + (int)s.steps[deg];
  }
  int midi = 60 + semi + (int)transpose + (int)octave * 12;
  if (midi < 0)   midi = 0;
  if (midi > 127) midi = 127;
  return midi;
}

// 音阶内三和弦：取第 degree 度，往上叠 3 度与 5 度
inline void chordNotes(int degree, uint8_t scaleIdx, int8_t root,
                       int8_t transpose, int8_t octave, int* out) {
  const ScaleDef& s = SCALES[scaleIdx];
  for (int k = 0; k < 3; ++k) {
    const int d = degree + k * 2;
    const int oct = d / (int)s.len;
    const int deg = d % (int)s.len;
    int midi = 60 + (int)root + oct * 12 + (int)s.steps[deg]
               + (int)transpose + (int)octave * 12;
    if (midi < 0)   midi = 0;
    if (midi > 127) midi = 127;
    out[k] = midi;
  }
}

static const char* NOTE_NAMES[12] = {
  "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

inline void noteName(int midi, char* buf, size_t len) {
  if (midi < 0 || midi > 127) { snprintf(buf, len, "--"); return; }
  snprintf(buf, len, "%s%d", NOTE_NAMES[midi % 12], midi / 12 - 1);
}
