#pragma once

#include <Arduino.h>

#include "logic/EyeLogic.h"
#include "logic/GestureLogic.h"
#include "logic/Json.h"
#include "logic/MoodLogic.h"
#include "states/StateId.h"

struct Turret;

// The turret's character (setting MoodProfile): its mood, its pupil eye and
// the gestures it chooses. The decisions are pure (logic/MoodLogic.h,
// logic/EyeLogic.h, logic/GestureLogic.h, tested natively); this class feeds
// them with the radar, the state machine, the IMU and the statistics, draws
// the eye (Light::SetEye) and answers IdleState. GestureState plays the
// gestures and tells it what the eye should do meanwhile.
class Character {
public:
  void Initialize(Turret &turret);
  // Every loop, before Light::Update: the mood clock, what the radar shows, the eye.
  void Update(uint32_t now, StateId state, bool asleep);

  // Idle, a target in the zone: nullptr = fire now (the usual cycle), or the
  // gesture to play (hesitation, sulk... its outcome says whether it fires).
  const logic::Gesture *ReactToTarget(uint32_t now, int16_t speedCms);
  // False for a few seconds after a hesitation: the turret thinks it over.
  bool ReadyToReact(uint32_t now) const { return (int32_t)(now - reactAgainAt) >= 0; }
  // Idle, nothing in the zone: maybe a gesture (glance, stretch, nap...).
  const logic::Gesture *IdleGesture(uint32_t now);
  // Friend mode greeting: a bow when gestures may move, else nullptr.
  const logic::Gesture *FriendGesture(uint32_t now);

  // GestureState.
  void GestureStarted(const logic::Gesture &gesture, uint32_t now);
  void GestureEnded(const logic::Gesture &gesture, logic::GestureOutcome outcome, uint32_t now);
  enum class Gaze : uint8_t { Own, Fixed, Target, Away };
  void GestureGaze(Gaze mode, float x, float y, uint8_t pupil);
  void GestureSquint(uint8_t squint) { gestureSquint = squint; }
  void GestureBlink(uint32_t now) { blinkAt = now; }
  void SetHeadDeg(float deg) { headDeg = deg; }
  // A moving gesture may start now: MoodMoves, the hourly budget, upright, awake.
  bool MovesAllowed(uint32_t now) const;
  // Angle of the nearest live target (deg, + towards +x of the radar).
  bool TargetAngle(float &deg) const;

  // Console "eye": a fixed look for 20 s, one LED alone (ring calibration), or back to life.
  void EyeLookAt(float x, float y, uint32_t now);
  void EyeLed(int8_t led, uint32_t now);
  // The upper lid held down this far (0..100 %) for 20 s; the eye goes on moving and blinking.
  void EyeLid(uint8_t percent, uint32_t now) {
    lidCommand = percent > 100 ? 100 : percent;
    lidUntil = now + 20000;
  }
  void EyeRelease() {
    eyeCommand = EyeCommand::None;
    lidCommand = 0;
  }

  void ResetMood();
  const logic::Mood &GetMood() const { return mood; }
  logic::MoodFace Face() const;
  // The gesture under way ("" = none) and the gaze, for the mood page of the OLED.
  const char *GestureName() const { return gesture ? gesture->name : ""; }
  const logic::EyeLook &GetLook() const { return look; }
  const char *ProfileName() const { return logic::TraitsOf(profile).name; }
  String Report(uint32_t now) const;
  // /api/status "mood": profile, gauges, gesture, the nine eye levels.
  void WriteJson(logic::JsonWriter<String> &json, uint32_t now) const;

private:
  void Track(uint32_t now, StateId state);
  logic::EyeGoal Goal(uint32_t now, StateId state) const;
  logic::EyePalette Palette(uint32_t now, StateId state) const;
  logic::EyePalette BlinkPalette(uint32_t now, StateId state) const; // EyeStyle Blink
  float AlertGoal(uint32_t now, StateId state) const;                // 0..1, see logic::EyeAlert
  bool NearestTarget(int16_t &x, int16_t &y) const;
  uint8_t MovesLastHour(uint32_t now) const;
  uint8_t Roll() const;

  Turret *turret = nullptr;
  uint8_t profile = 1;
  logic::Mood mood;
  logic::EyeAnimator animator;
  logic::EyeLook look;
  uint8_t levels[logic::EYE_LEDS] = {}; // brightest channel of each LED, for the status
  logic::EyeRgb colours[logic::EYE_LEDS];
  float alert = 0; // EyeStyle Blink: eases towards AlertGoal
  uint32_t alertAt = 0;
  bool asleep = false;
  StateId lastState = StateId::Booting;

  uint32_t tickAt = 0;
  uint32_t lastGestureAt = 0;
  uint32_t reactAgainAt = 0;
  uint32_t justCycledAt = 0;
  bool justCycled = false;
  uint32_t panicUntil = 0;
  bool wasUpright = true;

  // Radar memory.
  uint8_t lastCount = 0;
  uint32_t appearedAt = 0;
  uint32_t quietSince = 0;
  uint32_t vanishedAt = 0;
  bool vanished = false;
  uint32_t lingerSince = 0;
  uint32_t lingerTickAt = 0;
  bool lingering = false;

  // Moving gestures of the last hour (budget MoodMaxHour).
  static const uint8_t MOVE_LOG = 60;
  uint32_t moveTimes[MOVE_LOG] = {};
  uint8_t moveHead = 0;
  uint8_t moveCount = 0;

  // What GestureState asks of the eye.
  const logic::Gesture *gesture = nullptr;
  Gaze gestureGaze = Gaze::Own;
  float gazeX = 0;
  float gazeY = 0;
  uint8_t gesturePupil = 128;
  uint8_t gestureSquint = 0;
  uint32_t blinkAt = 0;
  float headDeg = 0;

  // Console "eye".
  enum class EyeCommand : uint8_t { None, Look, Led };
  EyeCommand eyeCommand = EyeCommand::None;
  float commandX = 0;
  float commandY = 0;
  int8_t commandLed = 0;
  uint32_t commandUntil = 0;
  uint8_t lidCommand = 0; // eye lid, %
  uint32_t lidUntil = 0;
};
