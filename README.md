<!-- en-overview-added -->
> **English Overview** · *Full Chinese documentation is preserved below.*

# cardputer-piano

Electronic piano firmware for **M5Stack Cardputer ADV** with responsive physical keyboard playback.

- **Hardware / Platform**: M5Stack Cardputer ADV (ESP32-S3)
- **Author**: [Hebian (`wwhebian-sudo`)](https://github.com/wwhebian-sudo)

---

# Cardputer 电子琴 (Piano)

给 M5Stack Cardputer ADV 写的电子琴固件：中文界面、多音色波表合成、键盘演奏。纯 Arduino 单工程，含字库 `CNFont.h`、音名映射 `NoteMap.h`、合成器 `Synth.h`、波表 `Wavetable.h`。

## 硬件与编译
- M5Stack Cardputer ADV（ESP32-S3）

```bash
arduino-cli compile --fqbn m5stack:esp32:m5stack_cardputer cardputer-piano
arduino-cli upload  --fqbn m5stack:esp32:m5stack_cardputer -p COM12 cardputer-piano
```

## 许可
MIT，见 [LICENSE](LICENSE)。
