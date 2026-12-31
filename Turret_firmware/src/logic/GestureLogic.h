#pragma once

// Pure logic of the mood gestures, without Arduino: the catalogue and the
// player, used by states/GestureState and the native tests (test/test_logic).
//
// A gesture is a list of steps on the real turret: wings (fully or partly
// open, from the Hall sensors), head (rotations Z / X), eye (gaze, pupil,
// squint, blink), a voice line, a wait. The player says which step to do and
// when; GestureState does it. Each step holds `ms` before the next one; a
// wing step first waits until the wings have stopped (at most 3 s).

#include <stdint.h>
#include <string.h>

namespace logic {

enum class GestureOp : uint8_t {
  Wings,      // a = left %, b = right % (0 closed .. 100 open)
  Head,       // a = rotation Z in % of MoodHeadDeg (+ = towards +x of the radar), b = rotation X in degrees
  HeadTarget, // a = % of MoodHeadDeg towards the target (its side)
  HeadAway,   // the same, away from the target
  Gaze,       // a = x, b = y in % (seen from the front: + = viewer's right, up), c = pupil 0..255
  GazeTarget, // the eye follows the target; c = pupil
  GazeAway,   // the eye looks away from the target; c = pupil
  Squint,     // a = 0..100 %
  Blink,      // one blink
  Wander,     // the eye back to its own life
  Voice,      // a = voice line (GestureVoice)
  Wait,       // just ms
  End,        // a = GestureOutcome
};

// Same order as Voice in audio/Audio.h (checked by a static_assert in control/Character.cpp).
enum GestureVoice : int8_t {
  VoiceActivate,
  VoiceCollision,
  VoiceShutdown,
  VoicePickup,
  VoiceRetire,
  VoiceSearch,
  VoiceTipped,
  VoiceAlarm,
};

enum class GestureOutcome : uint8_t { Done = 0, Fire = 1 };

struct GestureStep {
  GestureOp op;
  int8_t a;
  int8_t b;
  uint8_t c;
  uint16_t ms;
};

struct Gesture {
  const char *name;
  const GestureStep *steps;
  uint8_t count;
};

// ---------------------------------------------------------------- catalogue
// Every gesture ends with End; a gesture that moves ends with its wings and
// head back at rest unless it goes on into a firing cycle (Fire).

using O = GestureOp;

// Opens to fire, aims, closes; half opens again, thinks about it... and no.
const GestureStep G_HESITATE[] = {
    {O::GazeTarget, 0, 0, 60, 300},
    {O::Voice, VoiceActivate, 0, 0, 0},
    {O::Wings, 100, 100, 0, 500},
    {O::Squint, 30, 0, 0, 0},
    {O::GazeTarget, 0, 0, 10, 900},
    {O::Wings, 0, 0, 0, 700},
    {O::Squint, 0, 0, 0, 0},
    {O::Gaze, 0, -40, 160, 700},
    {O::Wings, 45, 45, 0, 500},
    {O::GazeTarget, 0, 0, 30, 1000},
    {O::Gaze, -40, 10, 90, 350},
    {O::Gaze, 40, 10, 90, 350},
    {O::Voice, VoiceShutdown, 0, 0, 0},
    {O::Wings, 0, 0, 0, 300},
    {O::Wander, 0, 0, 0, 0},
    {O::End, 0, 0, 0, 0},
};

// The same doubt, then it fires after all.
const GestureStep G_HESITATE_FIRE[] = {
    {O::GazeTarget, 0, 0, 60, 300}, {O::Wings, 100, 100, 0, 400},   {O::GazeTarget, 0, 0, 20, 700},
    {O::Wings, 0, 0, 0, 600},       {O::Gaze, 0, -30, 140, 800},    {O::Wings, 40, 40, 0, 600},
    {O::Squint, 50, 0, 0, 0},       {O::GazeTarget, 0, 0, 10, 700}, {O::Squint, 0, 0, 0, 0},
    {O::End, 1, 0, 0, 0},
};

// Half open, squinting, the head turned towards the target; then closes.
const GestureStep G_SUSPICIOUS[] = {
    {O::GazeTarget, 0, 0, 20, 200},  {O::Squint, 70, 0, 0, 0},
    {O::Wings, 30, 30, 0, 1200},     {O::HeadTarget, 60, 0, 0, 1500},
    {O::GazeTarget, 0, 0, 10, 1200}, {O::Head, 0, 0, 0, 300},
    {O::Wings, 0, 0, 0, 200},        {O::Squint, 0, 0, 0, 0},
    {O::Wander, 0, 0, 0, 0},         {O::End, 0, 0, 0, 0},
};

// Turns its head and its eye away: "I don't hate you".
const GestureStep G_SULK[] = {
    {O::Squint, 50, 0, 0, 0},     {O::GazeAway, 0, 0, 100, 300},
    {O::HeadAway, 80, 0, 0, 600}, {O::Voice, VoiceShutdown, 0, 0, 0},
    {O::Wait, 0, 0, 0, 2500},     {O::Gaze, 0, -50, 150, 1500},
    {O::Head, 0, 0, 0, 400},      {O::Squint, 0, 0, 0, 0},
    {O::Wander, 0, 0, 0, 0},      {O::End, 0, 0, 0, 0},
};

// A look with the head at a target outside the zone.
const GestureStep G_GLANCE[] = {
    {O::GazeTarget, 0, 0, 90, 300}, {O::HeadTarget, 100, 0, 0, 1600}, {O::Blink, 0, 0, 0, 200},
    {O::Head, 0, 0, 0, 500},        {O::Wander, 0, 0, 0, 0},          {O::End, 0, 0, 0, 0},
};

// One wing a little open, to see better.
const GestureStep G_PEEK[] = {
    {O::GazeTarget, 0, 0, 140, 300}, {O::Wings, 35, 0, 0, 1500}, {O::GazeTarget, 0, 0, 60, 800},
    {O::Wings, 0, 0, 0, 200},        {O::Wander, 0, 0, 0, 0},    {O::End, 0, 0, 0, 0},
};

// After a long quiet time: eye up and wide, wings half open slowly, two blinks.
const GestureStep G_STRETCH[] = {
    {O::Gaze, 0, 60, 255, 500}, {O::Squint, 80, 0, 0, 0}, {O::Wings, 55, 55, 0, 900},
    {O::Wings, 0, 0, 0, 200},   {O::Squint, 0, 0, 0, 0},  {O::Blink, 0, 0, 0, 250},
    {O::Blink, 0, 0, 0, 400},   {O::Wander, 0, 0, 0, 0},  {O::End, 0, 0, 0, 0},
};

// Dozing: the eye looks down, half closed. Nothing moves.
const GestureStep G_NAP[] = {
    {O::Gaze, 0, -60, 255, 600}, {O::Squint, 90, 0, 0, 5000}, {O::Blink, 0, 0, 0, 300},
    {O::Squint, 0, 0, 0, 0},     {O::Wander, 0, 0, 0, 0},     {O::End, 0, 0, 0, 0},
};

// A target that hangs about at the edge: the wings tap.
const GestureStep G_IMPATIENCE[] = {
    {O::GazeTarget, 0, 0, 40, 200}, {O::Squint, 40, 0, 0, 0},   {O::Wings, 25, 25, 0, 150},
    {O::Wings, 0, 0, 0, 150},       {O::Wings, 25, 25, 0, 150}, {O::Wings, 0, 0, 0, 300},
    {O::Squint, 0, 0, 0, 0},        {O::Wander, 0, 0, 0, 0},    {O::End, 0, 0, 0, 0},
};

// Something moved and is gone: opens at once, looks around, "Hello?".
const GestureStep G_FAKE_ALARM[] = {
    {O::Gaze, 0, 0, 10, 0},    {O::Wings, 100, 100, 0, 200},     {O::Gaze, -90, 0, 10, 500},
    {O::Gaze, 90, 0, 10, 500}, {O::Voice, VoiceSearch, 0, 0, 0}, {O::Gaze, 0, 0, 120, 800},
    {O::Wings, 0, 0, 0, 200},  {O::Wander, 0, 0, 0, 0},          {O::End, 0, 0, 0, 0},
};

// After a cycle: wings half open, a look around, "Target lost".
const GestureStep G_PRIDE[] = {
    {O::Wings, 60, 60, 0, 300}, {O::Head, 40, 0, 0, 500},         {O::Head, -40, 0, 0, 500},
    {O::Head, 0, 0, 0, 300},    {O::Voice, VoiceRetire, 0, 0, 0}, {O::Gaze, 0, 30, 200, 800},
    {O::Wings, 0, 0, 0, 200},   {O::Wander, 0, 0, 0, 0},          {O::End, 0, 0, 0, 0},
};

// Friend mode: half open, the head bows, wide eye.
const GestureStep G_BOW[] = {
    {O::Gaze, 0, 0, 220, 200}, {O::Wings, 40, 40, 0, 300}, {O::Head, 0, -10, 0, 900}, {O::Head, 0, 0, 0, 300},
    {O::Wings, 0, 0, 0, 200},  {O::Wander, 0, 0, 0, 0},    {O::End, 0, 0, 0, 0},
};

// Picked up: the eye darts everywhere. Nothing moves (hands are near the wings).
const GestureStep G_PANIC[] = {
    {O::Squint, 0, 0, 0, 0},   {O::Gaze, -90, 30, 0, 150}, {O::Gaze, 90, -30, 0, 150}, {O::Gaze, -70, -40, 0, 150},
    {O::Gaze, 80, 40, 0, 150}, {O::Blink, 0, 0, 0, 120},   {O::Blink, 0, 0, 0, 120},   {O::Gaze, 0, 0, 40, 600},
    {O::Wander, 0, 0, 0, 0},   {O::End, 0, 0, 0, 0},
};

#define GESTURE(name, steps) {name, steps, (uint8_t)(sizeof(steps) / sizeof(steps[0]))}
const Gesture GESTURES[] = {
    GESTURE("hesitate", G_HESITATE),     GESTURE("hesitate-fire", G_HESITATE_FIRE),
    GESTURE("suspicious", G_SUSPICIOUS), GESTURE("sulk", G_SULK),
    GESTURE("glance", G_GLANCE),         GESTURE("peek", G_PEEK),
    GESTURE("stretch", G_STRETCH),       GESTURE("nap", G_NAP),
    GESTURE("impatience", G_IMPATIENCE), GESTURE("fake-alarm", G_FAKE_ALARM),
    GESTURE("pride", G_PRIDE),           GESTURE("bow", G_BOW),
    GESTURE("panic", G_PANIC),
};
#undef GESTURE
const uint8_t GESTURE_COUNT = sizeof(GESTURES) / sizeof(GESTURES[0]);

inline const Gesture *FindGesture(const char *name) {
  for (uint8_t i = 0; i < GESTURE_COUNT; i++) {
    if (strcmp(GESTURES[i].name, name) == 0) {
      return &GESTURES[i];
    }
  }
  return nullptr;
}

// Does the gesture move the wings or the head? (Otherwise the eye and the voice only.)
inline bool GestureMoves(const Gesture &g) {
  for (uint8_t i = 0; i < g.count; i++) {
    GestureOp op = g.steps[i].op;
    if (op == GestureOp::Wings || op == GestureOp::Head || op == GestureOp::HeadTarget || op == GestureOp::HeadAway) {
      return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------- player

const uint32_t GESTURE_WING_TIMEOUT_MS = 3000;

class GesturePlayer {
public:
  void Begin(const Gesture &g, uint32_t now) {
    gesture = &g;
    index = 0;
    issued = false;
    waitingWings = false;
    done = false;
    outcome = GestureOutcome::Done;
    at = now;
  }

  // True with the step to do now; false while a step holds. The End step is
  // returned like the others, after which Finished() is true.
  bool Next(uint32_t now, bool wingsMoving, GestureStep &out) {
    if (gesture == nullptr || done) {
      return false;
    }
    if (issued) {
      const GestureStep &held = gesture->steps[index];
      if (waitingWings) {
        if (wingsMoving && now - at < GESTURE_WING_TIMEOUT_MS) {
          return false;
        }
        waitingWings = false;
        at = now; // the hold starts once the wings have stopped
      }
      if (now - at < held.ms) {
        return false;
      }
      index++;
      issued = false;
    }
    if (index >= gesture->count) {
      done = true; // a catalogue without End: stop all the same
      return false;
    }
    const GestureStep &step = gesture->steps[index];
    issued = true;
    at = now;
    waitingWings = step.op == GestureOp::Wings;
    if (step.op == GestureOp::End) {
      done = true;
      outcome = step.a == 1 ? GestureOutcome::Fire : GestureOutcome::Done;
    }
    out = step;
    return true;
  }

  bool Active() const { return gesture != nullptr && !done; }
  bool Finished() const { return done; }
  GestureOutcome Outcome() const { return outcome; }
  const Gesture *Current() const { return gesture; }

private:
  const Gesture *gesture = nullptr;
  uint8_t index = 0;
  bool issued = false;
  bool waitingWings = false;
  bool done = false;
  GestureOutcome outcome = GestureOutcome::Done;
  uint32_t at = 0;
};

} // namespace logic
