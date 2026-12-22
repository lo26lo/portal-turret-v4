#pragma once

// Presentation only. All time values are elapsed milliseconds, including across
// millis() rollover. No peripheral, network, motion or command dependencies.
#include "PersonalityData.h"
#include <string.h>

namespace personality {
constexpr uint8_t PROFILE_COUNT = sizeof(profiles) / sizeof(profiles[0]);
constexpr uint8_t SCENE_COUNT = sizeof(scenes) / sizeof(scenes[0]);
enum Option : uint8_t { Automatic = 1, AudioCues = 2, Nap = 4, Secrets = 8 };

struct Frame {
  bool active = false;
  bool asleep = false;
  uint8_t profile = 1;
  uint8_t options = Automatic | Nap | Secrets;
  uint8_t scene = 0; // 1-based; zero is intermission.
  uint8_t emotion = 0;
  uint8_t sides = 0; // Only the accent lights and the OLED drawing.
  uint8_t brightness = 0;
  uint8_t levels[5] = {};
};

class Show {
public:
  const Frame &View() const { return frame; }

  bool Start(uint32_t now, uint8_t profile, uint8_t options) {
    if (frame.active || profile >= PROFILE_COUNT || options > 15) {
      return false;
    }
    frame.active = true;
    previous = now;
    seed = now ^ 0x9e3779b9U;
    memset(recent, 0, sizeof(recent));
    secretWait = 0;
    SetProfile(profile, options);
    return true;
  }

  void Stop() {
    frame = Frame();
    pending = 0;
  }

  bool Configure(uint8_t profile, uint8_t options) {
    if (!frame.active || profile >= PROFILE_COUNT || options > 15) {
      return false;
    }
    if (profile != frame.profile) {
      SetProfile(profile, options);
      return true;
    }
    frame.options = options;
    if (!(options & AudioCues)) {
      pending = 0;
    }
    if ((frame.asleep && !(options & Nap)) || (frame.scene && scenes[frame.scene - 1].secret && !(options & Secrets))) {
      Rest();
    }
    return true;
  }

  bool Play(uint8_t number) {
    if (!frame.active || !number || number > SCENE_COUNT) {
      return false;
    }
    const Scene &s = scenes[number - 1];
    if (s.secret && !(frame.options & Secrets)) {
      return false;
    }
    memmove(recent + 1, recent, sizeof(recent) - 1);
    recent[0] = number;
    secretWait = s.secret ? 8 : (secretWait > 0 ? secretWait - 1 : 0);
    frame.asleep = false;
    frame.scene = number;
    beat = 0;
    elapsed = 0;
    Change(0, s.sleepy ? 6 : -4);
    Change(1, strchr("FTA", emotions[beats[s.first].emotion].id) ? -6 : 3);
    Change(2, -7);
    Change(3, frame.levels[4] > 40 ? 4 : -4);
    Change(4, -30);
    Step();
    Eye();
    return true;
  }

  uint8_t TakeNote() {
    uint8_t note = pending;
    pending = 0;
    return note;
  }

  void Tick(uint32_t now) {
    if (!frame.active) {
      return;
    }
    // Never replay an entire missed show after a long pause.
    uint32_t delta = now - previous;
    previous = now;
    if (delta > 500) {
      delta = 500;
    }
    elapsed += delta;
    meterMs += delta;
    if (meterMs >= 5000) {
      meterMs -= 5000;
      Life();
    }
    if (frame.scene) {
      const Scene &s = scenes[frame.scene - 1];
      uint16_t duration = beats[s.first + beat].ms;
      if (elapsed >= duration) {
        elapsed -= duration;
        if (++beat == s.length) {
          Rest();
        } else {
          Step();
        }
      }
    } else {
      Intermission();
    }
    Eye();
  }

private:
  Frame frame;
  uint32_t seed = 1, previous = 0, elapsed = 0, pause = 0, blink = 0;
  uint16_t meterMs = 0;
  uint8_t beat = 0, pending = 0, secretWait = 0, recent[5] = {};

  uint32_t Pick(uint32_t count) {
    seed = seed * 1664525U + 1013904223U;
    return (seed >> 8) % count;
  }

  void Change(uint8_t i, int delta) {
    int value = frame.levels[i] + delta;
    frame.levels[i] = value < 0 ? 0 : value > 100 ? 100 : value;
  }

