#pragma once

#include "logic/MenuLogic.h"
#include "logic/Personality.h"

namespace personality {

inline void RenderFace(logic::MenuScreen &screen, const Frame &f, bool french) {
  memset(&screen, 0, sizeof(screen));
  screen.highlight = -1;
  screen.graphic = logic::Graphic::Personality;
  const auto &e = emotions[f.emotion];
  static const char *const english[] = {"Calm",      "Happy", "Angry",   "Thoughtful", "Drowsy",
                                        "Surprised", "Sad",   "Playful", "Worried",    "Proud",
                                        "Annoyed",   "Shy",   "Curious", "Dreamy",     "Excited"};
  static_assert(sizeof(english) / sizeof(*english) == sizeof(emotions) / sizeof(*emotions), "missing translation");
  const char *name = french ? e.name : english[f.emotion];
  if (f.asleep) {
    name = french ? "Sieste" : "Nap";
  }
  snprintf(screen.line[0], logic::SCREEN_LINE_BYTES, "%s / %s", profiles[f.profile].name, name);
  if (f.scene) {
    logic::WrapText(scenes[f.scene - 1].name, &screen.line[1], 2, logic::SCREEN_COLUMNS);
  }
  snprintf(screen.line[5], logic::SCREEN_LINE_BYTES, "%s %u%%", french ? "Energie" : "Energy", unsigned(f.levels[0]));
  screen.value[0] = e.id;
  screen.value[1] = f.brightness;
  screen.value[2] = f.sides;
  screen.value[3] = f.asleep;
}

// All coordinates stay within the 128 x 40 area between the two text rows.
// The side panels are drawn here, independent of physical wing positions.
template <typename Canvas> void DrawFace(Canvas &c, const logic::MenuScreen &screen) {
  const char id = screen.value[0];
  const int light = screen.value[1];
  const bool sleeping = screen.value[3];
  for (int side = 0; side < 2; ++side) {
    int dir = side == 0 ? -1 : 1;
    bool raised = screen.value[2] & (1 << side);
    int x = 64 + dir * 25;
    int tip = x + dir * (raised ? 28 : 16);
    int y = raised ? 15 : 28;
    c.drawLine(x, 28, tip, y);
    c.drawLine(tip, y, tip - dir * 6, y + 13);
    c.drawLine(tip - dir * 6, y + 13, x, 38);
    c.drawLine(x, 38, x, 28);
    if (raised) {
      c.drawLine(tip + 3 * dir, y + 5, tip + 8 * dir, y + 2);
      c.drawLine(tip + 3 * dir, y + 10, tip + 8 * dir, y + 10);
    }
  }
  if (sleeping || light < 12) {
    c.drawLine(49, 30, 60, 34);
    c.drawLine(60, 34, 68, 34);
    c.drawLine(68, 34, 79, 30);
    if (sleeping) {
      c.drawUTF8(73, 24, "zZ");
    }
    return;
  }
  if (id == 'J' || id == 'V') {
    c.drawLine(48, 36, 60, 25);
    c.drawLine(60, 25, 68, 25);
    c.drawLine(68, 25, 80, 36);
    c.drawLine(56, 41, 64, 45);
    c.drawLine(64, 45, 72, 41);
    return;
  }
  bool frown = id == 'F' || id == 'A';
  bool sad = id == 'T' || id == 'E';
  bool sideEye = id == 'M' || id == 'P' || id == 'Q';
  int height = frown || id == 'D' ? 7 : id == 'S' ? 15 : 11;
  int offset = sideEye ? 7 : id == 'H' ? -6 : 0;
  int y = id == 'P' || id == 'L' ? 30 : sad || id == 'H' ? 37 : 34;
  c.drawEllipse(64, 34, 17, height);
  int radius = id == 'S' ? 3 : 3 + light / 30;
  c.drawDisc(64 + offset, y, radius);
  c.setDrawColor(0);
  c.drawDisc(65 + offset, y - 1, 1);
  c.setDrawColor(1);
  if (frown || sad) {
    c.drawLine(45, frown ? 15 : 23, 62, frown ? 25 : 14);
    c.drawLine(66, frown ? 25 : 14, 83, frown ? 15 : 23);
  } else if (sideEye || id == 'R') {
    c.drawLine(64, 18, 78, 14);
  } else if (id == 'H') {
    c.drawLine(44, 38, 41, 42);
    c.drawLine(84, 38, 87, 42);
  }
}
} // namespace personality
