// Standalone checks for the presentation, without board drivers or a connection.
#include "logic/PersonalityProtocol.h"
#include "ui/PersonalityFace.h"

#include <assert.h>
#include <stdio.h>
#include <string>

using namespace personality;

struct Canvas {
  int color = 1;
  unsigned count = 0;
  void pixel(int x, int y) {
    assert(x >= 0 && x < 128 && y >= 12 && y <= 51);
    ++count;
  }
  void drawLine(int x1, int y1, int x2, int y2) {
    pixel(x1, y1);
    pixel(x2, y2);
  }
  void drawDisc(int x, int y, int radius) { drawEllipse(x, y, radius, radius); }
  void drawEllipse(int x, int y, int rx, int ry) { drawLine(x - rx, y - ry, x + rx, y + ry); }
  void setDrawColor(int value) { color = value; }
  void drawUTF8(int x, int y, const char *text) { drawLine(x, y - 8, x + 6 * logic::Utf8Length(text), y); }
};

static void CheckFace(const Frame &f) {
  for (bool french : {false, true}) {
    logic::MenuScreen screen;
    RenderFace(screen, f, french);
    assert(screen.graphic == logic::Graphic::Personality);
    for (const auto &line : screen.line) {
      assert(logic::Utf8Length(line) <= logic::SCREEN_COLUMNS);
    }
    Canvas c;
    DrawFace(c, screen);
    assert(c.color == 1 && c.count > 0);
  }
}

static std::string Snapshot(const Frame &f) {
  std::string out;
  logic::JsonWriter<std::string> json(out);
  WriteStatus(json, f);
  return out;
}

static void Protocol() {
  assert(Parse("", "", "").op == Operation::Status);
  assert(Parse("off", "", "").op == Operation::Stop);
  assert(Parse("off", "x", "").op == Operation::Invalid);
  auto r = Parse("on", "", "");
  assert(r.op == Operation::Start && r.profile == 1 && r.flags == 13);
  r = Parse("set", "zEn", "0");
  assert(r.op == Operation::Configure && r.profile == 6 && r.flags == 0);
  assert(Parse("on", "unknown", "13").op == Operation::Invalid);
  assert(Parse("set", "Pixel", "16").op == Operation::Invalid);
  assert(Parse("on", "Pixel", "1 0").op == Operation::Invalid);
  assert(Parse("play", "40", "").op == Operation::Play);
  assert(Parse("play", "1", "1").op == Operation::Invalid);
  for (const auto *bad : {"", "-1", "0", "x", "41", "12x", "9999", "+1", "1 "}) {
    assert(Parse("play", bad, "").op == Operation::Invalid);
  }
  Show show;
  assert(!show.Play(1) && !show.Configure(0, 13));
  assert(!show.Start(0, 7, 13) && !show.Start(0, 0, 16));
  assert(Snapshot(show.View()) == "{\"version\":1,\"active\":false}");
  assert(show.Start(0, 1, 13) && !show.Start(1, 1, 13));
  assert(!show.Play(0) && !show.Play(41));
  assert(!show.Configure(0, 16) && !show.Configure(7, 0));
  assert(show.Play(40));
  assert(Snapshot(show.View()).find("\"scene\":40") != std::string::npos);
  assert(show.Configure(1, 0) && !show.View().scene && !show.Play(31));
  for (uint32_t time = 0; time < 1000000; time += 250) {
    show.Tick(time);
    assert(!show.View().scene && !show.View().asleep && !show.TakeNote());
  }
  assert(show.Configure(4, Nap) && show.View().levels[0] == profiles[4].levels[0]);
  for (uint32_t time = 1000000; time < 1080000; time += 250) {
    show.Tick(time);
  }
  assert(show.View().asleep);
  CheckFace(show.View());
  assert(show.Configure(4, 0) && !show.View().asleep);
  show.Stop();
  assert(!show.View().active && !show.TakeNote());
}

static void FaceCombinations() {
  Frame f;
  for (f.profile = 0; f.profile < PROFILE_COUNT; ++f.profile) {
    for (f.emotion = 0; f.emotion < 15; ++f.emotion) {
      for (f.sides = 0; f.sides < 4; ++f.sides) {
        for (int light : {0, 12, 100}) {
          f.brightness = light;
          CheckFace(f);
        }
      }
    }
  }
}

static void Scenes() {
  bool seen[15] = {};
  for (uint8_t i = 0; i < SCENE_COUNT; i++) {
    Show show;
    uint32_t now = UINT32_MAX - 17000;
    assert(show.Start(now, 1, AudioCues | Secrets));
    // A manual start must not inherit elapsed time from a long intermission.
    for (unsigned n = 0; n < 32; n++) {
      show.Tick(now += 500);
    }
    assert(show.Play(i + 1));
    const auto &s = scenes[i];
    for (uint8_t j = 0; j < s.length; j++) {
      const auto &b = beats[s.first + j];
      assert(b.ms >= 500);
      assert(show.TakeNote() == b.note && !show.TakeNote());
      for (unsigned t = 0; t < b.ms; t += 25) {
        const auto &f = show.View();
        assert(f.active && f.scene == i + 1 && !f.asleep);
        assert(f.emotion == b.emotion && f.sides == b.sides && f.brightness <= 100);
        seen[f.emotion] = true;
        CheckFace(f);
        show.Tick(now += (b.ms - t > 25 ? 25 : b.ms - t));
      }
    }
    assert(!show.View().scene && !show.View().sides);
    assert(show.Play(i + 1));
    assert(show.Configure(1, Secrets) && !show.TakeNote());
    show.Stop();
    assert(!show.TakeNote());
  }
  for (bool used : seen) {
    assert(used);
  }
}

static void Endurance() {
  for (uint8_t profile = 0; profile < PROFILE_COUNT; ++profile) {
    Show show;
    uint32_t now = UINT32_MAX - 5000 + profile;
    assert(show.Start(now, profile, Automatic | Nap | Secrets));
    uint8_t recent[5] = {};
    int secretWait = 0, regular = 0, secrets = 0;
    bool wasPlaying = false, slept = false;
    for (unsigned step = 0; step < 72000; ++step) {
      show.Tick(now += 100);
      const auto &f = show.View();
      assert(f.profile == profile && f.active && f.brightness <= 100 && f.sides <= 3);
      assert(f.emotion < 15 && f.scene <= SCENE_COUNT && !show.TakeNote());
      for (auto value : f.levels) {
        assert(value <= 100);
      }
      if (f.asleep) {
        slept = true;
        assert(!f.scene && f.brightness <= 16);
      }
      if (f.scene && !wasPlaying) {
        assert(!memchr(recent, f.scene, sizeof(recent)));
        memmove(recent + 1, recent, sizeof(recent) - 1);
        recent[0] = f.scene;
        if (scenes[f.scene - 1].secret) {
          assert(secretWait <= 0);
          secretWait = 8;
          secrets++;
        } else {
          secretWait--;
          regular++;
        }
      }
      wasPlaying = f.scene;
    }
    printf("2h %s: %d regular, %d secret\n", profiles[profile].name, regular, secrets);
    assert(regular > 50 && secrets > 0 && slept);
  }
}

int main() {
  Protocol();
  FaceCombinations();
  Scenes();
  Endurance();
  puts("OK: protocol, scenes, OLED bounds, rollover, intermissions and naps");
}