  void SetProfile(uint8_t profile, uint8_t options) {
    frame.profile = profile;
    frame.options = options;
    memcpy(frame.levels, profiles[profile].levels, sizeof(frame.levels));
    meterMs = 0;
    Rest();
    pause = 3500;
    Eye();
  }

  void Rest() {
    frame.asleep = false;
    frame.scene = frame.sides = frame.emotion = pending = 0;
    elapsed = 0;
    blink = 2300 + Pick(3100);
    pause = profiles[frame.profile].rest * 10U * (95 + frame.levels[3] / 3 - frame.levels[4] / 2) + Pick(4000);
  }

  void Step() {
    const Beat &b = beats[scenes[frame.scene - 1].first + beat];
    frame.emotion = b.emotion;
    frame.sides = b.sides;
    pending = (frame.options & AudioCues) ? b.note : 0;
  }

  void Life() {
    const uint8_t *base = profiles[frame.profile].levels;
    Change(0, frame.asleep ? 7 : -1);
    Change(1, (frame.levels[1] < base[1]) - (frame.levels[1] > base[1]));
    Change(2, 1 + base[2] / 40);
    Change(3, frame.levels[4] > 60 ? -2 : 1);
    Change(4, frame.asleep ? -4 : 3);
    if (!(frame.options & Nap) && frame.levels[0] < 12) {
      Change(0, 18);
    }
  }

  uint8_t Weight(const Scene &s) const {
    const uint8_t *v = frame.levels;
    const char c = emotions[beats[s.first].emotion].id;
    uint8_t weight = strchr(profiles[frame.profile].favorites, c) ? 12 : 2;
    if (strchr("AF", c)) {
      weight += (200 - v[1] - v[3]) / 12;
    } else if (strchr("JVR", c)) {
      weight += (v[0] + v[1]) / 18;
    } else if (strchr("MQP", c)) {
      weight += (v[2] + v[4]) / 16;
    } else if (strchr("THLDC", c)) {
      weight += (100 - v[0] + v[3]) / 17;
    }
    return weight + (s.sleepy && v[0] < 30 ? 28 : 0);
  }

  uint8_t Choose() {
    bool secret = (frame.options & Secrets) && secretWait == 0 && Pick(32) == 0;
    uint16_t total = 0;
    uint8_t selected = 0;
    for (uint8_t i = 0; i < SCENE_COUNT; i++) {
      const Scene &s = scenes[i];
      if (s.secret != secret || (s.sleepy && !(frame.options & Nap)) || memchr(recent, i + 1, sizeof(recent))) {
        continue;
      }
      uint8_t weight = Weight(s);
      total += weight;
      if (Pick(total) < weight) {
        selected = i + 1;
      }
    }
    return selected;
  }

  void Intermission() {
    const uint8_t *v = frame.levels;
    if (frame.asleep) {
      if (v[0] >= 78) {
        Rest();
      }
    } else if ((frame.options & Nap) && v[0] <= 10) {
      frame.asleep = true;
      frame.emotion = 4;
      elapsed = 0;
    } else if ((frame.options & Automatic) && elapsed >= pause) {
      Play(Choose());
    } else {
      if (elapsed > blink + 200) {
        blink = elapsed + 2600 + Pick(4100);
      }
      // Drowsy, annoyed / curious, or calm / thoughtful.
      frame.emotion = v[0] < 26 ? 4 : v[4] > 67 ? (v[3] < 45 ? 9 : 12) : v[1] > 44 ? 0 : 3;
    }
  }

  void Eye() {
    const Emotion &e = emotions[frame.emotion];
    int phase = elapsed % e.period * 200 / e.period;
    int value = e.floor + (phase < 100 ? phase : 200 - phase) * (100 - e.floor) / 100;
    if (frame.asleep) {
      value /= 6;
    } else if (frame.scene == 0) {
      uint32_t distance = elapsed < blink ? blink - elapsed : elapsed - blink;
      if (distance < 110) {
        value = value * distance / 110;
      }
    } else if (e.id == 'M' && (elapsed % 1300 / 185 == 1 || elapsed % 1300 / 185 == 3)) {
      value /= 4;
    }
    frame.brightness = value;
  }
};
} // namespace personality
